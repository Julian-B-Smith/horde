// What tools/short_check.py drives: the built CLAP, played as a host plays it, and judged on what comes out. The checks a
// change must pass before anyone listens to it (ADR-439 ruling 4); smoke.cpp stays the full one. It knows nothing of the
// engine but the plug-in's own interface, so it runs on any build and on any preset or saved state it is given.
//
//   short_probe --list <clap>          the bank
//   short_probe --id <clap>            the CLAP id and the shown name the plug-in gives a host
//   short_probe --audio <clap> <wav dir> <shard>/<shards> [--plant <fault>] <patch>...
//   short_probe --guard <clap>          the trip guard, through the plug-in
//   short_probe --cpu <clap> <patch>... instructions and time at 8 and 16 voices
// A patch is a preset's index in the bank, or a file holding a saved state. Every line of output is `<check> <ok|RED>
// <patch> <figures>`; the script turns them into one line a check. Exit 0 green, 1 a check failed, 2 it couldn't run.
//
// --plant puts one fault in, so the script can show each check turning red: alloc, state, blocks; in every render, or with
// :chord or :note after it in that one alone, silence, click, burst, nan, right (that channel dead), quiet (40 dB down) and
// cut (silent after 34 ms).
#include <clap/clap.h>
#include <dlfcn.h>
#include <libproc.h>
#include <pthread.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include "bridge_ext.h"

// ---- allocations on the audio thread: libmalloc's own hook, which sees every allocator call of every zone -------------
extern "C" {
typedef void(malloc_logger_t)(std::uint32_t type, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uint32_t);
extern malloc_logger_t* malloc_logger;
}

namespace {

constexpr double kRate = 44100;
constexpr std::uint32_t kMaxBlock = 1024, kBlock = 512;
// The check's own limits. The peak is the trip guard's: a preset that mutes itself on a plain chord is broken. Judged with
// the master limiter out: it would hold any preset at its ceiling, and the player may switch it off.
// The floor is for the level over the whole held part, each channel alone: a peak hears one tick as a note. The bank's
// quietest is a note of clicks, at -41.5; its next quietest -34 (2026-12-29). short_check.py is far closer on presets it knows.
constexpr double kHeldFloorDb = -45, kPeakCeilingDb = 6;
constexpr double kLoudCeilingDb = -3;   // the loudest 100 ms, RMS

// Told by thread id, not a thread_local: a thread's first touch of one allocates, inside the hook that is counting.
pthread_t audio_thread;
volatile bool in_audio = false;
volatile long allocations = 0;
void count_malloc(std::uint32_t type, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uintptr_t, std::uint32_t) {
  if (in_audio && (type & (2 | 4)) && pthread_equal(pthread_self(), audio_thread)) allocations = allocations + 1;   // 2: an allocation, 4: a free; a realloc is both
}

// One allocation the compiler can't drop: through a volatile pointer, because a malloc and its free may be elided whole.
void allocate_once() {
  void* (*volatile allocate)(std::size_t) = std::malloc;
  void* volatile p = allocate(64);
  std::free(p);
}
bool hook_works() {   // on every run: a hook that sees nothing reads exactly like a plug-in that allocates nothing
  allocations = 0;
  in_audio = true;
  allocate_once();
  in_audio = false;
  return allocations == 2;
}

int failures = 0;
void say(const char* check, bool ok, const std::string& patch, const std::string& figures) {
  std::printf("%s\t%s\t%s\t%s\n", check, ok ? "ok" : "RED", patch.c_str(), figures.c_str());
  if (!ok) ++failures;
}
std::string fmt(const char* form, ...) {
  char out[256];
  va_list args;
  va_start(args, form);
  std::vsnprintf(out, sizeof out, form, args);
  va_end(args);
  return out;
}
double db(double x) { return x > 0 ? 20 * std::log10(x) : -999; }

// ---- the host ---------------------------------------------------------------------------------------------------------
bool callback_requested = false;
const void* host_extension(const clap_host_t*, const char*) { return nullptr; }
void host_noop(const clap_host_t*) {}
void host_callback(const clap_host_t*) { callback_requested = true; }
const clap_host_t kHost = {CLAP_VERSION, nullptr, "short_probe", "", "", "1", host_extension, host_noop, host_noop, host_callback};
const clap_plugin_factory_t* factory = nullptr;

struct Events {
  std::vector<clap_event_note_t> notes;
  std::vector<clap_event_param_value_t> params;
  std::vector<const clap_event_header_t*> order;
  void note(bool on, std::uint32_t time, int key, double velocity = 0.85) {
    clap_event_note_t e{};
    e.header = {sizeof e, time, CLAP_CORE_EVENT_SPACE_ID, std::uint16_t(on ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0};
    e.note_id = key; e.key = std::int16_t(key); e.velocity = velocity;
    notes.push_back(e);
  }
  void param(clap_id id, double value) {
    clap_event_param_value_t e{};
    e.header = {sizeof e, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0};
    e.param_id = id; e.note_id = -1; e.port_index = -1; e.channel = -1; e.key = -1; e.value = value;
    params.push_back(e);
  }
};

struct Host {
  const clap_plugin_t* plugin = nullptr;
  const clap_plugin_params_t* params = nullptr;
  const clap_plugin_state_t* state = nullptr;
  const preview_bridge_ext* bridge = nullptr;
  bool active = false, limiter = true;

  Host() {
    plugin = factory->create_plugin(factory, &kHost, factory->get_plugin_descriptor(factory, 0)->id);
    plugin->init(plugin);
    params = static_cast<const clap_plugin_params_t*>(plugin->get_extension(plugin, CLAP_EXT_PARAMS));
    state = static_cast<const clap_plugin_state_t*>(plugin->get_extension(plugin, CLAP_EXT_STATE));
    bridge = static_cast<const preview_bridge_ext*>(plugin->get_extension(plugin, kPreviewBridgeExt));
  }
  ~Host() {
    deactivate();
    plugin->destroy(plugin);
  }
  Host(const Host&) = delete;
  void activate() {
    active = plugin->activate(plugin, kRate, 1, kMaxBlock) && plugin->start_processing(plugin);
    main_thread();
  }
  void deactivate() {
    if (active) plugin->stop_processing(plugin), plugin->deactivate(plugin);
    active = false;
  }
  void limiter_out() { bridge->master_in(plugin, limiter = false); }
  void main_thread() {
    if (!callback_requested) return;
    callback_requested = false;
    plugin->on_main_thread(plugin);
  }
  clap_id id(const char* name) const {
    clap_param_info_t info{};
    for (std::uint32_t i = 0; i < params->count(plugin); ++i)
      if (params->get_info(plugin, i, &info) && !std::strcmp(info.name, name)) return info.id;
    return CLAP_INVALID_ID;
  }
  // One call into the audio thread's half, watched by the allocation hook.
  void process(Events& e, float* l, float* r, std::uint32_t frames, bool plant_alloc = false) {
    e.order.clear();
    for (auto& p : e.params) e.order.push_back(&p.header);
    for (auto& n : e.notes) e.order.push_back(&n.header);
    std::stable_sort(e.order.begin(), e.order.end(), [](auto* a, auto* b) { return a->time < b->time; });
    const clap_input_events_t in{&e, [](const clap_input_events_t* q) { return std::uint32_t(static_cast<Events*>(q->ctx)->order.size()); },
                                 [](const clap_input_events_t* q, std::uint32_t i) { return static_cast<Events*>(q->ctx)->order[i]; }};
    const clap_output_events_t out{nullptr, [](const clap_output_events_t*, const clap_event_header_t*) { return true; }};
    float* channels[2] = {l, r};
    clap_audio_buffer_t buffer{};
    buffer.data32 = channels;
    buffer.channel_count = 2;
    clap_process_t proc{};
    proc.frames_count = frames;
    proc.audio_outputs = &buffer;
    proc.audio_outputs_count = 1;
    proc.in_events = &in;
    proc.out_events = &out;
    in_audio = true;
    if (plant_alloc) allocate_once();
    plugin->process(plugin, &proc);
    in_audio = false;
    main_thread();
  }
  std::string save() {
    std::string text;
    const clap_ostream_t out{&text, [](const clap_ostream_t* q, const void* data, std::uint64_t n) {
                               static_cast<std::string*>(q->ctx)->append(static_cast<const char*>(data), std::size_t(n));
                               return std::int64_t(n);
                             }};
    return state->save(plugin, &out) ? text : "";
  }
  bool load(const std::string& text) {
    std::pair<const std::string*, std::size_t> at{&text, 0};
    const clap_istream_t in{&at, [](const clap_istream_t* q, void* data, std::uint64_t n) {
                              auto& a = *static_cast<std::pair<const std::string*, std::size_t>*>(q->ctx);
                              const std::size_t k = std::min(std::size_t(n), a.first->size() - a.second);
                              std::memcpy(data, a.first->data() + a.second, k);
                              a.second += k;
                              return std::int64_t(k);
                            }};
    return state->load(plugin, &in);
  }
};

bool open_factory(const char* path) {
  std::string binary = path;
  while (!binary.empty() && binary.back() == '/') binary.pop_back();
  struct stat info;
  if (stat(binary.c_str(), &info) == 0 && S_ISDIR(info.st_mode)) {
    const std::string name = binary.substr(binary.rfind('/') + 1);
    binary += "/Contents/MacOS/" + name.substr(0, name.rfind('.'));
  }
  void* library = dlopen(binary.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!library) { std::fprintf(stderr, "dlopen: %s\n", dlerror()); return false; }
  const auto* entry = static_cast<const clap_plugin_entry_t*>(dlsym(library, "clap_entry"));
  if (!entry || !entry->init(path)) return false;
  factory = static_cast<const clap_plugin_factory_t*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
  return factory && factory->get_plugin_count(factory) == 1;
}

// ---- patches and phrases -----------------------------------------------------------------------------------------------
struct Patch {
  std::string name, chunk;   // chunk: a saved state's text; empty for a bank preset
  int preset = -1;
};
int bank_size(Host& h) {
  clap_param_info_t info{};
  h.params->get_info(h.plugin, 0, &info);   // the first parameter is Preset (smoke.cpp holds it to that)
  return int(info.max_value) + 1;
}
Patch patch_of(Host& h, const std::string& arg) {
  Patch p;
  struct stat info;
  if (stat(arg.c_str(), &info) == 0 && S_ISREG(info.st_mode)) {
    std::ifstream f(arg, std::ios::binary);
    std::stringstream all;
    all << f.rdbuf();
    p.chunk = all.str();
    p.name = arg.substr(arg.rfind('/') + 1);
    return p;
  }
  p.preset = std::atoi(arg.c_str());
  char name[256] = "?";
  if (p.preset >= 0 && p.preset < bank_size(h)) h.params->value_to_text(h.plugin, h.id("Preset"), p.preset, name, sizeof name);
  p.name = name;
  return p;
}
// The patch in place before the first activation, so every render of it starts from the same fresh engine.
bool put(Host& h, const Patch& p) {
  if (p.preset < 0) return h.load(p.chunk);
  Events e;
  e.param(h.id("Preset"), p.preset);
  const clap_event_header_t* one = &e.params[0].header;
  const clap_input_events_t in{&one, [](const clap_input_events_t*) { return 1u; },
                               [](const clap_input_events_t* q, std::uint32_t) { return *static_cast<const clap_event_header_t* const*>(q->ctx); }};
  const clap_output_events_t out{nullptr, [](const clap_output_events_t*, const clap_event_header_t*) { return true; }};
  h.params->flush(h.plugin, &in, &out);
  h.main_thread();
  double now = -1;
  return h.params->get_value(h.plugin, h.id("Preset"), &now) && int(now) == p.preset;
}

struct Audio { std::vector<float> l, r; long allocations = 0; std::uint64_t nonfinite = 0; std::string trip; };
struct Phrase { std::vector<int> keys; double hold, tail; };
// Every check judges both: a fault can live in a single note alone, or only where voices stack.
const Phrase kChord{{48, 55, 60, 64}, 0.8, 0.4}, kNote{{45}, 1.0, 0.3};

Audio play(Host& h, const Phrase& p, std::uint32_t block, const std::string& plant = "") {
  Audio a;
  // The plug-in's latency comes off the front, as a host takes it: the known clicks and every window are timed from the note.
  const auto* lat = static_cast<const clap_plugin_latency_t*>(h.plugin->get_extension(h.plugin, CLAP_EXT_LATENCY));
  const std::uint32_t late = lat && h.limiter ? lat->get(h.plugin) : 0;
  const std::uint32_t frames = std::uint32_t((p.hold + p.tail) * kRate) + late, off = std::uint32_t(p.hold * kRate);
  a.l.resize(frames);
  a.r.resize(frames);
  allocations = 0;
  for (std::uint32_t at = 0; at < frames; at += block) {
    const std::uint32_t n = std::min(block, frames - at);
    Events e;
    if (at == 0) for (int k : p.keys) e.note(true, 0, k);
    if (off >= at && off < at + n) for (int k : p.keys) e.note(false, off - at, k);
    if (at <= 8 * kBlock && at + n > 8 * kBlock) {
      if (plant == "burst") h.bridge->plant_output(h.plugin, 8, 4800);
      if (plant == "nan") h.bridge->plant_output(h.plugin, std::numeric_limits<float>::quiet_NaN(), 3);
    }
    h.process(e, &a.l[at], &a.r[at], n, plant == "alloc" && at == 0);
  }
  a.allocations = allocations;
  a.nonfinite = h.bridge->nonfinite(h.plugin);
  a.trip = h.bridge->trip(h.plugin);
  for (auto* c : {&a.l, &a.r}) c->erase(c->begin(), c->begin() + late);
  for (std::size_t i = 0; i < a.l.size(); ++i) a.nonfinite += !std::isfinite(a.l[i]) + !std::isfinite(a.r[i]);
  if (plant == "silence" || plant == "cut")
    for (auto* c : {&a.l, &a.r}) std::fill(c->begin() + (plant == "cut" ? 1500 : 0), c->end(), 0.0f);
  if (plant == "right") std::fill(a.r.begin(), a.r.end(), 0.0f);
  if (plant == "quiet")
    for (auto* c : {&a.l, &a.r})
      for (float& x : *c) x *= 0.01f;
  if (plant == "click" && p.keys.size() > 1) {   // half-scale: about the smallest every chord shows (short_check.py's header)
    for (std::size_t i = a.l.size() / 2; i < a.l.size() / 2 + 3; ++i) a.l[i] += 0.5f;
  } else if (plant == "click") {
    float peak = 0;
    for (float x : a.l) peak = std::max(peak, std::fabs(x));
    for (std::size_t i = a.l.size() / 2; i < a.l.size(); ++i) a.l[i] += 0.2f * peak;
  }
  return a;
}
bool same(const Audio& a, const Audio& b) {
  return a.l.size() == b.l.size() && !std::memcmp(a.l.data(), b.l.data(), a.l.size() * 4) && !std::memcmp(a.r.data(), b.r.data(), a.r.size() * 4);
}
long first_difference(const Audio& a, const Audio& b) {
  for (std::size_t i = 0; i < std::min(a.l.size(), b.l.size()); ++i)
    if (a.l[i] != b.l[i] || a.r[i] != b.r[i]) return long(i);
  return -1;
}
double held_db(const std::vector<float>& channel, const Phrase& p) {   // RMS from the note-on to the note-off
  const std::size_t n = std::size_t(p.hold * kRate);
  double sum = 0;
  for (std::size_t i = 0; i < n; ++i) sum += double(channel[i]) * channel[i];
  return db(std::sqrt(sum / double(n)));
}
double peak_of(const Audio& a) {
  double p = 0;
  for (std::size_t i = 0; i < a.l.size(); ++i) p = std::max({p, double(std::fabs(a.l[i])), double(std::fabs(a.r[i]))});
  return p;
}
double loudest_rms(const Audio& a) {   // the loudest 100 ms, the two channels' mean power
  const std::size_t w = std::size_t(0.1 * kRate);
  double sum = 0, best = 0;
  for (std::size_t i = 0; i < a.l.size(); ++i) {
    sum += double(a.l[i]) * a.l[i] + double(a.r[i]) * a.r[i];
    if (i >= w) sum -= double(a.l[i - w]) * a.l[i - w] + double(a.r[i - w]) * a.r[i - w];
    best = std::max(best, sum);
  }
  return std::sqrt(best / double(2 * w));
}
bool write_wav(const std::string& path, const Audio& a) {
  std::ofstream f(path, std::ios::binary);
  const auto u32 = [&](std::uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };
  const auto u16 = [&](std::uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); };
  const std::uint32_t bytes = std::uint32_t(a.l.size() * 8);
  f.write("RIFF", 4); u32(36 + bytes); f.write("WAVEfmt ", 8); u32(16); u16(3); u16(2); u32(std::uint32_t(kRate)); u32(std::uint32_t(kRate) * 8); u16(8); u16(32);
  f.write("data", 4); u32(bytes);
  for (std::size_t i = 0; i < a.l.size(); ++i) f.write(reinterpret_cast<const char*>(&a.l[i]), 4), f.write(reinterpret_cast<const char*>(&a.r[i]), 4);
  return bool(f);
}

// ---- the audio checks, one patch at a time -----------------------------------------------------------------------------
void audio_checks(const Patch& p, const std::string& wavs, const std::string& plant) {
  // `plant` is a fault, or a fault and the one render it goes in ("silence:note").
  const std::string fault = plant.substr(0, plant.find(':')), only = plant.size() > fault.size() ? plant.substr(fault.size() + 1) : "";
  const auto planted = [&](const char* render) { return only.empty() || only == render ? fault : ""; };
  Audio chord, note;
  {
    Host h;
    if (!put(h, p)) { say("sound", false, p.name, "the patch didn't load"); return; }
    h.activate();
    chord = play(h, kChord, kBlock, planted("chord"));
  }
  {
    Host h;
    put(h, p);
    h.activate();
    note = play(h, kNote, kBlock, planted("note"));
    // A preset change while it sounds: the swap, its FX and the old engine's retirement are the audio thread's too.
    long before = allocations;
    allocations = 0;
    Events change;
    change.note(true, 0, 60);
    change.param(h.id("Preset"), p.preset == 0 ? 1 : 0);
    float l[kBlock], r[kBlock];
    h.process(change, l, r, kBlock);
    for (int i = 0; i < 4; ++i) {
      Events none;
      h.process(none, l, r, kBlock);
    }
    note.allocations = before + allocations;
  }
  const double cl = held_db(chord.l, kChord), cr = held_db(chord.r, kChord), nl = held_db(note.l, kNote), nr = held_db(note.r, kNote);
  say("sound", std::min({cl, cr, nl, nr}) > kHeldFloorDb, p.name, fmt("held level, left and right: chord %.1f %.1f note %.1f %.1f dBFS", cl, cr, nl, nr));
  // Before the limiter. A burst the guard caught leaves a low peak behind it, so the trip itself is red too, here or above.
  double peak = 0, rms = 0;
  std::string mutes;
  for (const auto& [phrase, name, heard] : {std::tuple<const Phrase&, const char*, const Audio&>{kChord, "chord", chord}, {kNote, "note", note}}) {
    Host h;
    put(h, p);
    h.limiter_out();
    h.activate();
    const Audio raw = play(h, phrase, kBlock, planted(name));
    peak = std::max(peak, peak_of(raw)), rms = std::max(rms, loudest_rms(raw));
    if (const std::string why = raw.trip.empty() ? heard.trip : raw.trip; !why.empty()) mutes += std::string("; the ") + name + " muted: " + why;
  }
  say("loudness", db(peak) <= kPeakCeilingDb && db(rms) <= kLoudCeilingDb && mutes.empty(), p.name,
      fmt("peak %.1f dBFS, loudest 100 ms %.1f, before the limiter", db(peak), db(rms)) + mutes);
  say("numbers", chord.nonfinite + note.nonfinite == 0, p.name,
      fmt("%llu not finite in the chord, %llu in the note", (unsigned long long)chord.nonfinite, (unsigned long long)note.nonfinite));
  say("allocation", chord.allocations + note.allocations == 0, p.name, fmt("%ld calls to the allocator in process()", chord.allocations + note.allocations));
  const std::string wav = wavs + "/" + (p.preset >= 0 ? std::to_string(p.preset) : p.name);
  if (!write_wav(wav + ".chord.wav", chord) || !write_wav(wav + ".note.wav", note)) say("clicks", false, p.name, "no " + wav);

  // Edited, saved and opened in a new instance, against the same edits still in the first.
  {
    Host a, b;
    put(a, p);
    a.activate();
    Events edits;
    int n = 0;
    for (const auto& [key, v] : {std::pair<const char*, double>{"out.level", 0.6}, {"osc1.detune", 0.37}, {"osc2.pan", 0.3}, {"env1.attack", 0.2}, {"Filter on", 1}, {"Filter cutoff", 0.4}})
      if (const clap_id id = a.id(key); id != CLAP_INVALID_ID) edits.param(id, v), ++n;
    float l[64], r[64];
    a.process(edits, l, r, 64);
    const std::string text = a.save();
    a.deactivate();
    a.activate();
    const Audio kept = play(a, kChord, kBlock);
    const bool loaded = b.load(plant == "state" ? text.substr(0, text.find('\n') + 1) : text);
    b.activate();
    const Audio opened = play(b, kChord, kBlock);
    const bool ok = n == 6 && !text.empty() && loaded && same(kept, opened) && b.save() == text;
    say("reload", ok, p.name, ok ? fmt("%zu bytes, the same samples", text.size()) : n != 6 ? fmt("only %d of its 6 edits have a row", n) : fmt("differs from sample %ld", first_difference(kept, opened)));
  }

  // One small odd size on every patch; the ends of the range on every tenth, since single samples cost the most.
  std::vector<std::uint32_t> sizes{97};
  if (p.preset < 0 || p.preset % 10 == 0) sizes = {1, 97, 1024};
  std::string wrong;
  for (std::uint32_t size : sizes) {
    Host h;
    put(h, p);
    h.activate();
    Audio other = play(h, kChord, size);
    if (plant == "blocks") other.l[size] += 1e-6f;
    if (plant.empty() || plant == "blocks") {
      if (!same(chord, other)) wrong += fmt(" %u (from sample %ld)", size, first_difference(chord, other));
    }
  }
  say("blocks", wrong.empty(), p.name, wrong.empty() ? "" : "differs at" + wrong);
}

// ---- the trip guard through the plug-in --------------------------------------------------------------------------------
void guard_checks(const std::string& home) {
  const auto ok = [](bool good, const char* what) { say("guard", good, what, ""); };
  float l[kBlock], r[kBlock];
  const auto silent = [&] {
    for (std::uint32_t i = 0; i < kBlock; ++i)
      if (l[i] != 0 || r[i] != 0) return false;
    return true;
  };
  const auto block = [&](Host& h, Events e = {}) { h.process(e, l, r, kBlock); };
  const auto chord = [&] {
    Events e;
    for (int k : kChord.keys) e.note(true, 0, k);
    return e;
  };
  const auto muted = [](Host& h) { return *h.bridge->trip(h.plugin) != 0; };

  Host h;
  h.activate();
  block(h, chord());
  for (int i = 0; i < 20; ++i) block(h);
  ok(!silent() && !muted(h), "a chord sounds and nothing is muted");
  // The limiter holds the level itself, so neither a gain turned up (+20 dBFS) nor far more (+59) is a mute, and what is
  // heard never passes full scale. A runaway, past +60, is one.
  for (const float level : {10.0f, 900.0f}) {
    h.bridge->plant_output(h.plugin, level, 2000);
    float most = 0;
    for (int i = 0; i < 40; ++i) {
      block(h);
      for (float x : l) most = std::max(most, std::fabs(x));
    }
    ok(!muted(h) && most > 0.5f && most <= 1, fmt("a burst at %+.0f dBFS is held by the limiter (%.2f at most) and mutes nothing", db(level), most).c_str());
  }
  for (int i = 0; i < 200; ++i) block(h);
  ok(!silent(), "and the chord is still there after it");
  allocations = 0;
  h.bridge->plant_output(h.plugin, 2000, 2000);
  block(h);
  bool held = true;
  for (float x : l) held = held && std::fabs(x) <= 1;
  ok(held && l[kBlock - 1] == 0, "a runaway at +66 dBFS is faded out inside one block, and never passes full scale");
  ok(allocations == 0, "without an allocation");
  const std::string said = h.bridge->trip(h.plugin);
  ok(said.find("+66.0 dBFS before the output stage (the limit is +60)") != std::string::npos, ("the window says so: " + said).c_str());
  for (int i = 0; i < 40; ++i) block(h);
  ok(silent() && muted(h), "it stays muted while the notes hold, long after the burst");
  Events preset;
  preset.param(h.id("Preset"), 3);
  block(h, preset);
  for (int i = 0; i < 4; ++i) block(h, chord());
  ok(silent() && muted(h), "a preset load doesn't clear it");
  h.plugin->reset(h.plugin);
  block(h, chord());
  ok(silent() && muted(h), "nor does the host's reset");
  const std::string text = h.save();
  Host again;
  again.load(text);
  again.activate();
  block(again, chord());
  for (int i = 0; i < 20; ++i) block(again);
  ok(!silent() && !muted(again), "saved while muted, it opens unmuted");
  h.load(text);
  for (int i = 0; i < 4; ++i) block(h, chord());
  ok(silent() && muted(h), "a restore in the muted instance (an undo) leaves it muted");
  h.deactivate();
  h.activate();
  block(h, chord());
  ok(silent() && muted(h), "and so does a deactivation");

  // Cleared, it plays as an instance that never tripped and was reset at the same place does: nothing is left over.
  const auto twin = [&](bool trip) {
    Host t;
    t.activate();
    block(t, chord());
    if (trip) t.bridge->plant_output(t.plugin, 2000, 100);
    for (int i = 0; i < 6; ++i) block(t);
    if (trip) t.bridge->trip_clear(t.plugin);
    else t.plugin->reset(t.plugin);
    block(t);
    const bool quiet = silent();
    Audio a = play(t, kChord, kBlock);
    if (!quiet || (trip && muted(t))) a.l.clear();
    return a;
  };
  const Audio after = twin(true), clean = twin(false);
  ok(!after.l.empty() && same(after, clean) && peak_of(after) > 0.001, "after Clear the engine and the rack start from nothing, bit for bit a fresh reset");

  h.bridge->trip_clear(h.plugin);
  ok(!muted(h), "Clear shows at once");
  block(h, chord());
  for (int i = 0; i < 20; ++i) block(h);
  ok(!silent(), "and sound returns");
  h.bridge->trip_clear(h.plugin);   // a second click, on nothing
  h.bridge->plant_output(h.plugin, std::numeric_limits<float>::infinity(), 50);
  block(h);
  ok(muted(h) && l[kBlock - 1] == 0, "repeated non-finite samples mute it too, and an idle click doesn't clear the next trip");
  h.bridge->trip_clear_on_preset(h.plugin, true);
  Events other;
  other.param(h.id("Preset"), 5);
  block(h, other);
  for (int i = 0; i < 20; ++i) block(h, i == 2 ? chord() : Events{});
  ok(!muted(h) && !silent(), "with the user's choice on, a preset load clears it");
  h.deactivate();

  // The limiter switched off, by its own switch: the level is what is heard again, so +20 dBFS mutes as it always did.
  Host bare;
  bare.activate();
  Events off = chord();
  off.param(bare.id("Limiter on"), 0);
  block(bare, off);
  for (int i = 0; i < 20; ++i) block(bare);
  ok(bare.id("Limiter on") != CLAP_INVALID_ID && !silent() && !muted(bare), "with the limiter off a chord sounds and nothing is muted");
  bare.bridge->plant_output(bare.plugin, 10, 2000);
  block(bare);
  int over = 0;
  for (float x : l) over += std::fabs(x) >= 2;
  ok(over <= 5 && l[kBlock - 1] == 0, "with it off, a burst at +20 dBFS is faded out inside one block");
  const std::string plain = bare.bridge->trip(bare.plugin);
  ok(plain.find("+20.0 dBFS (the limit is +6)") != std::string::npos, ("and the window says so: " + plain).c_str());
  bare.deactivate();

  std::string log;
  const std::string all = "cat '" + home + "'/Library/Logs/*/session-*.tsv 2>/dev/null";
  if (FILE* f = popen(all.c_str(), "r")) {
    char buf[4096];
    for (std::size_t got; (got = std::fread(buf, 1, sizeof buf, f)) > 0;) log.append(buf, got);
    pclose(f);
  }
  ok(log.find("# output muted (trip 1): ") != std::string::npos && log.find("+66.0 dBFS") != std::string::npos && log.find("# cleared (trip 1)") != std::string::npos,
     "the session log has the preset, the level, the time and the clear");
}

// ---- the CPU count -----------------------------------------------------------------------------------------------------
// Instructions, because they barely move with what else the machine is doing; the time beside them is this run's.
void cpu_checks(const Patch& p) {
  for (int voices : {8, 16}) {
    Host h;
    put(h, p);
    const clap_id poly = h.id("voice.polyphony");
    h.activate();
    float l[128], r[128];
    clap_param_info_t info{};
    for (std::uint32_t i = 0; i < h.params->count(h.plugin); ++i)
      if (h.params->get_info(h.plugin, i, &info) && info.id == poly) break;
    Events e;
    // The row counts from 1 voice, as an option index.
    e.param(poly, std::min(info.max_value, double(voices - 1)));
    for (int k = 0; k < voices; ++k) e.note(true, 0, 36 + 3 * k);
    h.process(e, l, r, 128);
    Events none;
    for (int i = 0; i < 40; ++i) h.process(none, l, r, 128);   // past the attacks, before the plucks die
    int sounding = -1;   // a patch whose notes have already died costs little and proves little: said beside the count
    const std::string frame = h.bridge->frame(h.plugin), member = "\"voicesSounding\":";
    if (const std::size_t at = frame.find(member); at != std::string::npos) sounding = std::atoi(frame.c_str() + at + member.size());
    rusage_info_v4 a{}, b{};
    timespec t0{}, t1{};
    const int blocks = 86;   // a quarter of a second
    proc_pid_rusage(getpid(), RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t*>(&a));
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t0);
    for (int i = 0; i < blocks; ++i) h.process(none, l, r, 128);
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t1);
    proc_pid_rusage(getpid(), RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t*>(&b));
    const double audio = blocks * 128 / kRate, took = double(t1.tv_sec - t0.tv_sec) + 1e-9 * double(t1.tv_nsec - t0.tv_nsec);
    say("cpu", true, p.name, fmt("voices %d sounding %d instructions_per_sample %.0f core_percent %.2f", voices, sounding,
                                 double(b.ri_instructions - a.ri_instructions) / (blocks * 128), 100 * took / audio));
  }
}

}  // namespace

int main(int argc, char** argv) {
  const auto usage = [] { std::fprintf(stderr, "usage: short_probe --list|--id|--audio|--guard|--cpu <clap> ... (see the header)\n"); return 2; };
  if (argc < 3) return usage();
  // The session logs go under $HOME: a test never writes to the human's.
  char home[] = "/tmp/short-probe-XXXXXX";
  if (!mkdtemp(home)) return 2;
  setenv("HOME", home, 1);
  mkdir((std::string(home) + "/Library").c_str(), 0755);
  if (!open_factory(argv[2])) return 2;
  const std::string mode = argv[1];
  Host lead;
  if (!lead.bridge || !lead.bridge->plant_output) return 2;
  if (mode == "--id") {
    std::printf("%s\t%s\n", lead.plugin->desc->id, lead.plugin->desc->name);
    return 0;
  }
  if (mode == "--list") {
    for (int i = 0; i < bank_size(lead); ++i) std::printf("%d\t%s\n", i, patch_of(lead, std::to_string(i)).name.c_str());
    return 0;
  }
  audio_thread = pthread_self();
  malloc_logger = count_malloc;
  if (!hook_works()) {
    std::fprintf(stderr, "the allocation hook counted %ld of 2 calls: this check is blind here\n", long(allocations));
    return 2;
  }
  if (mode == "--guard") {
    guard_checks(home);
    return failures ? 1 : 0;
  }
  int from = 3, shard = 0, shards = 1;
  std::string wavs, plant;
  if (mode == "--audio") {
    if (argc < 6 || std::sscanf(argv[4], "%d/%d", &shard, &shards) != 2) return usage();
    wavs = argv[3];
    from = 5;
    if (!std::strcmp(argv[from], "--plant") && argc > from + 1) plant = argv[from + 1], from += 2;
  } else if (mode != "--cpu") {
    return usage();
  }
  for (int i = from; i < argc; ++i) {
    if ((i - from) % shards != shard) continue;
    const Patch p = patch_of(lead, argv[i]);
    if (mode == "--cpu") cpu_checks(p);
    else audio_checks(p, wavs, plant);
    std::fflush(stdout);
  }
  return failures ? 1 : 0;
}
