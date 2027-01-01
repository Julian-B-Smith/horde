// Not run by ./verify: it needs the clean-room engine, which isn't in this public repo or in CI yet (B568). build.sh runs it.
//
// Drives the built CLAP through its own interface, the way a host does, and holds its output against the engine's
// own offline render (horde_offline_render, written by the builder), bit for bit. The offline render shares none of
// the plug-in's code, so a pass says the shell plays the bank as the renders do: the levelled state, the routes and
// the note order all arrive intact. DT-2 is why bit-exact is the right bar: output doesn't depend on block splits.
//   smoke <horde-engine-preview.clap> [<plant.clap> [<plant-map.clap> [<plant-morph.clap> ... [<plant-droptest.clap>]]]]
// Controls that must fail: a different preset's render must differ, and the plant build (no routes, and the retired
// Voices limit of 4 put back) must miss on a routed preset and sound 4 voices of a 12-note chord. The second plant
// shifts the bridge's key map by one row, and the full-row mapping audit must read it red. Without them, an
// always-equal comparison would read as a pass.
#include <clap/clap.h>
#include <dlfcn.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iterator>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

#include <CommonCrypto/CommonDigest.h>

#include "bank.h"
#include "bridge_ext.h"
#include "flush_to_zero.h"
#include "glide_voice.h"
#include "manifest/manifest.h"
#include "horde_engine.h"
#include "scope.h"
#include "morph_core.h"
#include "product_identity.h"
#include "state_dump.h"
#include "choc/text/choc_JSON.h"

namespace {

int failures = 0;
// While a whole suite runs as a must-fail control (the planted module branch), its lines read "ctl+" / "ctl-": a
// failure there is the control firing, never a FAIL of this run. Each failure's text is kept, so a control can be
// judged on the failures its plant ADDS, not on ones it shares with the clean build.
bool controlling = false;
std::vector<std::string> failed_checks;
// What could not be measured on this run (B714: a skip is never a pass). The verdict is PARTIAL while any is here.
std::vector<std::string> not_run;
void note_not_run(const std::string& what) {
  std::printf("NOT RUN %s\n", what.c_str());
  not_run.push_back(what);
}
int verdict(const char* name) {
  if (failures) std::printf("%s: RED (%d failed)\n", name, failures);
  else if (!not_run.empty()) {
    std::string list;
    for (const auto& n : not_run) list += (list.empty() ? "" : "; ") + n;
    std::printf("KIT-GATE skipped: %s\n%s: PARTIAL (0 failed; %zu not run: %s)\n", list.c_str(), name, not_run.size(), list.c_str());
  } else std::printf("%s: GREEN (0 failed)\n", name);
  return failures ? 1 : 0;
}
void check(bool ok, const std::string& what) {
  std::printf("%s %s\n", controlling ? (ok ? "ctl+" : "ctl-") : ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) ++failures, failed_checks.push_back(what);
}

// Atomic since S2 round 7: the replay race (replay_race_run) has a state restore ask for a callback on a second thread
// while the block that raced it asks too.
std::atomic<bool> callback_requested{false};
// The host's params extension (B714 S2 round 3), offered only to an instance opened while `offer_host_params` is set
// (the plug-in reads it at init), so no other check runs against a different host: it counts the rescans of values.
bool offer_host_params = false;
int value_rescans = 0;
// ADR-418 stage A review round 4: while `at_rescan` names an instance, a rescan of the values reads every host value
// there and then, as clap-wrapper's param_rescan does (its cache takes them inside the call): how many are apart from
// at_rescan's own, or -1 for no rescan yet. restore_rescan_run sets it.
struct Loaded;
struct AtRescan { Loaded* on = nullptr; const std::vector<std::pair<clap_id, double>>* want = nullptr; int apart = -1; } at_rescan;
int values_apart(Loaded& a, const std::vector<std::pair<clap_id, double>>& want);
void rescan_read() {
  if (at_rescan.on && at_rescan.want) at_rescan.apart = std::max(at_rescan.apart, values_apart(*at_rescan.on, *at_rescan.want));
}
const clap_host_params_t kHostParams = {[](const clap_host_t*, clap_param_rescan_flags flags) {
                                          value_rescans += (flags & CLAP_PARAM_RESCAN_VALUES) != 0;
                                          if (flags & CLAP_PARAM_RESCAN_VALUES) rescan_read();
                                        },
                                        [](const clap_host_t*, clap_id, clap_param_clear_flags) {}, [](const clap_host_t*) {}};
const void* host_extension(const clap_host_t*, const char* id) { return offer_host_params && !std::strcmp(id, CLAP_EXT_PARAMS) ? &kHostParams : nullptr; }
void host_noop(const clap_host_t*) {}
void host_callback(const clap_host_t*) { callback_requested = true; }
const clap_host_t kHost = {CLAP_VERSION, nullptr, "engine-preview smoke", "", "", "1", host_extension, host_noop, host_noop, host_callback};

struct Events {
  std::vector<clap_event_note_t> notes;
  std::vector<clap_event_param_value_t> params;
  std::vector<clap_event_midi_t> midis;
  std::vector<const clap_event_header_t*> order;
  void midi(std::uint32_t time, std::uint8_t status, std::uint8_t d1, std::uint8_t d2) {
    clap_event_midi_t e{};
    e.header = {sizeof e, time, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI, 0};
    e.port_index = 0;
    e.data[0] = status; e.data[1] = d1; e.data[2] = d2;
    midis.push_back(e);
  }
  void note(bool on, std::uint32_t time, std::int32_t id, std::int16_t key, double velocity) {
    clap_event_note_t e{};
    e.header = {sizeof e, time, CLAP_CORE_EVENT_SPACE_ID, std::uint16_t(on ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0};
    e.note_id = id; e.port_index = 0; e.channel = 0; e.key = key; e.velocity = velocity;
    notes.push_back(e);
  }
  void param(clap_id id, double value) {
    clap_event_param_value_t e{};
    e.header = {sizeof e, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0};
    e.param_id = id; e.note_id = -1; e.port_index = -1; e.channel = -1; e.key = -1; e.value = value;
    params.push_back(e);
  }
  void seal() {
    order.clear();
    for (auto& e : params) order.push_back(&e.header);
    for (auto& e : notes) order.push_back(&e.header);
    for (auto& e : midis) order.push_back(&e.header);
    // A host's list is in time order; stable, so events at one time keep the order they were added in.
    std::stable_sort(order.begin(), order.end(), [](const clap_event_header_t* a, const clap_event_header_t* b) { return a->time < b->time; });
  }
};
std::uint32_t events_size(const clap_input_events_t* l) { return std::uint32_t(static_cast<Events*>(l->ctx)->order.size()); }
const clap_event_header_t* events_get(const clap_input_events_t* l, std::uint32_t i) { return static_cast<Events*>(l->ctx)->order[i]; }
bool out_push(const clap_output_events_t*, const clap_event_header_t*) { return true; }
// What a host hears on its output events (B711): ('b', id) a gesture's begin, ('v', id, value) a value, ('e', id) its end.
struct Heard {
  std::vector<std::tuple<char, clap_id, double>> list;
};
bool heard_push(const clap_output_events_t* l, const clap_event_header_t* h) {
  auto* heard = static_cast<Heard*>(l->ctx);
  if (h->space_id != CLAP_CORE_EVENT_SPACE_ID) return true;
  if (h->type == CLAP_EVENT_PARAM_GESTURE_BEGIN || h->type == CLAP_EVENT_PARAM_GESTURE_END)
    heard->list.emplace_back(h->type == CLAP_EVENT_PARAM_GESTURE_BEGIN ? 'b' : 'e', reinterpret_cast<const clap_event_param_gesture_t*>(h)->param_id, 0.0);
  else if (h->type == CLAP_EVENT_PARAM_VALUE)
    heard->list.emplace_back('v', reinterpret_cast<const clap_event_param_value_t*>(h)->param_id, reinterpret_cast<const clap_event_param_value_t*>(h)->value);
  return true;
}

// The bank's entries and the demos carry no FX; most of the test patches carry a reverb, and a build that has them opens
// on the first. So a check that needs a dry rack asks for an entry with none, never for entry 0.
bool wet(int preset) { return *kBank[preset].fx != 0; }
int dry_entry(int not_a = -1, int not_b = -1) {
  for (int i = 0; i < kBankSize; ++i)
    if (!wet(i) && i != not_a && i != not_b) return i;
  return 0;
}

const char* before_master = nullptr;   // --migration's reference, whose bridge ends before master_in
struct Loaded {
  // B714 S2: a preset change loads the preset's FX, dry for every bank entry (RS-6.15), where it used to keep them. A
  // check written before S2 that sets slots up and then changes preset (fresh() below) turns this on, and every rack
  // value not at its default is sent again in the block that hears the new preset's engine first, as a host's
  // automation lanes would send them. Off by default, so a check that forgets it sees the load itself (the FX go dry)
  // and fails loudly, never one that quietly tests the re-send instead of the load. Never on where a check's audio
  // must follow from what a LOAD put in the rack: the re-send would make it follow from the host values instead.
  // S2 round 6: the re-send is held to the rack it replaces, not only to its host values: a save's fx lines after the
  // re-send block (units at %.17g) must equal those before the change (HeldFx, checked in main with its control).
  bool hold_fx = false;
  // The master stage is left out of a check's path unless it asks (preview_bridge_ext::master_in): these checks hold the
  // plug-in to the engine's samples and to slots they switch, and the stage delays every sound. master_checks hears it.
  bool master = false;
  void* library = nullptr;
  const clap_plugin_t* plugin = nullptr;
  const clap_plugin_params_t* params = nullptr;
  const clap_plugin_state_t* state = nullptr;
  // `activate` false (S2 round 8): the instance is only initialised, so a test can drive it before its FIRST activation.
  std::string origin;   // B745: the build's name, which every chunk it saves is labelled with (state_dump.h)
  bool open(const char* path, bool activate = true) {
    origin = state_dump_origin(path);
    // On macOS a built .clap is a bundle directory, and dlopen wants the binary inside it. The plant is a bare file.
    std::string binary = path;
    struct stat info;
    if (stat(path, &info) == 0 && S_ISDIR(info.st_mode)) {
      const std::string name = binary.substr(binary.rfind('/') + 1);
      binary += "/Contents/MacOS/" + name.substr(0, name.rfind('.'));
    }
    library = dlopen(binary.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!library) { std::printf("dlopen: %s\n", dlerror()); return false; }
    const auto* entry = static_cast<const clap_plugin_entry_t*>(dlsym(library, "clap_entry"));
    if (!entry || !entry->init(path)) return false;
    const auto* factory = static_cast<const clap_plugin_factory_t*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
    if (!factory || factory->get_plugin_count(factory) != 1) return false;
    plugin = factory->create_plugin(factory, &kHost, factory->get_plugin_descriptor(factory, 0)->id);
    if (!plugin || !plugin->init(plugin)) return false;
    const auto* bridge = static_cast<const preview_bridge_ext*>(plugin->get_extension(plugin, kPreviewBridgeExt));
    if (bridge && path != before_master) bridge->master_in(plugin, master);
    params = static_cast<const clap_plugin_params_t*>(plugin->get_extension(plugin, CLAP_EXT_PARAMS));
    state = static_cast<const clap_plugin_state_t*>(plugin->get_extension(plugin, CLAP_EXT_STATE));
    if (params && state_dump_dir()) {   // B745: this build's host parameters, so the check can map a chunk's row ids
      std::vector<std::pair<std::uint32_t, std::string>> table;
      for (std::uint32_t i = 0, count = params->count(plugin); i < count; ++i) {
        clap_param_info_t info{};
        if (params->get_info(plugin, i, &info)) table.emplace_back(info.id, info.name);
      }
      dump_params(origin, table);
    }
    return params && state && (!activate || (plugin->activate(plugin, 44100, 1, 512) && plugin->start_processing(plugin)));
  }
};

// Rack values fresh() holds for an instance's next block (Loaded::hold_fx), by plugin. `before`: the rack's fx lines
// as a save wrote them before the preset change (S2 round 6, critic finding): the block that re-sends the values is
// followed by a save whose fx lines must be exactly these, units at %.17g included, so a check that holds its FX plays
// the rack it set up, not only one with the same host values. Counted in held_compared, a difference in held_differed.
struct HeldFx {
  const clap_plugin_t* plugin;
  Loaded* loaded;
  std::vector<std::pair<clap_id, double>> values;
  std::string before;
};
std::vector<HeldFx> held_fx;
int held_compared = 0, held_differed = 0;
int held_wiped = 0;   // the comparison's control: the same save made just before the re-send block differs from `before`
std::string held_first_difference;
bool save_to(Loaded& p, std::string& text);
// The lines of a chunk that start with `prefix`, in order ("fx": what a load of it puts in the rack).
std::string lines_of(const std::string& chunk, const char* prefix) {
  std::string out;
  const std::size_t n = std::strlen(prefix);
  for (std::size_t at = 0; at < chunk.size();) {
    const std::size_t end = std::min(chunk.find('\n', at), chunk.size());
    if (chunk.compare(at, n, prefix) == 0) out.append(chunk, at, end - at + 1);
    at = end + 1;
  }
  return out;
}
std::string fx_lines(const std::string& chunk) { return lines_of(chunk, "fx"); }
// How many lines one text holds and the other does not, counted both ways (a multiset difference: order ignored).
int lines_apart(const std::string& a, const std::string& b) {
  const auto split = [](const std::string& t) {
    std::vector<std::string> v;
    std::istringstream in(t);
    for (std::string line; std::getline(in, line);) v.push_back(line);
    std::sort(v.begin(), v.end());
    return v;
  };
  const std::vector<std::string> x = split(a), y = split(b);
  std::vector<std::string> d;
  std::set_symmetric_difference(x.begin(), x.end(), y.begin(), y.end(), std::back_inserter(d));
  return int(d.size());
}

// The trip guard (trip_guard.h) mutes past +6 dBFS and stays muted, so a render that trips it silences the checks after
// it, some of which compare two silences and pass. Every block played here is watched instead: a trip is red
// (trip_verdict, at the end) unless it falls inside a HotRender, and one of those clears the mute it earned.
// Off for a build made before the guard, whose bridge has no such call (--migration's reference).
bool watch_trips = false, hot_render = false;
std::vector<std::string> unplanned_trips;
void watch_trip(const clap_plugin_t* plugin) {
  if (!watch_trips || hot_render) return;
  const auto* bridge = static_cast<const preview_bridge_ext*>(plugin->get_extension(plugin, kPreviewBridgeExt));
  const std::string why = bridge ? bridge->trip(plugin) : "";
  if (why.empty()) return;
  if (unplanned_trips.empty() || unplanned_trips.back() != why) {   // muted from here on, so every later block says it again
    std::printf("     the trip guard muted a render that isn't meant to be hot: %s\n", why.c_str());
    unplanned_trips.push_back(why);
  }
}

void process(const clap_plugin_t* plugin, Events& events, float* l, float* r, std::uint32_t frames, Heard* heard = nullptr) {
  HeldFx compare{nullptr, nullptr, {}, {}};
  for (std::size_t i = 0; i < held_fx.size(); ++i) {
    if (held_fx[i].plugin != plugin) continue;
    // First, so an event of the block's own on the same id lands after them and wins.
    Events with;
    for (const auto& [id, v] : held_fx[i].values) with.param(id, v);
    with.params.insert(with.params.end(), events.params.begin(), events.params.end());
    events.params.swap(with.params);
    // A parameter event of the block's own would make the rack differ for its own reason: compare only a block that
    // carries none (its notes reach no rack value).
    if (events.params.size() == held_fx[i].values.size()) compare = held_fx[i];
    held_fx.erase(held_fx.begin() + std::ptrdiff_t(i));
    break;
  }
  events.seal();
  clap_input_events_t in{&events, events_size, events_get};
  clap_output_events_t out{heard, heard ? heard_push : out_push};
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
  if (compare.loaded && !controlling) {
    std::string pre;
    held_wiped += save_to(*compare.loaded, pre) && fx_lines(pre) != compare.before;
  }
  plugin->process(plugin, &proc);
  if (compare.loaded && !controlling) {
    std::string now;
    ++held_compared;
    if (!save_to(*compare.loaded, now) || fx_lines(now) != compare.before) {
      if (!held_differed++) held_first_difference = "before:\n" + compare.before + "after:\n" + fx_lines(now);
    }
  }
  watch_trip(plugin);
}

// A render that may rightly pass the trip guard's limit. On its way out it clears the mute, as the user would, so the
// next render is judged on its own sound.
struct HotRender {
  const clap_plugin_t* plugin;
  explicit HotRender(const clap_plugin_t* p) : plugin(p) { hot_render = true; }
  ~HotRender() {
    const auto* bridge = static_cast<const preview_bridge_ext*>(plugin->get_extension(plugin, kPreviewBridgeExt));
    if (bridge && *bridge->trip(plugin)) {
      std::printf("     the trip guard muted a render that is meant to be hot, cleared: %s\n", bridge->trip(plugin));
      bridge->trip_clear(plugin);
      Events none;
      float l[64], r[64];
      process(plugin, none, l, r, 64);   // the audio thread takes a clear at its next block
    }
    hot_render = false;
  }
};

constexpr std::int16_t kChord[4] = {60, 64, 67, 71};
constexpr double kVelocity = 0.85;
constexpr std::uint32_t kFrames = 44100 * 2, kOff = 44100 * 3 / 2;   // 2 s, released at 1.5 s

// The rack's host parameters on an instance: every one that is none of the engine's rows, Preset, the morph pair or the
// glide's.
bool engine_or_shell_id(clap_id id) {
  if (id == 0xB00001 || id == 0xA00001 || id == 0xA00002 || (id >= 0xA80000 && id < 0xB00000)) return true;   // the last, the glide's
  for (std::size_t i = 0; i < horde::manifest_size(); ++i)
    if (horde::manifest_param(i).id == id) return true;
  return false;
}
std::vector<std::pair<clap_id, double>> rack_values(Loaded& p, bool at_default_too) {
  std::vector<std::pair<clap_id, double>> out;
  const std::uint32_t n = p.params->count(p.plugin);
  for (std::uint32_t i = 0; i < n; ++i) {
    clap_param_info_t info{};
    double v = 0;
    if (p.params->get_info(p.plugin, i, &info) && !engine_or_shell_id(info.id) && p.params->get_value(p.plugin, info.id, &v) &&
        (at_default_too || v != info.default_value))
      out.emplace_back(info.id, v);
  }
  return out;
}

// Chooses the preset and lets the "main thread" build it, so the next block is a fresh engine's first. On an instance
// that holds its FX (Loaded::hold_fx), that block sends its rack values again, after the load: those off their defaults,
// or every one where the preset's own FX would show through.
// `after_first`: rack values set as host events once the intermediate preset's engine is taken (S2 round 4). That
// intermediate change is a patch load of its own since S2, so without them `preset` always loads over a rack the
// intermediate preset has just made dry, and a check that `preset`'s load replaces the FX it finds sees nothing of it.
// `at_load` (S2 round 5) is what proves they landed: while its `expect` is set, every fresh() reads those values back
// at the last moment before `preset`'s load is staged (after the block that chooses it, before the main thread builds
// it), so the intermediate engine's dry adopt has had every block it could have taken. A miss is a load that found the
// rack already dry. Its control (preset_load_checks) is a fresh() with no after_first, which must miss.
struct AtLoad {
  const std::vector<std::pair<clap_id, double>>* expect = nullptr;
  const clap_plugin_t* on = nullptr;   // the instance under test alone (a reference instance beside it has no rack)
  int loads = 0, missed = 0;
} at_load;
void fresh(Loaded& p, int preset, const std::vector<std::pair<clap_id, double>>* after_first = nullptr) {
  const std::vector<std::pair<clap_id, double>> held = p.hold_fx ? rack_values(p, wet(preset)) : std::vector<std::pair<clap_id, double>>{};
  std::string before;
  if (p.hold_fx && save_to(p, before)) before = fx_lines(before);
  // Through another preset first: only a change builds an engine, and the offline render starts at a fresh engine's
  // clock 0, so replaying on the engine already loaded would differ for the wrong reason (its clock has moved on).
  float silent[2][64];
  // Another than the one it plays now, too: choosing that again changes nothing, and a chord still held would be faded
  // straight into the render.
  double now = -1;
  p.params->get_value(p.plugin, 0xB00001, &now);
  const int steps[2] = {dry_entry(preset, int(now)), preset};
  for (int step = 0; step < 2; ++step) {
    Events choose;
    choose.param(0xB00001, steps[step]);
    process(p.plugin, choose, silent[0], silent[1], 64);
    if (step == 1 && at_load.expect && at_load.on == p.plugin) {
      ++at_load.loads;
      bool held = true;
      for (const auto& [id, v] : *at_load.expect) {
        double now = NAN;
        held = held && p.params->get_value(p.plugin, id, &now) && now == v;
      }
      at_load.missed += !held;
    }
    if (callback_requested) { callback_requested = false; p.plugin->on_main_thread(p.plugin); }
    if (step == 0) {   // take the first engine, so the second build isn't waiting on it
      Events none;
      process(p.plugin, none, silent[0], silent[1], 64);
      if (callback_requested) { callback_requested = false; p.plugin->on_main_thread(p.plugin); }
      if (after_first) {   // as set_hosts does (below, outside this namespace): one block carrying every value
        Events values;
        for (const auto& [id, v] : *after_first) values.param(id, v);
        process(p.plugin, values, silent[0], silent[1], 64);
      }
    }
  }
  if (!held.empty()) held_fx.push_back(HeldFx{p.plugin, &p, held, before});
}

// An instance on a dry entry, whatever preset the build opens on.
bool open_dry(Loaded& p, const char* path) {
  if (!p.open(path)) return false;
  const bool hold = p.hold_fx;
  p.hold_fx = false;
  fresh(p, dry_entry());
  Events none;
  float l[64], r[64];
  process(p.plugin, none, l, r, 64);   // the block that takes the entry's engine, and with it its (dry) FX
  p.hold_fx = hold;
  return true;
}

// play()'s render from what the instance holds now, with no preset change before it: kFrames in `blocks`, the chord
// released at kOff, so release and tail are compared too (the state round trip's render since main; S2 round 5).
std::vector<float> play_here(Loaded& p, const std::vector<std::uint32_t>& blocks) {
  std::vector<float> l(kFrames), r(kFrames);
  std::uint32_t pos = 0;
  std::size_t b = 0;
  while (pos < kFrames) {
    std::uint32_t n = blocks[b++ % blocks.size()];
    if (n > kFrames - pos) n = kFrames - pos;
    Events e;
    if (pos == 0) for (int k = 0; k < 4; ++k) e.note(true, 0, k + 1, kChord[k], kVelocity);
    if (kOff >= pos && kOff < pos + n) for (int k = 0; k < 4; ++k) e.note(false, kOff - pos, k + 1, kChord[k], 0);
    process(p.plugin, e, l.data() + pos, r.data() + pos, n);
    pos += n;
  }
  if (callback_requested) { callback_requested = false; p.plugin->on_main_thread(p.plugin); }
  std::vector<float> interleaved(2 * kFrames);
  for (std::uint32_t i = 0; i < kFrames; ++i) { interleaved[2 * i] = l[i]; interleaved[2 * i + 1] = r[i]; }
  return interleaved;
}

// Where two renders part and by how much, for a red line.
std::string parted(const std::vector<float>& a, const std::vector<float>& b) {
  long first = -1, last = -1;
  double most = 0;
  for (std::size_t i = 0; i < std::min(a.size(), b.size()); ++i)
    if (a[i] != b[i]) first = first < 0 ? long(i / 2) : first, last = long(i / 2), most = std::max(most, std::fabs(double(a[i]) - b[i]));
  char t[128];
  std::snprintf(t, sizeof t, ", frames %ld to %ld, at most %.1f dBFS", first, last, 20 * std::log10(most));
  return t;
}
// Plays the chord from the fresh engine's first sample.
// `after_first`: as fresh's.
std::vector<float> play(Loaded& p, int preset, const std::vector<std::uint32_t>& blocks,
                        const std::vector<std::pair<clap_id, double>>* after_first = nullptr) {
  fresh(p, preset, after_first);
  return play_here(p, blocks);
}

// A chord held for one second from what the instance holds now, with no preset change before it, interleaved.
std::vector<float> chord_here(Loaded& p) {
  constexpr std::uint32_t kN = 44100;
  std::vector<float> l(kN), r(kN), out;
  for (std::uint32_t pos = 0; pos < kN; pos += 512) {
    Events e;
    if (pos == 0)
      for (int k = 0; k < 4; ++k) e.note(true, 0, k + 1, kChord[k], kVelocity);
    process(p.plugin, e, l.data() + pos, r.data() + pos, std::min<std::uint32_t>(512, kN - pos));
    if (callback_requested) { callback_requested = false; p.plugin->on_main_thread(p.plugin); }
  }
  for (std::uint32_t i = 0; i < kN; ++i) out.push_back(l[i]), out.push_back(r[i]);
  return out;
}
// Deactivates and activates again (B714 S2): a new engine at clock 0 for the preset already built, and every slot
// prepared again, so cleared at its next block, with NO load: the rack's values stay as they are (preview_plugin.cpp,
// plugin_activate adopts a slot's FX only for a preset change or a state load not yet built). Two instances that hold
// the same values, each re-activated, then play from the same start whatever brought them there.
// `rate` and `max` (ADR-418 stage A review round 2): a host's sample-rate or buffer change is a reactivation too.
void reactivate(Loaded& p, double rate = 44100, std::uint32_t max = 512) {
  p.plugin->stop_processing(p.plugin);
  p.plugin->deactivate(p.plugin);
  p.plugin->activate(p.plugin, rate, 1, max);
  p.plugin->start_processing(p.plugin);
}

// ---- 10.3's glide, written again here from tests/wasm/item15b.mjs, not taken from the plug-in --------------------
// A gliding note moves from `from` to f along ln f(t) = ln f + (ln from - ln f) e^(-3t/T). glide_voice.h draws that curve
// as straight lines between ticks 16 samples apart, so the plug-in is held to it within kGlideCents, not to the sample;
// the lines themselves are held to the sample by offline(), which feeds the engine the same class's pitches.
constexpr double kGlideCents = 0.14;
double cents(double a, double b) { return std::fabs(1200 * std::log2(a / b)); }
struct RefNote { long at = 0; double f = 0, from = 0; };   // from 0: on pitch
double ref_twelve_tet(int key) { return 440 * std::pow(2.0, (key - 69) / 12.0); }
double ref_law(const RefNote& n, long sample, double rate, double glide_s) {
  if (!n.from) return n.f;
  const double t = double(sample - n.at) / rate;
  return std::exp(std::log(n.f) + (std::log(n.from) - std::log(n.f)) * std::exp(-3 * t / glide_s));
}
// The smoke chord's notes as 10.3 glides them: all four start at sample 0, each after the first gliding from the one
// before it (held, so it glides; round 49), the first on pitch.
std::vector<RefNote> chord_glides(int preset) {
  std::vector<RefNote> notes;
  for (int k = 0; k < 4; ++k) {
    RefNote n;
    n.f = ref_twelve_tet(kChord[k]);
    if (k > 0 && kBank[preset].glide_s > 0) {
      const double from = ref_law(notes.back(), 0, 44100, kBank[preset].glide_s);
      if (from != n.f) n.from = from;
    }
    notes.push_back(n);
  }
  return notes;
}

// The engine alone: a preset's mapping is the plug-in's, so a mapped one differs from it.
std::vector<float> offline(int preset) {
  struct Timed { long sample; std::string text; };
  std::vector<Timed> events;
  char line[200];
  for (int k = 0; k < 4; ++k) {
    std::snprintf(line, sizeof line, "{\"sample\":0,\"time_s\":0,\"type\":\"note_on\",\"note_id\":%d,\"channel\":0,\"key\":%d,\"velocity\":%.17g}", k + 1, kChord[k], kVelocity);
    events.push_back({0, line});
  }
  // The bank's glide through the plug-in's own class (its laws have a check of their own), each pitch held to 10.3 here.
  const std::vector<RefNote> glides = chord_glides(preset);
  if (kBank[preset].glide_s > 0) {
    preview::GlideVoices glide;
    glide.prepare(44100, int(kFrames));
    glide.set(preview::kLaw, 3);
    glide.set(preview::kLagMs, kBank[preset].glide_s * 1000 / 3);
    glide.set(preview::kChord, 1);
    glide.begin();
    for (int k = 0; k < 4; ++k) glide.note_on(0, k + 1, 0, kChord[k]);
    glide.finish(kFrames);
    double worst = 0;
    for (const preview::PitchStream& x : glide.streams()) {
      std::string run;
      for (long i = 0; i < long(kFrames) && !std::isnan(x.hz[i]); ++i) {
        worst = std::max(worst, cents(x.hz[i], ref_law(glides[std::size_t(x.id - 1)], i, 44100, kBank[preset].glide_s)));
        std::snprintf(line, sizeof line, "%s%.17g", i ? "," : "", double(x.hz[i]));
        run += line;
      }
      if (!run.empty()) events.push_back({0, "{\"sample\":0,\"time_s\":0,\"type\":\"note_pitch\",\"note_id\":" + std::to_string(x.id) + ",\"rate\":44100,\"hz_per_sample\":[" + run + "]}"});
    }
    for (const preview::PitchEvent& e : glide.events()) {
      std::snprintf(line, sizeof line, "{\"sample\":%u,\"time_s\":%.17g,\"type\":\"note_pitch\",\"note_id\":%d,\"hz\":%.17g}", e.sample, e.sample / 44100.0, e.id, e.hz);
      events.push_back({long(e.sample), line});
    }
    check(!glide.streams().empty() && worst <= kGlideCents, std::string(kBank[preset].name) + ": the chord's glide is 10.3's within " + std::to_string(worst) + " cents");
  }
  for (int k = 0; k < 4; ++k) {
    std::snprintf(line, sizeof line, "{\"sample\":%u,\"time_s\":1.5,\"type\":\"note_off\",\"note_id\":%d,\"channel\":0,\"key\":%d}", kOff, k + 1, kChord[k]);
    events.push_back({long(kOff), line});
  }
  std::stable_sort(events.begin(), events.end(), [](const Timed& a, const Timed& b) { return a.sample < b.sample; });
  std::string phrase = "{\"events\":[";
  for (std::size_t i = 0; i < events.size(); ++i) phrase += (i ? "," : "") + events[i].text;
  phrase += "]}";
  std::vector<float> out(2 * kFrames);
  int rc = -1;
  // The plug-in runs under flush-to-zero (RT-4), so the reference must too, or tails could differ in subnormals.
  horde2::underFlushToZero([&] { rc = horde_offline_render(kBank[preset].state, phrase.c_str(), 44100, out.data(), kFrames); });
  if (rc != 0) { std::printf("offline render refused: %d\n", rc); ++failures; }
  return out;
}

std::size_t first_difference(const std::vector<float>& a, const std::vector<float>& b) {
  for (std::size_t i = 0; i < a.size(); ++i)
    if (a[i] != b[i]) return i;
  return a.size();
}

double peak(const std::vector<float>& a) {
  double m = 0;
  for (float x : a) m = std::max(m, double(std::fabs(x)));
  return m;
}

// The `ack` a snapshot carries: section 3's first member, so it is always where the bridge writes it.
long long ack_of(const std::string& frame) {
  const std::string tag = "{\"ack\":";
  return frame.rfind(tag, 0) == 0 ? std::atoll(frame.c_str() + tag.size()) : -1;
}
bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }
// How many rows a snapshot's `params` carries (0 when it has none): keys are quoted and values are numbers.
int params_rows(const std::string& frame) {
  const std::size_t at = frame.find("\"params\":{");
  if (at == std::string::npos) return 0;
  const std::size_t end = frame.find('}', at);
  int n = 0;
  for (std::size_t i = frame.find("\":", at + 10); i < end; i = frame.find("\":", i + 2)) ++n;
  return n;
}
// A row's v in a snapshot's `params`, or NaN.
double param_in(const std::string& frame, const char* key) {
  const std::size_t at = frame.find("\"params\":{");
  if (at == std::string::npos) return NAN;
  const std::size_t k = frame.find(std::string("\"") + key + "\":", at);
  return k == std::string::npos ? NAN : std::strtod(frame.c_str() + k + std::strlen(key) + 3, nullptr);
}

void one_block(const clap_plugin_t* plugin) {
  float l[256], r[256];
  Events none;
  process(plugin, none, l, r, 256);
}

// How many voices a snapshot's `observe` lists: the sounding ones (section 3).
int voices_in(const std::string& frame) {
  int n = 0;
  for (std::size_t i = frame.find("{\"level\":"); i != std::string::npos; i = frame.find("{\"level\":", i + 1)) ++n;
  return n;
}

// Sends one message with the next seq and runs blocks and frames until it is acknowledged (a load needs its engine
// swap); returns the acknowledging frame, or "" if it never came.
std::string send_until_acked(const clap_plugin_t* plugin, const preview_bridge_ext* bridge, long long& seq, const std::string& body) {
  const long long mine = ++seq;
  bridge->receive(plugin, ("{\"seq\":" + std::to_string(mine) + "," + body + "}").c_str());
  for (int round = 0; round < 6; ++round) {
    one_block(plugin);
    const std::string frame = bridge->frame(plugin);
    if (ack_of(frame) >= mine) return frame;
  }
  return "";
}

// v for a stepped row of consecutive integers (polyphony): the option holding `count`.
double v_of_count(const horde::ParamInfo& row, int count) { return (count - row.lo) / double(row.steps - 1); }

// Holds a chord of `n` notes, reads how many voices the frame says sound, then releases it and lets the tail end.
int voices_for_chord(const clap_plugin_t* plugin, const preview_bridge_ext* bridge, int n) {
  float l[512], r[512];
  Events on;
  for (int k = 0; k < n; ++k) on.note(true, 0, 3000 + k, std::int16_t(48 + k), 0.8);
  process(plugin, on, l, r, 512);
  for (int b = 0; b < 8; ++b) {
    Events none;
    process(plugin, none, l, r, 512);
  }
  const int sounding = voices_in(bridge->frame(plugin));
  Events off;
  for (int k = 0; k < n; ++k) off.note(false, 0, 3000 + k, std::int16_t(48 + k), 0);
  process(plugin, off, l, r, 512);
  for (int b = 0; b < 2000; ++b) {
    Events none;
    process(plugin, none, l, r, 512);
  }
  return sounding;
}

// The full-row mapping audit: every row scope.h leaves open set through the bridge to a v unlike its current one must read
// back that exact v in the engine and in the next frame's params. A stepped row goes to the last option a player has
// (scope.h, choices()) and its first (first then last when it already sits on the last). Returns the keys that failed.
std::vector<std::string> audit_rows(const clap_plugin_t* plugin, const preview_bridge_ext* bridge, long long& seq, int& passed) {
  std::vector<std::string> failed;
  passed = 0;
  bridge->frame(plugin);   // whatever was pending goes now, so each frame below carries only the row just set
  for (std::size_t i = 0; i < horde::manifest_size(); ++i) {
    const horde::ParamInfo& row = horde::manifest_param(i);
    if (preview::scope::closed(row)) continue;
    const double now = bridge->engine_v(plugin, row.id);
    std::vector<double> targets;
    const double last = row.steps > 1 ? double(preview::scope::choices(row) - 1) / double(row.steps - 1) : 1.0;
    if (row.law == horde::Law::Step && row.steps > 1) targets = now == last ? std::vector<double>{0.0, last} : std::vector<double>{last, 0.0};
    else targets = {now == 0.375 ? 0.625 : 0.375};
    bool ok = true;
    for (double v : targets) {
      char body[200];
      std::snprintf(body, sizeof body, "\"type\":\"set\",\"values\":{\"%s\":%.17g}", row.key, v);
      const std::string frame = send_until_acked(plugin, bridge, seq, body);
      ok = ok && bridge->engine_v(plugin, row.id) == v && param_in(frame, row.key) == v;
    }
    if (ok) ++passed;
    else failed.emplace_back(row.key);
  }
  return failed;
}

// ---- pitch (B632) -------------------------------------------------------------------------------------------------
// A note's pitch input (IF-2) after the last block, or NaN when no voice sounds it.
double played_of(const clap_plugin_t* plugin, const preview_bridge_ext* bridge, std::int32_t id, double* sounding = nullptr) {
  double played = NAN, heard = NAN;
  if (!bridge->note_pitch(plugin, id, &played, &heard)) return NAN;
  if (sounding) *sounding = heard;
  return played;
}

void block_of(const clap_plugin_t* plugin, Events& e, std::uint32_t frames) {
  static float l[4096], r[4096];
  process(plugin, e, l, r, frames);
}

void release_and_wait(const clap_plugin_t* plugin, const std::vector<std::pair<std::int32_t, std::int16_t>>& notes) {
  Events off;
  for (const auto& [id, key] : notes) off.note(false, 0, id, key, 0);
  block_of(plugin, off, 512);
  for (int b = 0; b < 2000; ++b) {
    Events none;
    block_of(plugin, none, 512);
  }
}

// One note held, bent fully up on its MIDI channel, then back to the centre. Returns the pitch input after the bend
// (NaN if the note isn't sounding) and, through `centred`, after the return.
double bent_pitch(const clap_plugin_t* plugin, const preview_bridge_ext* bridge, double* centred, double* sounding_bent) {
  Events on;
  on.note(true, 0, 7001, 60, 0.8);
  block_of(plugin, on, 256);
  Events up;
  up.midi(10, 0xE0, 0x7F, 0x7F);   // 16383: +2 semitones exactly
  block_of(plugin, up, 256);
  const double bent = played_of(plugin, bridge, 7001, sounding_bent);
  Events centre;
  centre.midi(0, 0xE0, 0x00, 0x40);   // 8192
  block_of(plugin, centre, 256);
  *centred = played_of(plugin, bridge, 7001);
  release_and_wait(plugin, {{7001, 60}});
  return bent;
}

// A: key 60 at sample 0; B: key 64 at 500, A held; C: key 67 at 1000, A and B held. C's pitch input is read after
// every one-sample block for `n` samples, from its note-on. The preset must have just been loaded, so no earlier note
// is there to glide from.
std::vector<double> glide_run(const clap_plugin_t* plugin, const preview_bridge_ext* bridge, int n) {
  Events a;
  a.note(true, 0, 8001, 60, 0.8);
  block_of(plugin, a, 500);
  Events b;
  b.note(true, 0, 8002, 64, 0.8);
  block_of(plugin, b, 500);
  std::vector<double> seen;
  for (int k = 0; k < n; ++k) {
    Events e;
    if (k == 0) e.note(true, 0, 8003, 67, 0.8);
    block_of(plugin, e, 1);
    seen.push_back(played_of(plugin, bridge, 8003));
  }
  release_and_wait(plugin, {{8001, 60}, {8002, 64}, {8003, 67}});
  return seen;
}

// A chord of three on one sample, nothing held: notes 2 and 3 read after every one-sample block for `n` samples.
void chord_run(const clap_plugin_t* plugin, const preview_bridge_ext* bridge, int n, std::vector<double> seen[3]) {
  for (int k = 0; k < n; ++k) {
    Events e;
    if (k == 0)
      for (int j = 0; j < 3; ++j) e.note(true, 0, 8101 + j, std::int16_t(60 + 4 * j - (j == 2 ? 1 : 0)), 0.8);   // 60, 64, 67
    block_of(plugin, e, 1);
    for (int j = 0; j < 3; ++j) seen[j].push_back(played_of(plugin, bridge, 8101 + j));
  }
  release_and_wait(plugin, {{8101, 60}, {8102, 64}, {8103, 67}});
}

// The first sample where `seen` is further than kGlideCents from `want`, or -1.
long first_miss(const std::vector<double>& seen, const std::vector<double>& want) {
  for (std::size_t k = 0; k < seen.size(); ++k)
    if (!(cents(seen[k], want[k]) <= kGlideCents)) return long(k);
  return -1;
}

// ---- every row a host parameter (B632) ---------------------------------------------------------------------------
// Each host parameter but Preset set by a host param value event, to its last option and its first for a stepped row
// or to a value unlike its current one, must read back in the engine, in the host's readback and in the next frame.
// `shift` sends each event to the id `shift` places further on, the must-fail control. Returns the keys that failed.
std::vector<std::string> audit_host(const clap_plugin_t* plugin, const clap_plugin_params_t* params, const preview_bridge_ext* bridge, int shift, int& passed) {
  std::vector<std::string> failed;
  passed = 0;
  bridge->frame(plugin);
  // The engine rows only: Preset is first, and morph.x and morph.y (B639) reach the resolver, never the engine, so their
  // own check holds them (host_xy). The rack's keys (B714) come after them and have checks of their own.
  int engine_rows = 0;
  for (std::size_t i = 0; i < horde::manifest_size(); ++i) engine_rows += preview::scope::closed(horde::manifest_param(i)) ? 0 : 1;
  const std::uint32_t n = std::uint32_t(1 + engine_rows);
  for (std::uint32_t i = 1; i < n; ++i) {
    clap_param_info_t info{}, target{};
    params->get_info(plugin, i, &info);
    params->get_info(plugin, 1 + (i - 1 + std::uint32_t(shift)) % (n - 1), &target);
    const bool stepped = (info.flags & CLAP_PARAM_IS_STEPPED) != 0;
    double now = 0;
    params->get_value(plugin, info.id, &now);
    std::vector<double> values;
    if (stepped) values = now == info.max_value ? std::vector<double>{0.0, info.max_value} : std::vector<double>{info.max_value, 0.0};
    else values = {now == 0.375 ? 0.625 : 0.375};
    bool ok = true;
    for (double host : values) {
      Events e;
      e.param(target.id, host);
      block_of(plugin, e, 256);
      const double v = stepped ? host / double(horde::manifest_param(std::size_t(horde::param_index(info.id))).steps - 1) : host;   // not the host's own top: a filter's type stops short of its row's
      double back = -1;
      params->get_value(plugin, info.id, &back);
      ok = ok && bridge->engine_v(plugin, info.id) == v && back == host && param_in(bridge->frame(plugin), info.name) == v;
    }
    if (ok) ++passed;
    else failed.emplace_back(info.name);
  }
  return failed;
}

// ---- the output tap (GN-4, B632) -----------------------------------------------------------------------------------
// Asks for the summed output, plays a chord and holds the frame's window to the output the host received: the newest
// 2048 samples, (L + R) / 2 in float, every 16th. Returns the first sample that differs (-1: none); `loud` says
// whether the output it was held to had sound.
long scope_miss(const clap_plugin_t* plugin, const preview_bridge_ext* bridge, long long& seq, bool* loud, int* points) {
  (void)send_until_acked(plugin, bridge, seq, "\"type\":\"want\",\"osc\":[1],\"members\":false,\"cycles\":false,\"summed\":true");
  std::vector<float> heard;
  float l[512], r[512];
  for (int b = 0; b < 8; ++b) {
    Events e;
    if (b == 0)
      for (int k = 0; k < 4; ++k) e.note(true, 0, 9001 + k, kChord[k], kVelocity);
    process(plugin, e, l, r, 512);
    for (int i = 0; i < 512; ++i) heard.push_back(0.5f * (l[i] + r[i]));
  }
  const std::string frame = bridge->frame(plugin);
  release_and_wait(plugin, {{9001, kChord[0]}, {9002, kChord[1]}, {9003, kChord[2]}, {9004, kChord[3]}});
  (void)send_until_acked(plugin, bridge, seq, "\"type\":\"want\",\"osc\":[1,2],\"members\":false,\"cycles\":false");
  std::vector<double> got;
  const std::size_t at = frame.find("\"summed\":{\"rate\":");
  const std::size_t list = at == std::string::npos ? std::string::npos : frame.find("\"samples\":[", at);
  if (list != std::string::npos) {
    const char* c = frame.c_str() + list + 11;
    while (*c && *c != ']') {
      char* end = nullptr;
      got.push_back(std::strtod(c, &end));
      c = *end == ',' ? end + 1 : end;
    }
  }
  *points = int(got.size());
  *loud = false;
  for (std::size_t k = 0; k < 128; ++k) {
    const float want = heard[heard.size() - 2048 + 16 * k];
    *loud = *loud || want != 0;
    if (k >= got.size() || float(got[k]) != want) return long(k);
  }
  return -1;
}

// ---- the morph (B636) ---------------------------------------------------------------------------------------------
// One message with the next seq, applied at the next block (the edit queue's drain). No wait: the caller runs blocks.
void post(const clap_plugin_t* plugin, const preview_bridge_ext* bridge, long long& seq, const std::string& body) {
  bridge->receive(plugin, ("{\"seq\":" + std::to_string(++seq) + "," + body + "}").c_str());
}
void blocks_of(const clap_plugin_t* plugin, int n, std::uint32_t frames = 512) {
  for (int b = 0; b < n; ++b) {
    float l[512], r[512];
    Events none;
    process(plugin, none, l, r, frames);
  }
}
// The morph back to D.2's defaults, applied by the next block (fresh() runs blocks before it builds its engine).
void morph_reset(const clap_plugin_t* plugin, const preview_bridge_ext* bridge, long long& seq) {
  post(plugin, bridge, seq, "\"type\":\"morph\",\"settings\":{\"morph.on\":0,\"morph.audible\":0,\"morph.law\":0.5,\"morph.glide\":0.04}");
  post(plugin, bridge, seq, "\"type\":\"position\",\"x\":0,\"y\":0");
  post(plugin, bridge, seq, "\"type\":\"modes\",\"modes\":{},\"counts\":{}");
  post(plugin, bridge, seq, "\"type\":\"waypoints\",\"key\":\"osc1.detune\",\"points\":[]");
  post(plugin, bridge, seq, "\"type\":\"lock\",\"key\":\"osc1.octave\",\"offsets\":null");
  post(plugin, bridge, seq, "\"type\":\"waypointLaw\",\"law\":\"tps\",\"clamp\":true");
}
std::string num17(double v) {
  char b[40];
  std::snprintf(b, sizeof b, "%.17g", v);
  return b;
}
// The test's corners: osc1.detune (Morphable, lin), out.level (Morphable, dB) and osc1.octave (Structural) apart in every corner, everything else the preset's.
struct Corners { double detune[4], level[4], wave[4]; };
Corners test_corners() {
  const horde::ParamInfo* wave = horde::find_param("osc1.octave");
  const double n = wave && wave->steps > 1 ? double(wave->steps - 1) : 1;
  Corners c{};
  for (int k = 0; k < 4; ++k) {
    // Dyadic values and (below) dyadic positions: every product and sum of MO-9's blend is exact in any order, so the
    // engine's value is held to it with ==, no tolerance.
    c.detune[k] = 0.125 + 0.25 * k;
    c.level[k] = 0.5 + 0.0625 * ((k + 1) % 4);
    c.wave[k] = std::fmod(double(k + 1), n + 1) / n;
  }
  return c;
}
std::string corner_values(const Corners& c, int k) {
  return "{\"osc1.detune\":" + num17(c.detune[k]) + ",\"out.level\":" + num17(c.level[k]) + ",\"osc1.octave\":" + num17(c.wave[k]) + "}";
}
void post_corners(const clap_plugin_t* plugin, const preview_bridge_ext* bridge, long long& seq, const Corners& c) {
  for (int k = 0; k < 4; ++k) post(plugin, bridge, seq, "\"type\":\"corner\",\"index\":" + std::to_string(k) + ",\"values\":" + corner_values(c, k));
}
// After the morph's messages (or a reference's sets) at a fresh engine's first block: silent blocks while it settles,
// then the chord, 0.5 s, released at 0.3 s. Both sides of a comparison run exactly this, so their clocks agree.
std::vector<float> settle_and_play(const clap_plugin_t* plugin) {
  blocks_of(plugin, 4);
  constexpr std::uint32_t n = 22050, off = 13230;
  std::vector<float> out(2 * n);
  std::vector<float> l(n), r(n);
  for (std::uint32_t pos = 0; pos < n; pos += 128) {
    Events e;
    if (pos == 0) for (int k = 0; k < 4; ++k) e.note(true, 0, 9000 + k, kChord[k], kVelocity);
    if (off >= pos && off < pos + 128) for (int k = 0; k < 4; ++k) e.note(false, off - pos, 9000 + k, kChord[k], 0);
    process(plugin, e, l.data() + pos, r.data() + pos, std::min<std::uint32_t>(128, n - pos));
  }
  for (std::uint32_t i = 0; i < n; ++i) out[2 * i] = l[i], out[2 * i + 1] = r[i];
  blocks_of(plugin, 200);   // the tail ends, so the next comparison starts from silence
  return out;
}
// The corner `k` as the plug-in plays it with the morph off: the preset, then plain sets of that corner's values.
std::vector<float> corner_reference(Loaded& p, const preview_bridge_ext* bridge, long long& seq, int preset, const Corners& c, int k) {
  morph_reset(p.plugin, bridge, seq);
  fresh(p, preset);
  post(p.plugin, bridge, seq, "\"type\":\"set\",\"values\":" + corner_values(c, k));
  return settle_and_play(p.plugin);
}
// The morph on, at corner `k` exactly, under the law given as its v (0 Blend, 0.5 Quantum), with no glide.
std::vector<float> corner_morphed(Loaded& p, const preview_bridge_ext* bridge, long long& seq, int preset, const Corners& c, int k, double law) {
  morph_reset(p.plugin, bridge, seq);
  fresh(p, preset);
  post_corners(p.plugin, bridge, seq, c);
  post(p.plugin, bridge, seq, "\"type\":\"morph\",\"settings\":{\"morph.glide\":0,\"morph.law\":" + num17(law) + ",\"morph.on\":1}");
  post(p.plugin, bridge, seq, "\"type\":\"position\",\"x\":" + std::to_string(k & 1) + ",\"y\":" + std::to_string(k >> 1));
  return settle_and_play(p.plugin);
}
// MO-9 at count 4 for a lin key: the blend of its four corner values at MO-4's bilinear weights.
double mo9(const double v[4], double x, double y) {
  const double w[4] = {(1 - x) * (1 - y), x * (1 - y), (1 - x) * y, x * y};
  return w[0] * v[0] + w[1] * v[1] + w[2] * v[2] + w[3] * v[3];
}
// Sets up the test corners under Blend, no glide, and moves the pad to (x, y); returns the engine's osc1.detune.
double blend_at(Loaded& p, const preview_bridge_ext* bridge, long long& seq, int preset, double x, double y) {
  morph_reset(p.plugin, bridge, seq);
  fresh(p, preset);
  post_corners(p.plugin, bridge, seq, test_corners());
  post(p.plugin, bridge, seq, "\"type\":\"morph\",\"settings\":{\"morph.glide\":0,\"morph.law\":0,\"morph.on\":1}");
  post(p.plugin, bridge, seq, "\"type\":\"position\",\"x\":" + num17(x) + ",\"y\":" + num17(y));
  blocks_of(p.plugin, 1, 256);
  return bridge->engine_v(p.plugin, horde::find_param("osc1.detune")->id);
}
// The `morph` member of a snapshot, from its key on (it is the snapshot's last member).
std::string morph_of(const std::string& frame) {
  const std::size_t at = frame.find(",\"morph\":{");
  return at == std::string::npos ? "" : frame.substr(at);
}
// A number after `"key":` in `text` from `from` on, or NaN.
double number_after(const std::string& text, const std::string& key, std::size_t from = 0) {
  const std::size_t at = text.find("\"" + key + "\":", from);
  return at == std::string::npos ? NAN : std::strtod(text.c_str() + at + key.size() + 3, nullptr);
}
// Corner `k`'s object in a morph member's `corners`, or "".
std::string corner_in(const std::string& morph, int k) {
  std::size_t at = morph.find("\"corners\":[");
  if (at == std::string::npos) return "";
  at += 11;   // past `"corners":[`
  for (int i = 0; i <= k; ++i) {
    const std::size_t open = morph.find('{', at), close = morph.find('}', open);
    if (open == std::string::npos || close == std::string::npos) return "";
    if (i == k) return morph.substr(open, close - open + 1);
    at = close + 1;
  }
  return "";
}
// Saves the plug-in's state into `text`; loads `text` back and lets the main thread build what it loaded.
bool save_to(Loaded& p, std::string& text) {
  struct Buffer { std::string* text; } b{&text};
  text.clear();
  clap_ostream_t os{&b, [](const clap_ostream_t* s, const void* data, std::uint64_t size) -> std::int64_t {
    static_cast<Buffer*>(s->ctx)->text->append(static_cast<const char*>(data), size);
    return std::int64_t(size);
  }};
  const bool saved = p.state->save(p.plugin, &os);
  if (saved) dump_state(text, p.origin);   // B745: the real plug-in's chunk, for state_contract_check's runtime leg (state_dump.h)
  return saved;
}
bool load_from(Loaded& p, const std::string& text) {
  struct Buffer { const std::string* text; std::size_t read = 0; } b{&text};
  clap_istream_t is{&b, [](const clap_istream_t* s, void* data, std::uint64_t size) -> std::int64_t {
    auto* buf = static_cast<Buffer*>(s->ctx);
    const std::size_t n = std::min<std::size_t>(size, buf->text->size() - buf->read);
    std::memcpy(data, buf->text->data() + buf->read, n);
    buf->read += n;
    return std::int64_t(n);
  }};
  if (!p.state->load(p.plugin, &is)) return false;
  blocks_of(p.plugin, 1, 64);
  if (callback_requested) { callback_requested = false; p.plugin->on_main_thread(p.plugin); }
  blocks_of(p.plugin, 2, 256);   // takes the loaded state's engine, and its resolver resolves
  return true;
}
// A four-corner patch through the state: set up at (0.25, 0.75) under Blend, saved, another preset played, loaded back.
// Returns the engine's osc1.detune after the load (the corners, the settings and the position all decide it); `before`
// is what it read before the save, `chunk` the saved text. With `pins` (B639) osc1.detune also holds a waypoint at the
// pad's centre and the law is TIN with Clamp off, and osc1.octave a region lock: version 4's state.
constexpr double kPin = 0.9375;   // dyadic, like the corners
double through_state(Loaded& p, const preview_bridge_ext* bridge, long long& seq, int preset, int other, double* before, std::string* chunk,
                     bool pins = false) {
  *before = blend_at(p, bridge, seq, preset, 0.25, 0.75);
  post(p.plugin, bridge, seq, "\"type\":\"modes\",\"modes\":{\"osc1.octave\":\"quantum\"},\"counts\":{\"out.level\":2}");
  if (pins) {
    post(p.plugin, bridge, seq, "\"type\":\"waypoints\",\"key\":\"osc1.detune\",\"points\":[{\"x\":0.5,\"y\":0.5,\"v\":" + num17(kPin) + "}]");
    post(p.plugin, bridge, seq, "\"type\":\"waypointLaw\",\"law\":\"tin\",\"clamp\":false");
    post(p.plugin, bridge, seq, "\"type\":\"lock\",\"key\":\"osc1.octave\",\"offsets\":[0.5,-0.25,0.125]");
  }
  blocks_of(p.plugin, 1, 256);
  if (pins) *before = bridge->engine_v(p.plugin, horde::find_param("osc1.detune")->id);
  if (!save_to(p, *chunk)) return NAN;
  morph_reset(p.plugin, bridge, seq);
  fresh(p, other);
  blocks_of(p.plugin, 1, 256);
  if (!load_from(p, *chunk)) return NAN;
  return bridge->engine_v(p.plugin, horde::find_param("osc1.detune")->id);
}

// The id of the host parameter named `name` (morph.x, morph.y), or CLAP_INVALID_ID.
clap_id host_id(const Loaded& p, const char* name) {
  clap_param_info_t info{};
  for (std::uint32_t i = 0; i < p.params->count(p.plugin); ++i)
    if (p.params->get_info(p.plugin, i, &info) && !std::strcmp(info.name, name)) return info.id;
  return CLAP_INVALID_ID;
}
// The test corners under Blend, no glide, the pad left at A, then morph.x and morph.y set as host parameter events, the
// way automation arrives (B639); returns the engine's osc1.detune after one block.
double host_xy(Loaded& p, const preview_bridge_ext* bridge, long long& seq, int preset, double x, double y) {
  morph_reset(p.plugin, bridge, seq);
  fresh(p, preset);
  post_corners(p.plugin, bridge, seq, test_corners());
  post(p.plugin, bridge, seq, "\"type\":\"morph\",\"settings\":{\"morph.glide\":0,\"morph.law\":0,\"morph.on\":1}");
  blocks_of(p.plugin, 1, 256);
  float l[256], r[256];
  Events e;
  e.param(host_id(p, "morph.x"), x);
  e.param(host_id(p, "morph.y"), y);
  process(p.plugin, e, l, r, 256);
  return bridge->engine_v(p.plugin, horde::find_param("osc1.detune")->id);
}
// The test corners under Blend at the pad's centre with the waypoint list `points` (JSON) on osc1.detune; its value.
double pinned(Loaded& p, const preview_bridge_ext* bridge, long long& seq, int preset, const std::string& points) {
  morph_reset(p.plugin, bridge, seq);
  fresh(p, preset);
  post_corners(p.plugin, bridge, seq, test_corners());
  post(p.plugin, bridge, seq, "\"type\":\"morph\",\"settings\":{\"morph.glide\":0,\"morph.law\":0,\"morph.on\":1}");
  post(p.plugin, bridge, seq, "\"type\":\"waypoints\",\"key\":\"osc1.detune\",\"points\":" + points);
  post(p.plugin, bridge, seq, "\"type\":\"position\",\"x\":0.5,\"y\":0.5");
  blocks_of(p.plugin, 1, 256);
  return bridge->engine_v(p.plugin, horde::find_param("osc1.detune")->id);
}

// ---- each overrun on its own line in the session log (B642) -----------------------------------------------------------
// With every sounding block counted as an overrun (the extension's overrun_at, 0), a chord held while the pad moves and
// then rests must leave one line per overrun the totals count, in time order, each with its block size, the morph's
// state (moving while the pad moves, still once it rests) and both unison counts as the engine holds them. The plant
// that counts overruns but never records them must read as missing lines. Each run gets its own HOME, so its log is
// the only one there.
struct OverrunLines { int lines = 0, summary = -1, moving = 0, still = 0; bool frames_ok = true, unison_ok = true, ordered = true; };
int count_of(const char* key, double v) {
  const horde::ParamInfo* row = horde::find_param(key);
  return row ? int(std::lround(row->lo + std::round(v * double(row->steps > 1 ? row->steps - 1 : 0)))) : -1;
}
OverrunLines overrun_lines(const char* clap, int preset) {
  OverrunLines out;
  const std::string before = std::getenv("HOME") ? std::getenv("HOME") : "";
  char home[] = "/tmp/engine-preview-overruns-XXXXXX";
  if (!mkdtemp(home)) return out;
  setenv("HOME", home, 1);
  mkdir((std::string(home) + "/Library").c_str(), 0755);
  Loaded q;
  const preview_bridge_ext* bridge = nullptr;
  int unison[2] = {-1, -1};
  if (q.open(clap) && (bridge = static_cast<const preview_bridge_ext*>(q.plugin->get_extension(q.plugin, kPreviewBridgeExt)))) {
    bridge->overrun_at(q.plugin, 0);
    long long seq = 0;
    morph_reset(q.plugin, bridge, seq);
    fresh(q, preset);
    post_corners(q.plugin, bridge, seq, test_corners());
    post(q.plugin, bridge, seq, "\"type\":\"morph\",\"settings\":{\"morph.glide\":0,\"morph.law\":0,\"morph.on\":1}");
    blocks_of(q.plugin, 4);   // silent, so skipped and never counted
    float l[512], r[512];
    for (int b = 0; b < 40; ++b) {
      if (b > 0 && b < 20) post(q.plugin, bridge, seq, "\"type\":\"position\",\"x\":" + num17(b / 20.0) + ",\"y\":0.5");
      Events e;
      if (b == 0) for (int k = 0; k < 4; ++k) e.note(true, 0, 9300 + k, kChord[k], kVelocity);
      process(q.plugin, e, l, r, 512);
      if (callback_requested) { callback_requested = false; q.plugin->on_main_thread(q.plugin); }
    }
    for (int k = 0; k < 2; ++k) {
      const char* key = k == 0 ? "osc1.unison" : "osc2.unison";
      unison[k] = count_of(key, bridge->engine_v(q.plugin, horde::find_param(key)->id));
    }
    q.plugin->stop_processing(q.plugin);
    q.plugin->deactivate(q.plugin);   // writes the session log
    q.plugin->destroy(q.plugin);
    const std::string list = "ls " + std::string(home) + "/Library/Logs/" + preview::identity::kIdentity.logFolder + "/session-*.tsv 2>/dev/null";
    std::string path;
    if (FILE* ls = popen(list.c_str(), "r")) {
      char line[1024];
      if (std::fgets(line, sizeof line, ls)) path = line;
      pclose(ls);
    }
    while (!path.empty() && (path.back() == '\n' || path.back() == '\r')) path.pop_back();
    std::ifstream f(path);
    std::string line;
    bool in_lines = false;
    double last = -1;
    while (std::getline(f, line)) {
      std::vector<std::string> col;
      std::stringstream cells(line);
      for (std::string c; std::getline(cells, c, '\t');) col.push_back(c);
      if (!in_lines && col.size() == 5 && col[0] == kBank[preset].name) out.summary = std::atoi(col[4].c_str());
      if (line.rfind("at_s\t", 0) == 0) { in_lines = true; continue; }
      if (!in_lines || col.size() != 7) continue;
      ++out.lines;
      const double at = std::atof(col[0].c_str());
      out.ordered = out.ordered && at > last;
      last = at;
      out.frames_ok = out.frames_ok && col[1] == kBank[preset].name && col[2] == "512";
      out.moving += col[4] == "moving";
      out.still += col[4] == "still";
      out.unison_ok = out.unison_ok && std::atoi(col[5].c_str()) == unison[0] && std::atoi(col[6].c_str()) == unison[1];
    }
  }
  setenv("HOME", before.c_str(), 1);
  return out;
}

// ---- MO-26's fade, through the plug-in and, independently, offline (B639) -------------------------------------------
// Osc 1 on in corner A only, under Blend, the pad walking from A to B over kFadeBlocks blocks while one note sounds. The
// offline side is a fresh engine and resolver of the same build, driven as the clean room's own shell drives them (item
// 35's shell_of): the preset, its polyphony capped as the plug-in caps it, the same corners, settings and positions at
// the same samples, one control interval at a time, the resolver's events after the note at a shared sample.
constexpr int kFadeBlocks = 40;
constexpr std::uint32_t kFadeBlock = 512;
double fade_x(int b) { return double(b) / kFadeBlocks; }
struct Fade { std::vector<float> out; std::vector<double> levels; };
double first_level(const std::string& morph) {
  const std::size_t at = morph.find("\"levels\":[");
  return at == std::string::npos ? NAN : std::strtod(morph.c_str() + at + 10, nullptr);
}
Fade fade_plugin(Loaded& p, const preview_bridge_ext* bridge, long long& seq, int preset) {
  morph_reset(p.plugin, bridge, seq);
  fresh(p, preset);
  for (int k = 1; k < 4; ++k) post(p.plugin, bridge, seq, "\"type\":\"corner\",\"index\":" + std::to_string(k) + ",\"values\":{\"osc1.on\":0}");
  post(p.plugin, bridge, seq, "\"type\":\"morph\",\"settings\":{\"morph.law\":0,\"morph.on\":1}");
  post(p.plugin, bridge, seq, "\"type\":\"want\",\"osc\":[],\"members\":false,\"morph\":true");
  Fade f;
  f.out.resize(2 * kFadeBlocks * kFadeBlock);
  std::vector<float> l(kFadeBlock), r(kFadeBlock);
  for (int b = 0; b < kFadeBlocks; ++b) {
    if (b > 0) post(p.plugin, bridge, seq, "\"type\":\"position\",\"x\":" + num17(fade_x(b)) + ",\"y\":0");
    Events e;
    if (b == 0) e.note(true, 0, 9200, 60, 0.8);
    process(p.plugin, e, l.data(), r.data(), kFadeBlock);
    for (std::uint32_t i = 0; i < kFadeBlock; ++i) f.out[2 * (b * kFadeBlock + i)] = l[i], f.out[2 * (b * kFadeBlock + i) + 1] = r[i];
    f.levels.push_back(first_level(morph_of(bridge->frame(p.plugin))));
  }
  Events off;
  off.note(false, 0, 9200, 60, 0);
  process(p.plugin, off, l.data(), r.data(), kFadeBlock);
  blocks_of(p.plugin, 200);
  post(p.plugin, bridge, seq, "\"type\":\"want\",\"osc\":[1,2],\"members\":false");
  morph_reset(p.plugin, bridge, seq);
  blocks_of(p.plugin, 1, 256);
  return f;
}
std::vector<float> fade_offline(int preset) {
  std::vector<float> out(2 * kFadeBlocks * kFadeBlock);
  auto e = horde::make_engine();
  auto res = horde::make_morph_resolver();
  if (!e || !res || !e->prepare(44100, int(kFadeBlock)) || !e->load_state(kBank[preset].state).ok || !res->prepare(44100)) return {};
  const horde::ParamInfo* poly = horde::find_param("voice.polyphony");
  if (poly->lo + std::round(e->param_v(poly->id) * double(poly->steps - 1)) > 8) {   // the plug-in's own cap (preview_plugin.cpp)
    horde::Event cap;
    cap.type = horde::EventType::Param;
    cap.param_id = poly->id;
    cap.value = v_of_count(*poly, 8);
    e->flush(&cap, 1);
  }
  std::vector<double> by_id(horde::manifest_id_span(), 0.0);
  for (std::size_t i = 0; i < horde::manifest_size(); ++i) by_id[horde::manifest_param(i).id] = e->param_v(horde::manifest_param(i).id);
  const std::string t0 = e->ratios(0), t1 = e->ratios(1);
  res->set_corner(0, by_id.data(), t0.c_str(), t1.c_str(), 0);
  by_id[horde::find_param("osc1.on")->id] = 0;
  for (int k = 1; k < 4; ++k) res->set_corner(k, by_id.data(), t0.c_str(), t1.c_str(), 0);
  double v[preview::morph::kSettings];
  for (int i = 0; i < preview::morph::kSettings; ++i) v[i] = preview::morph::default_v(i);
  v[preview::morph::kLaw] = 0;
  v[preview::morph::kOn] = 1;
  res->set_settings(preview::morph::decode(v), 0);
  res->set_position(0, 0, 0);
  const std::uint64_t ci = 29;   // PA-3 at 44.1 kHz: round(44100 / 1500)
  std::vector<horde::MorphEvent> got(4096);
  std::vector<horde::Event> events;
  std::uint64_t clock = 0;
  horde2::underFlushToZero([&] {
    for (int b = 0; b < kFadeBlocks; ++b) {
      if (b > 0) res->set_position(fade_x(b), 0, clock);
      for (std::uint32_t pos = 0; pos < kFadeBlock;) {
        const std::uint32_t span = std::uint32_t(std::min<std::uint64_t>(kFadeBlock - pos, ci - clock % ci));
        events.clear();
        if (b == 0 && pos == 0) {
          horde::Event on;
          on.type = horde::EventType::NoteOn;
          on.note_id = 9200, on.channel = 0, on.key = 60, on.value = 0.8;
          events.push_back(on);
        }
        const std::size_t n = res->process(span, got.data(), got.size());
        for (std::size_t i = 0; i < n; ++i) {
          const horde::MorphEvent& m = got[i];
          horde::Event ev;
          ev.sample = std::uint32_t(m.sample - clock);
          if (m.kind == horde::MorphEvent::Kind::Param) ev.type = horde::EventType::Param, ev.param_id = m.param_id, ev.value = m.value, ev.landing = m.landing;
          else if (m.kind == horde::MorphEvent::Kind::Level) ev.type = horde::EventType::MorphLevel, ev.integer = m.source, ev.value = m.value;
          else if (m.kind == horde::MorphEvent::Kind::Tables) ev.type = horde::EventType::TableBlend, ev.integer = m.osc, ev.tables = &m.tables, ev.landing = m.landing;
          else if (m.kind == horde::MorphEvent::Kind::Ratios) { e->set_ratios(m.osc, m.text); continue; }   // at the span's start: its boundary
          else continue;
          events.push_back(ev);
        }
        float l[kFadeBlock], r[kFadeBlock];
        e->process(events.data(), events.size(), nullptr, 0, l, r, int(span));
        for (std::uint32_t i = 0; i < span; ++i) {
          const std::size_t at = std::size_t(b) * kFadeBlock + pos + i;
          out[2 * at] = std::isfinite(l[i]) ? l[i] : 0.0f;
          out[2 * at + 1] = std::isfinite(r[i]) ? r[i] : 0.0f;
        }
        pos += span;
        clock += span;
      }
    }
  });
  return out;
}

int find_preset(const char* name) {
  for (int i = 0; i < kBankSize; ++i)
    if (!std::strcmp(kBank[i].name, name)) return i;
  return -1;
}

// ---- B645's demo bank ------------------------------------------------------------------------------------------------
// One corner object of a morph member ("{\"key\":v,...}") as key and v pairs: keys are quoted and hold no comma.
std::vector<std::pair<std::string, double>> pairs_of(const std::string& object) {
  std::vector<std::pair<std::string, double>> out;
  for (std::size_t at = object.find('"'); at != std::string::npos;) {
    const std::size_t close = object.find('"', at + 1);
    if (close == std::string::npos) break;
    out.emplace_back(object.substr(at + 1, close - at - 1), std::strtod(object.c_str() + close + 2, nullptr));
    const std::size_t comma = object.find(',', close);
    at = comma == std::string::npos ? comma : object.find('"', comma);
  }
  return out;
}
// A demo loaded through the page's preset message, read in the frame that completes the load, where the page adopts
// every corner (device.js, adopt): corner A's row count, how many rows of each other corner differ from A's, whether
// the morph is on, and the four corner objects as sent.
// The rows a frame carries: every row the engine plays, the closed ones too, since a page's copy of a sound holds the sound.
int frame_rows() {
  int n = 0;
  for (std::size_t i = 0; i < horde::manifest_size(); ++i) n += horde::manifest_param(i).reserved ? 0 : 1;
  return n;
}
struct DemoLoad { int rows_a = 0, apart[4] = {}; bool on = false; std::string corner[4]; };
DemoLoad demo_load(Loaded& p, const preview_bridge_ext* bridge, long long& seq, int demo) {
  post(p.plugin, bridge, seq, "\"type\":\"want\",\"osc\":[],\"members\":false,\"morph\":true");
  const std::string m = morph_of(send_until_acked(p.plugin, bridge, seq, "\"type\":\"preset\",\"index\":" + std::to_string(demo)));
  DemoLoad out;
  for (int k = 0; k < 4; ++k) out.corner[k] = corner_in(m, k);
  const auto a = pairs_of(out.corner[0]);
  out.rows_a = int(a.size());
  for (int k = 1; k < 4; ++k)
    for (const auto& [key, v] : pairs_of(out.corner[k]))
      for (const auto& [ka, va] : a)
        if (ka == key && va != v) ++out.apart[k];
  out.on = number_after(m, "morph.on") == 1;
  return out;
}
// The pad to (x, y) as host automation moves it (morph.x and morph.y, B639).
void pad_to(Loaded& p, double x, double y) {
  float l[256], r[256];
  Events e;
  e.param(host_id(p, "morph.x"), x);
  e.param(host_id(p, "morph.y"), y);
  process(p.plugin, e, l, r, 256);
}
// A factory preset after a demo, the pad at the centre with the demo's morph still on (a load keeps the settings): the
// chord from the fresh engine's first sample, through the host's Preset as play() loads it.
std::vector<float> factory_after_demo(Loaded& p, const preview_bridge_ext* bridge, long long& seq, int demo, int factory) {
  (void)demo_load(p, bridge, seq, demo);
  pad_to(p, 0.5, 0.5);
  return play(p, factory, {128});
}

// The demo bank's checks (B645), each instance its own. A demo loads its four corners (the control: a build that never
// loads corners B to D reads every corner as A), its morph comes back through a saved chunk, and a factory preset loaded
// after it still plays bit for bit as the engine's offline render (the control: a load that fills corner A only keeps
// the demo's other corners, and the pad between them is heard).
void demo_checks(const char* clap, const char* plant, const char* plant_map, int factory) {
  int first = -1, demos = 0;
  bool placed = true;
  for (int i = 0; i < kBankSize; ++i) {
    const bool demo = kBank[i].morph != nullptr;
    if (demo && first < 0) first = i;
    demos += demo;
    placed = placed && demo == (i >= kFirstDemo) && (!demo || !std::strncmp(kBank[i].name, "Demo (morph): ", 14));
  }
  check(!std::strcmp(kBank[0].name, "Init") && first == kFirstDemo && demos > 0 && placed, "Init is first, and the demos follow the dry presets: " + std::to_string(kFirstDemo) + " of them, then " +
                                                          std::to_string(demos) + " named \"Demo (morph): ...\"");
  if (first < 0) return;
  Loaded p;
  check(p.open(clap), "a fresh instance for the demo bank loads");
  const auto* bridge = static_cast<const preview_bridge_ext*>(p.plugin->get_extension(p.plugin, kPreviewBridgeExt));
  if (!bridge) return;
  long long seq = 0;
  (void)send_until_acked(p.plugin, bridge, seq, "\"type\":\"hello\"");
  bool all = true;
  std::string detail;
  DemoLoad first_load;
  for (int d = 0; d < kBankSize; ++d) {
    if (!kBank[d].morph) continue;
    const DemoLoad l = demo_load(p, bridge, seq, d);
    if (d == first) first_load = l;
    const bool ok = l.rows_a == frame_rows() && l.apart[1] > 0 && l.apart[2] > 0 && l.apart[3] > 0 && l.on;
    all = all && ok;
    detail += std::string(detail.empty() ? "" : ", ") + std::to_string(l.apart[1]) + "/" + std::to_string(l.apart[2]) + "/" + std::to_string(l.apart[3]) + (ok ? "" : " (!)");
  }
  check(all, "every demo, and every test patch with corners, loads with the morph on and corners B, C and D apart from A, in the frame that completes the load (rows apart: " + detail + ")");

  // Through a saved chunk: the demo, another preset, the chunk back; a hello then resends every corner.
  (void)demo_load(p, bridge, seq, first);
  std::string chunk;
  check(save_to(p, chunk), "a demo saves");
  std::printf("     the first demo's chunk: %zu bytes\n", chunk.size());
  fresh(p, factory);
  blocks_of(p.plugin, 1, 256);
  check(load_from(p, chunk), "and loads");
  const std::string back = morph_of(send_until_acked(p.plugin, bridge, seq, "\"type\":\"hello\""));
  bool same = true;
  for (int k = 0; k < 4; ++k) same = same && !first_load.corner[k].empty() && corner_in(back, k) == first_load.corner[k];
  check(same && number_after(back, "morph.on") == 1, "its four corners and the morph come back from the chunk exactly, through another preset");

  const std::vector<float> reference = offline(factory);
  const std::vector<float> heard = factory_after_demo(p, bridge, seq, first, factory);
  const std::size_t at = first_difference(heard, reference);
  check(at == heard.size() && peak(heard) > 0, std::string(kBank[factory].name) + " after a demo, the pad at the centre: bit-identical to the engine's offline render" +
                                                   (at == heard.size() ? "" : " (first difference at value " + std::to_string(at) + ")"));
  p.plugin->stop_processing(p.plugin);
  p.plugin->deactivate(p.plugin);
  p.plugin->destroy(p.plugin);

  if (plant) {
    Loaded q;
    check(q.open(plant), "the plant build loads for the demo bank");
    const auto* qb = static_cast<const preview_bridge_ext*>(q.plugin->get_extension(q.plugin, kPreviewBridgeExt));
    if (qb) {
      long long qs = 0;
      (void)send_until_acked(q.plugin, qb, qs, "\"type\":\"hello\"");
      const DemoLoad l = demo_load(q, qb, qs, first);
      check(l.rows_a == frame_rows() && l.apart[1] == 0 && l.apart[2] == 0 && l.apart[3] == 0,
            "control: a loader that fills all four corners with A reads every corner as A");
    }
    q.plugin->stop_processing(q.plugin);
    q.plugin->deactivate(q.plugin);
    q.plugin->destroy(q.plugin);
  }
  if (plant_map) {
    Loaded q;
    check(q.open(plant_map), "the shifted-key-map plant loads for the demo bank");
    const auto* qb = static_cast<const preview_bridge_ext*>(q.plugin->get_extension(q.plugin, kPreviewBridgeExt));
    if (qb) {
      long long qs = 0;
      (void)send_until_acked(q.plugin, qb, qs, "\"type\":\"hello\"");
      const std::vector<float> kept = factory_after_demo(q, qb, qs, first, factory);
      check(first_difference(kept, reference) != kept.size(), "control: a load that fills corner A only keeps the demo's other corners, and misses the offline render");
    }
    q.plugin->stop_processing(q.plugin);
    q.plugin->deactivate(q.plugin);
    q.plugin->destroy(q.plugin);
  }
}

}  // namespace

// ---- B714: the rack's slots, through the plug-in, generated from its own hello.slots --------------------------------
// Every check below reads the slots the build publishes in its hello reply (rack/descriptor.h), so none names a module:
// the default plug-in and the test configuration (with the do-nothing test module added by data alone) run the same
// code. Its value laws are written out again here from tools/rack/law.h's statement (lin, log, step, io), so the
// plug-in's conversions are held to a second implementation. The references and controls:
//   preview-plant-norack           the rack with no module at all: what every preset must be, bit for bit, with every
//                                  slot off (it stands in for B660's no-filter and B710's no-Scape builds)
//   preview-plant-rack-idle        the idle engine's skip cuts every slot (B710's reverb-idle plant, generic)
//   preview-plant-silent-refusal   a refused chunk says nothing
//   preview-plant-map, -droptest   the page's key map one row off; the page's rack-key sets dropped (B711's, kept)
//   preview-plant-module-branch    (test configuration) one `if (module == ...)` planted in state_save
//   preview-plant-rack-noftz       the rack called outside flush-to-zero (the slot meters' unflushed count must see it)
//   preview-plant-rack-novalues    the rack that never sends a value (the deaf control of the Scape checks)
// What runs in tools/rack_check.py instead, on the rack alone: true bypass at +-6 dB of owned and supplied I/O gains,
// deaf and values-dropped, the idle cut against an early, a level and a never cut, the corner sweep, a dropped slot
// record, a load through the dry state, the constants cap, and a reader that drops the legacy lines
// (tools/rack/tests/rack_test.cpp and its plants).
struct Descriptor {
  std::string key, name, unit;
  clap_id id = CLAP_INVALID_ID;
  double min = 0, max = 0, def = 0;
  bool stepped = false;
  std::vector<std::string> labels;
  // Where the published form is module units (a pre-B714 alias published so), the key's law: the host value is then
  // the units' place by it. Filled from hello.slots by id.
  bool plain = false;
  std::string law;
  double lo = 0, hi = 1;
};
struct SlotKey {
  std::string key, name, cls, law, unit;
  clap_id id = CLAP_INVALID_ID;
  double min = 0, max = 1, def = 0;
  bool stepped = false;
  std::vector<std::string> labels;
  int steps = 0;   // the option count of a stepped key whose options have no names
  double last() const { return double(labels.empty() ? steps : int(labels.size())) - 1; }
};
struct SlotDesc {
  int n = 0;
  std::string module, name;
  bool usable = false, owns_io = false;
  double budget = 0;
  SlotKey on;
  std::vector<SlotKey> keys;
};
struct RackHello {
  std::string frame, rule;
  bool read = false;
  std::vector<Descriptor> aliases, mods;   // mods: the LFOs' rows and the macros, no slot's
  std::vector<SlotDesc> slots, master;   // master: the device's fixed last stage, at most one, which no slot check drives
  std::vector<std::string> refused;
};

// tools/rack/law.h's laws, written again: v by the key's law, and the host form (v, or a stepped key's option index).
double v_by_law(const std::string& law, double lo, double hi, double u) {
  if (!(hi != lo)) return 0;
  if (law == "log") return std::log(u / lo) / std::log(hi / lo);
  return (u - lo) / (hi - lo);
}
double host_form(const SlotKey& k, double u) {
  const double v = v_by_law(k.stepped ? "lin" : k.law, k.min, k.max, u);
  return k.stepped ? std::round(v * k.last()) : v;
}
double host_max(const SlotKey& k) { return k.stepped ? k.last() : 1.0; }

RackHello rack_hello(Loaded& p, const preview_bridge_ext* bridge, long long& seq) {
  RackHello h;
  h.frame = send_until_acked(p.plugin, bridge, seq, "\"type\":\"hello\"");
  try {
    const choc::value::Value doc = choc::json::parse(h.frame);
    const auto key_of = [](const choc::value::ValueView& r) {
      SlotKey k;
      k.key = std::string(r["key"].getString());
      k.id = clap_id(r["id"].get<double>());
      if (r.hasObjectMember("name")) k.name = std::string(r["name"].getString());
      if (r.hasObjectMember("cls")) k.cls = std::string(r["cls"].getString());
      if (r.hasObjectMember("law")) k.law = std::string(r["law"].getString());
      if (r.hasObjectMember("unit")) k.unit = std::string(r["unit"].getString());
      if (r.hasObjectMember("min")) k.min = r["min"].get<double>(), k.max = r["max"].get<double>(), k.def = r["default"].get<double>();
      else if (r.hasObjectMember("default")) k.def = r["default"].get<double>();   // a switch that starts on
      if (r.hasObjectMember("stepped")) k.stepped = r["stepped"].getBool();
      if (r.hasObjectMember("steps")) k.steps = int(r["steps"].get<double>());
      if (r.hasObjectMember("labels"))
        for (std::uint32_t i = 0; i < r["labels"].size(); ++i) k.labels.emplace_back(r["labels"][i].getString());
      return k;
    };
    const auto slots = doc["hello"]["slots"];
    for (std::uint32_t i = 0; i < slots["refused"].size(); ++i) h.refused.emplace_back(slots["refused"][i].getString());
    for (std::uint32_t s = 0; s < slots["slots"].size(); ++s) {
      const auto d = slots["slots"][s];
      SlotDesc sd;
      sd.n = int(d["slot"].get<double>());
      sd.module = std::string(d["module"].getString());
      sd.name = std::string(d["name"].getString());
      sd.usable = d["usable"].getBool();
      sd.owns_io = d["owns_io"].getBool();
      sd.budget = d["budget"]["bytes"].get<double>();
      sd.on = key_of(d["on"]);
      sd.on.stepped = true;
      sd.on.labels = {"off", "on"};
      sd.on.name = sd.name + " on";
      for (std::uint32_t k = 0; k < d["keys"].size(); ++k) sd.keys.push_back(key_of(d["keys"][k]));
      (d.hasObjectMember("master") ? h.master : h.slots).push_back(sd);
    }
    const auto preview = doc["hello"]["preview"];
    h.rule = std::string(preview["value"].getString());
    for (std::uint32_t i = 0; i < preview["rows"].size(); ++i) {
      const auto r = preview["rows"][i];
      Descriptor d;
      d.key = std::string(r["key"].getString());
      d.name = std::string(r["name"].getString());
      d.unit = std::string(r["unit"].getString());
      d.id = clap_id(r["id"].get<double>());
      d.min = r["min"].get<double>();
      d.max = r["max"].get<double>();
      d.def = r["default"].get<double>();
      d.stepped = r["stepped"].getBool();
      if (r.hasObjectMember("labels"))
        for (std::uint32_t k = 0; k < r["labels"].size(); ++k) d.labels.emplace_back(r["labels"][k].getString());
      (d.key.rfind("lfo", 0) == 0 || d.key.rfind("macro", 0) == 0 ? h.mods : h.aliases).push_back(d);
    }
    h.read = true;
  } catch (const std::exception&) {}
  // An alias published in module units carries its key's law, so its host value can be computed here.
  for (Descriptor& d : h.aliases)
    for (const SlotDesc& s : h.slots)
      for (const SlotKey& k : s.keys)
        if (k.id == d.id && !(d.min == 0 && d.max == host_max(k))) d.plain = true, d.law = k.stepped ? "lin" : k.law, d.lo = k.min, d.hi = k.max;
  return h;
}
// Every slot's switch and key, as the page's audit drives them: v is the host value's place on its host range.
std::vector<Descriptor> slot_descriptors(const RackHello& h) {
  std::vector<Descriptor> out;
  for (const auto* list : {&h.slots, &h.master})
   for (const SlotDesc& s : *list)
    for (int k = -1; k < int(s.keys.size()); ++k) {
      const SlotKey& key = k < 0 ? s.on : s.keys[std::size_t(k)];
      Descriptor d;
      d.key = key.key;
      d.name = key.name;
      d.id = key.id;
      d.max = host_max(key);
      d.def = k < 0 ? key.def : host_form(key, key.def);
      d.stepped = key.stepped;
      d.labels = key.labels;
      out.push_back(d);
    }
  return out;
}
const SlotKey* slot_key(const RackHello& h, clap_id id) {
  for (const auto* list : {&h.slots, &h.master})
    for (const SlotDesc& s : *list) {
      if (s.on.id == id) return &s.on;
      for (const SlotKey& k : s.keys)
        if (k.id == id) return &k;
    }
  return nullptr;
}
// The host value a page's v names: the convention the reply states, written again here from its rule.
// The product in its own statement: in one expression clang may fuse it into an fma, an ulp off the plug-in's value.
double host_of(const Descriptor& d, double v) {
  const double scaled = d.stepped ? std::round(v * (d.max - d.min)) : v * (d.max - d.min);
  const double published = std::clamp(d.min + scaled, d.min, d.max);
  if (!d.plain) return published;
  const double place = v_by_law(d.law, d.lo, d.hi, published);
  return d.stepped ? std::round(place * (d.max - d.min)) : place;
}
// Each slot key against the plug-in's CLAP parameter of the same id, and every rack host parameter described once.
// Returns the first difference ("" for none).
constexpr int kModRows = 4 * 17 + 8, kModHost = 4 * 6 + 8;   // MS-40: an LFO's rate, sync, division, triplet, dotted and retrig, and the macros
std::string descriptor_miss(Loaded& p, const RackHello& h, int engine_rows) {
  const std::uint32_t n = p.params->count(p.plugin);
  const std::vector<Descriptor> rows = slot_descriptors(h);
  const int others = 1 + engine_rows + 2 + (preview::kGlideParams - preview::kLaw) + kModHost;   // Preset, the engine's rows, the morph's pair, the glide's, the modulation's
  if (int(n) - others != int(rows.size()))
    return "the host has " + std::to_string(int(n) - others) + " rack parameters, hello.slots describes " + std::to_string(rows.size());
  for (const Descriptor& d : rows) {
    clap_param_info_t info{};
    bool found = false;
    for (std::uint32_t i = 0; i < n && !found; ++i) found = p.params->get_info(p.plugin, i, &info) && info.id == d.id;
    if (!found) return d.key + ": no host parameter has its id";
    const bool stepped = (info.flags & CLAP_PARAM_IS_STEPPED) != 0;
    if (d.name != info.name || info.min_value != 0 || d.max != info.max_value || d.def != info.default_value || d.stepped != stepped)
      return d.key + ": its name, host range, default or stepping differs from the host's " + info.name;
    // The host's option texts are the pre-B714 ones where the ledger freezes them (the alias of the same id), else
    // the manifest's that hello.slots lists.
    const std::vector<std::string>* labels = &d.labels;
    for (const Descriptor& a : h.aliases)
      if (a.id == d.id && a.stepped && a.labels.size() == d.labels.size()) labels = &a.labels;
    for (std::size_t k = 0; stepped && k < labels->size(); ++k) {
      char text[64] = "";
      p.params->value_to_text(p.plugin, d.id, double(k), text, sizeof text);
      if ((*labels)[k] != text) return d.key + ": label " + (*labels)[k] + " where the host reads " + text;
    }
    // A continuous key's text at the top of its range is plain digits, never %g's exponent ("2e+04 Hz").
    if (!stepped) {
      char text[64] = "";
      p.params->value_to_text(p.plugin, d.id, d.max, text, sizeof text);
      if (std::string(text).find("e+") != std::string::npos) return d.key + ": the host reads its maximum as " + text;
    }
  }
  for (const Descriptor& a : h.aliases) {
    clap_param_info_t info{};
    bool found = false;
    for (std::uint32_t i = 0; i < n && !found; ++i) found = p.params->get_info(p.plugin, i, &info) && info.id == a.id;
    if (!found || a.name != info.name) return a.key + ": the alias names no host parameter of its id and name";
    if (!a.plain && (a.max != info.max_value || a.def != info.default_value)) return a.key + ": a host-form alias whose range or default is not its parameter's";
  }
  int mod_host = 0;
  for (const Descriptor& m : h.mods) {
    clap_param_info_t info{};
    bool found = false;
    for (std::uint32_t i = 0; i < n && !found; ++i) found = p.params->get_info(p.plugin, i, &info) && info.id == m.id;
    if (!found) continue;   // the page alone sets it
    ++mod_host;
    if (m.name != info.name || m.max != info.max_value || m.def != info.default_value || m.stepped != ((info.flags & CLAP_PARAM_IS_STEPPED) != 0)) return m.key + ": not its host parameter's name, range, default or stepping";
    for (std::size_t k = 0; m.stepped && k < m.labels.size(); ++k) {
      char text[64] = "";
      p.params->value_to_text(p.plugin, m.id, double(k), text, sizeof text);
      if (m.labels[k] != text) return m.key + ": label " + m.labels[k] + " where the host reads " + text;
    }
  }
  if (int(h.mods.size()) != kModRows || mod_host != kModHost) return "hello.preview describes " + std::to_string(h.mods.size()) + " rows of the modulation, the host has " + std::to_string(mod_host);
  return "";
}
// One message, run with blocks whose output events are recorded, until it is acknowledged; the acknowledging frame.
std::string send_heard(const clap_plugin_t* plugin, const preview_bridge_ext* bridge, long long& seq, const std::string& body, Heard& heard) {
  const long long mine = ++seq;
  bridge->receive(plugin, ("{\"seq\":" + std::to_string(mine) + "," + body + "}").c_str());
  for (int round = 0; round < 6; ++round) {
    float l[256], r[256];
    Events none;
    process(plugin, none, l, r, 256, &heard);
    const std::string frame = bridge->frame(plugin);
    if (ack_of(frame) >= mine) return frame;
  }
  return "";
}
std::string set_body(const std::string& key, double v) {
  char body[200];
  std::snprintf(body, sizeof body, "\"type\":\"set\",\"values\":{\"%s\":%.17g}", key.c_str(), v);
  return body;
}
// The mapping audit (B711's, every rack key now): each key set from the page to a v unlike its own, then a second, must
// reach the host as one gesture (begin, value, end) at that v's host value, read back from the host, and come back in
// the next frame's params as the page's v exactly. A stepped row goes to its last option and its first. Returns the
// keys that failed.
std::vector<std::string> audit_keys(Loaded& p, const preview_bridge_ext* bridge, long long& seq, const std::vector<Descriptor>& rows) {
  std::vector<std::string> failed;
  bridge->frame(p.plugin);
  for (const Descriptor& d : rows) {
    double now = NAN;
    p.params->get_value(p.plugin, d.id, &now);
    std::vector<double> targets;
    if (d.stepped) targets = now == host_of(d, 1) ? std::vector<double>{0.0, 1.0} : std::vector<double>{1.0, 0.0};
    else targets = now == host_of(d, 0.375) ? std::vector<double>{0.625, 0.375} : std::vector<double>{0.375, 0.625};
    bool ok = true;
    for (double v : targets) {
      Heard heard;
      const std::string frame = send_heard(p.plugin, bridge, seq, set_body(d.key, v), heard);
      const double host = host_of(d, v);
      double back = NAN;
      p.params->get_value(p.plugin, d.id, &back);
      const std::vector<std::tuple<char, clap_id, double>> want = {{'b', d.id, 0.0}, {'v', d.id, host}, {'e', d.id, 0.0}};
      ok = ok && back == host && param_in(frame, d.key.c_str()) == v && heard.list == want;
    }
    if (!ok) failed.push_back(d.key);
  }
  return failed;
}
void close_instance(Loaded& l) {
  if (!l.plugin) return;
  for (std::size_t i = held_fx.size(); i-- > 0;)   // a closed instance's held values die with it (its address may be reused)
    if (held_fx[i].plugin == l.plugin) held_fx.erase(held_fx.begin() + std::ptrdiff_t(i));
  l.plugin->stop_processing(l.plugin);
  l.plugin->deactivate(l.plugin);
  l.plugin->destroy(l.plugin);
}
// An instance a run left deactivated: destroyed as it is (CLAP allows no deactivate of an inactive plug-in).
void close_inactive(Loaded& l) {
  if (!l.plugin) return;
  for (std::size_t i = held_fx.size(); i-- > 0;)
    if (held_fx[i].plugin == l.plugin) held_fx.erase(held_fx.begin() + std::ptrdiff_t(i));
  l.plugin->destroy(l.plugin);
}
const preview_bridge_ext* bridge_of(Loaded& l) {
  return l.plugin ? static_cast<const preview_bridge_ext*>(l.plugin->get_extension(l.plugin, kPreviewBridgeExt)) : nullptr;
}
// Host values set in one block, as a host's automation would.
void set_hosts(Loaded& p, const std::vector<std::pair<clap_id, double>>& values) {
  float l[64], r[64];
  Events e;
  for (const auto& [id, v] : values) e.param(id, v);
  process(p.plugin, e, l, r, 64);
}
// Every slot off, then the ones named on: a slot turned on starts cleared (rack.h), so a render starts from nothing.
void only_on(Loaded& p, const RackHello& h, const std::vector<int>& on) {
  std::vector<std::pair<clap_id, double>> off, start;
  for (const SlotDesc& s : h.slots) off.emplace_back(s.on.id, 0);
  for (int s : on) start.emplace_back(h.slots[std::size_t(s)].on.id, 1);
  set_hosts(p, off);
  set_hosts(p, start);
}
// One note, released at 0.3 s, then silence to 4 s, in blocks of 512: the engine falls silent and its idle skip runs,
// so whatever sounds late is the slots' tails. Interleaved. The slots in `on` are switched on in the note's own first
// block, every other slot off, so no slot hears silence before the note (a module with free-running state, a reverb's
// modulation, would otherwise run on through those blocks in one render and skip them in another). `unmetered`: blocks
// whose output sounds while the frame after them reads the output peak as 0 (the idle path skipped a block's guard and
// meter although a slot wrote it).
constexpr std::uint32_t kTailFrames = 44100 * 4, kTailOff = 44100 * 3 / 10;
// The window a tail is judged in: from well after the note's own sound has ended (the smoke presets chosen fall
// silent within 1.2 s of their note-off at 0.3 s) to the end of the render.
constexpr double kTailFromBoundS = 1.5, kTailToBoundS = 4;
// "Most of them make sound": the share of the bank an off-is-bit-identical pass must hear, so two dead builds can't pass.
constexpr int kLoudPresetsThreshold = kBankSize / 2;
std::vector<float> play_tail(Loaded& p, int preset, const std::vector<clap_id>& on = {}, const std::vector<clap_id>& off = {}, int* unmetered = nullptr) {
  std::vector<std::pair<clap_id, double>> offs;
  for (clap_id id : off) offs.emplace_back(id, 0);
  set_hosts(p, offs);
  fresh(p, preset);
  const preview_bridge_ext* bridge = bridge_of(p);
  std::vector<float> l(kTailFrames), r(kTailFrames);
  if (unmetered) *unmetered = 0;
  for (std::uint32_t pos = 0; pos < kTailFrames; pos += 512) {
    const std::uint32_t n = std::min<std::uint32_t>(512, kTailFrames - pos);
    Events e;
    if (pos == 0)
      for (clap_id id : on) e.param(id, 1);
    if (pos == 0) e.note(true, 0, 1, 60, kVelocity);
    if (kTailOff >= pos && kTailOff < pos + n) e.note(false, kTailOff - pos, 1, 60, 0);
    process(p.plugin, e, l.data() + pos, r.data() + pos, n);
    if (callback_requested) { callback_requested = false; p.plugin->on_main_thread(p.plugin); }
    if (unmetered && bridge) {
      const std::string frame = bridge->frame(p.plugin);
      const std::size_t at = frame.find("\"out\":{\"peak\":");
      const double metered = at == std::string::npos ? 0 : std::strtod(frame.c_str() + at + 14, nullptr);
      bool sounds = false;
      for (std::uint32_t i = pos; i < pos + n && !sounds; ++i) sounds = l[i] != 0 || r[i] != 0;
      if (sounds && !(metered > 0)) ++*unmetered;
    }
  }
  std::vector<float> interleaved(2 * kTailFrames);
  for (std::uint32_t i = 0; i < kTailFrames; ++i) { interleaved[2 * i] = l[i]; interleaved[2 * i + 1] = r[i]; }
  return interleaved;
}
double energy_between(const std::vector<float>& x, double from_s, double to_s) {
  double e = 0;
  for (std::size_t i = 2 * std::size_t(from_s * 44100); i < 2 * std::size_t(to_s * 44100) && i < x.size(); ++i) e += double(x[i]) * double(x[i]);
  return e;
}
// The session logs under `home`, read whole.
std::string logs_under(const std::string& home) {
  std::string all;
  const std::string list = "cat " + home + "/Library/Logs/" + preview::identity::kIdentity.logFolder + "/session-*.tsv 2>/dev/null";
  if (FILE* f = popen(list.c_str(), "r")) {
    char buf[4096];
    for (std::size_t got; (got = std::fread(buf, 1, sizeof buf, f)) > 0;) all.append(buf, got);
    pclose(f);
  }
  return all;
}
// A fresh HOME for one instance's session log, so its lines are its own.
std::string scratch_home() {
  char home[] = "/tmp/engine-preview-rack-XXXXXX";
  if (!mkdtemp(home)) return "";
  mkdir((std::string(home) + "/Library").c_str(), 0755);
  return home;
}

// No render but a HotRender tripped the guard. Its control: a burst planted on an instance of its own is seen.
void trip_verdict(const char* clap) {
  std::string named;
  for (const auto& t : unplanned_trips) named += "; " + t;
  check(unplanned_trips.empty(), "no render but those meant to be hot tripped the trip guard (" + std::to_string(unplanned_trips.size()) + named + ")");
  unplanned_trips.clear();
  Loaded p;
  const preview_bridge_ext* bridge = p.open(clap) ? bridge_of(p) : nullptr;
  if (bridge) {
    Events none;
    float l[64], r[64];
    process(p.plugin, none, l, r, 64);
    const bool quiet = unplanned_trips.empty();
    bridge->plant_output(p.plugin, 10, 64);
    std::printf("     planted, for the control:\n");
    process(p.plugin, none, l, r, 64);
    check(quiet && unplanned_trips.size() == 1, "control: a planted burst outside them is seen, and nothing before it");
  } else {
    check(false, "control: the plug-in didn't open for the planted burst");
  }
  close_instance(p);
  unplanned_trips.clear();
}

// The generated checks, on one build. `label` names it in the report ("default", "test configuration").
void rack_checks(const char* clap, const char* norack, const char* rack_idle, const char* plant_map, const char* droptest, const char* label,
                 int engine_rows) {
  const std::string tag = std::string("rack (") + label + "): ";
  Loaded p;
  // (4) and its CPU report set slots up and then play presets, and each play changes preset first (fresh()), which since
  // S2 loads the rack dry: `p` holds its FX across that change (Loaded::hold_fx), so these hear the slots they set, as
  // on main before S2. Each has a control that reads the slots on.
  p.hold_fx = true;
  check(open_dry(p, clap), tag + "the plug-in loads");
  const preview_bridge_ext* bridge = bridge_of(p);
  if (!bridge) return;
  long long seq = 0;

  // (1) hello.slots: every slot, every key, each held to its own host parameter; the aliases beside them.
  const RackHello h = rack_hello(p, bridge, seq);
  for (const std::string& r : h.refused) std::printf("     refused: %s\n", r.c_str());
  std::string list;
  for (const SlotDesc& s : h.slots) list += " fx/" + std::to_string(s.n) + "=" + s.module + "(" + std::to_string(s.keys.size()) + " keys, budget " + std::to_string(int(s.budget)) + " B)";
  std::printf("     %s hello.slots:%s; %zu pre-B714 aliases\n", label, list.c_str(), h.aliases.size());
  bool usable = h.read && !h.slots.empty() && h.refused.empty();
  for (const SlotDesc& s : h.slots) usable = usable && s.usable;
  check(usable, tag + "hello.slots publishes every slot, each usable, nothing refused");
  const std::string miss = descriptor_miss(p, h, engine_rows);
  check(miss.empty(), tag + "each slot's switch and key is its host parameter's own id, name, host range, default, stepping and option names; each alias names its parameter" +
                          (miss.empty() ? std::string() : " (" + miss + ")"));
  {
    bool at_defaults = true;
    for (const Descriptor& d : slot_descriptors(h)) at_defaults = at_defaults && param_in(h.frame, d.key.c_str()) == (d.def - d.min) / (d.max - d.min);
    check(at_defaults, tag + "the frame that answers hello carries every rack key in params, at its default's v");
  }

  // (2) The page reaches every rack key, by MO-28's name and by the aliases, as one gesture each, and gets its v back.
  {
    std::vector<Descriptor> rows = slot_descriptors(h);
    rows.insert(rows.end(), h.aliases.begin(), h.aliases.end());
    const std::vector<std::string> failed = audit_keys(p, bridge, seq, rows);
    std::string names;
    for (const auto& k : failed) names += " " + k;
    std::printf("     rack-key audit: %d of %zu keys reach the host and come back exactly%s%s\n", int(rows.size() - failed.size()), rows.size(), failed.empty() ? "" : "; failed:", names.c_str());
    check(!rows.empty() && failed.empty(), tag + "every rack key set from the page reaches the host as begin, value, end at its v's host value, and the frame gives the v back");
    Heard heard;
    const std::string frame = send_heard(p.plugin, bridge, seq, "\"type\":\"set\",\"values\":{\"fx/99/none\":0.5,\"preview.nope.none\":0.5}", heard);
    const std::size_t refused = frame.find("\"refused\":{\"unknown\":[");
    check(refused != std::string::npos && frame.find("\"fx/99/none\"", refused) != std::string::npos && frame.find("\"preview.nope.none\"", refused) != std::string::npos &&
              heard.list.empty(),
          tag + "an unknown rack key is refused and listed in refused.unknown, reaching neither host nor frame");
    if (plant_map) {
      Loaded q;
      const auto* qb = q.open(plant_map) ? bridge_of(q) : nullptr;
      long long qs = 0;
      const RackHello qh = qb ? rack_hello(q, qb, qs) : RackHello{};
      const std::size_t wrong = qb ? audit_keys(q, qb, qs, slot_descriptors(qh)).size() : 0;
      check(!qh.slots.empty() && wrong > 0, tag + "control: with the key map one row off, the rack-key audit fails " + std::to_string(wrong) + " keys");
      close_instance(q);
    }
    if (droptest) {
      Loaded q;
      const auto* qb = open_dry(q, droptest) ? bridge_of(q) : nullptr;
      long long qs = 0;
      const RackHello qh = qb ? rack_hello(q, qb, qs) : RackHello{};
      const std::vector<Descriptor> qrows = slot_descriptors(qh);
      const std::size_t wrong = qb ? audit_keys(q, qb, qs, qrows).size() : 0;
      check(!qrows.empty() && descriptor_miss(q, qh, engine_rows).empty() && wrong == qrows.size(),
            tag + "control: with the page's rack-key sets dropped, the descriptors still match and every key fails the audit (" + std::to_string(wrong) + ")");
      close_instance(q);
    }
  }

  // (3) A page drag is one host gesture; host automation reaches the page as v.
  {
    const SlotKey* key = nullptr;
    for (const SlotDesc& s : h.slots)
      for (const SlotKey& k : s.keys)
        if (!key && !k.stepped) key = &k;
    if (key) {
      bridge->frame(p.plugin);
      Heard drag;
      post(p.plugin, bridge, seq, "\"type\":\"gesture\",\"key\":\"" + key->key + "\",\"phase\":\"begin\"");
      post(p.plugin, bridge, seq, set_body(key->key, 0.25));
      post(p.plugin, bridge, seq, set_body(key->key, 0.5));
      (void)send_heard(p.plugin, bridge, seq, "\"type\":\"gesture\",\"key\":\"" + key->key + "\",\"phase\":\"end\"", drag);
      const std::vector<std::tuple<char, clap_id, double>> one = {{'b', key->id, 0.0}, {'v', key->id, 0.25}, {'v', key->id, 0.5}, {'e', key->id, 0.0}};
      check(drag.list == one, tag + "a page drag on " + key->key + " reaches the host as one gesture around its values");
      const std::string quiet = bridge->frame(p.plugin);
      set_hosts(p, {{key->id, 0.125}});
      const std::string moved = bridge->frame(p.plugin);
      check(std::isnan(param_in(quiet, key->key.c_str())) && param_in(moved, key->key.c_str()) == 0.125,
            tag + "host automation of " + key->key + " reaches the page's frame as its v (and a frame with nothing changed carries none)");
    }
  }

  // (4) Off is no module: every slot off, every preset (factory and demo), bit for bit the rack with no module at all;
  // and again after every slot has run and been switched off, so nothing of its time on survives.
  if (norack) {
    Loaded ref;
    check(ref.open(norack), tag + "the build with no rack module loads");
    for (int pass = 0; pass < 2 && ref.plugin; ++pass) {
      if (pass == 1) {
        std::vector<int> all;
        for (std::size_t s = 0; s < h.slots.size(); ++s) all.push_back(int(s));
        only_on(p, h, all);
        const int ran_on = find_preset("Smoke lead");
        std::vector<float> ran;
        {
          HotRender hot(p.plugin);   // every slot at once, at whatever the key audit left
          ran = play(p, ran_on, {128});
        }
        const std::vector<float> plain = play(ref, ran_on, {128});
        bool all_on = !h.slots.empty();
        for (const SlotDesc& s : h.slots) {
          double v = 0;
          all_on = all_on && p.params->get_value(p.plugin, s.on.id, &v) && v == 1;
        }
        // Its control (S2 round 3): the slots were on through that chord and heard, so "after each has run" is not a
        // second pass 0.
        check(all_on && peak(ran) > 0 && ran != plain,
              tag + "control: every slot ran on the chord before it was switched off (every switch reads on, and the render is not the build with no rack module's)");
        only_on(p, h, {});
      }
      const auto t0 = std::chrono::steady_clock::now();
      int identical = 0, loud = 0, first_bad = -1;
      std::string by;
      for (int i = 0; i < kBankSize; ++i) {
        const std::vector<float> a = play(p, i, {128}), b = play(ref, i, {128});
        identical += a == b;
        loud += peak(a) > 0;
        if (a != b && first_bad < 0) first_bad = i, by = parted(a, b);
      }
      std::printf("     %s, every slot off%s: %d presets played twice in %.0f s\n", label, pass ? " after each ran" : "", kBankSize,
                  std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
      check(identical == kBankSize, tag + "every slot off" + (pass ? " (after each has run)" : "") + ": every preset (" + std::to_string(kBankSize) +
                                        ") is bit-identical to the build with no rack module" + (first_bad >= 0 ? " (first difference: " + std::string(kBank[first_bad].name) + by + "; " + std::to_string(kBankSize - identical) + " in all)" : ""));
      check(loud >= kLoudPresetsThreshold, tag + "control: most of them make sound, so identical is not the silence of two dead builds (" + std::to_string(loud) + ")");
    }
    // Reported, never gating (ADR-347): what the slots cost here, on this machine under its load now.
    {
      const int preset = find_preset("Smoke lead");
      std::vector<float> heard[2];
      const auto cost = [&](bool on) {
        std::vector<int> which;
        for (std::size_t s = 0; on && s < h.slots.size(); ++s) which.push_back(int(s));
        only_on(p, h, which);
        std::optional<HotRender> hot;
        if (on) hot.emplace(p.plugin);
        const auto t0 = std::chrono::steady_clock::now();
        heard[on] = play(p, preset, {512});
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      };
      const double off = cost(false), on = cost(true);
      only_on(p, h, {});
      // The report's control (S2 round 3): "every slot on" played the slots, so the two figures are not one dry rack.
      check(peak(heard[1]) > 0 && heard[1] != heard[0], tag + "control: the CPU report's every-slot-on render is heard (it differs from its every-slot-off render)");
      std::printf("     %s CPU, the chord and its tail (2 s of audio): every slot off %.3f s, every slot on at its defaults %.3f s (%+.0f %%), reported, never gating\n", label,
                  off, on, 100 * (on / off - 1));
    }
    // (5) The idle cut, per slot: the slot alone on at its defaults, a note, and silence. Its render is an instance's
    // with the cut turned off, bit for bit, up to where the slot's declared tail ends, and exact zero from there (rack.h:
    // a module may declare its tail over at -140 dB, ADR-413, as Weir does, so the cut can drop a residue under it;
    // tools/rack/tests/rack_test.cpp bounds that residue, and this prints it). It rings on the idle path while it has a
    // tail, every block it writes there is guarded and metered (the pre-B714 gap: only one module's ringing used to
    // count), and the build that cuts the idle path reads silence there.
    {
      int quick = -1;
      for (const char* name : {"Smoke pluck", "Smoke crunch", "Smoke lead", "Smoke bass", "Smoke pad"}) {
        const int i = find_preset(name);
        if (i < 0) continue;
        const std::vector<float> a = play_tail(ref, i);
        if (peak(a) > 0 && energy_between(a, kTailFromBoundS, kTailToBoundS) == 0) { quick = i; break; }
      }
      check(quick >= 0, tag + "a smoke preset that falls silent within 1.2 s of its note-off, to hear a tail after");
      std::vector<clap_id> every;
      for (const SlotDesc& s : h.slots) every.push_back(s.on.id);
      int ringing = 0;
      bool cut_given = rack_idle != nullptr;
      for (std::size_t s = 0; quick >= 0 && s < h.slots.size(); ++s) {
        const std::string name = "fx/" + std::to_string(h.slots[s].n) + " " + h.slots[s].module;
        // Each render on an instance of its own, opened for it: every history is the same up to the note.
        Loaded cut, never, planted;
        int unmetered = 0;
        std::vector<float> yc, yn, yp;
        if (cut.open(clap)) yc = play_tail(cut, quick, {h.slots[s].on.id}, every, &unmetered);
        if (never.open(clap) && bridge_of(never)) {
          bridge_of(never)->rack_never_cut(never.plugin, true);
          yn = play_tail(never, quick, {h.slots[s].on.id}, every);
        }
        if (cut_given && planted.open(rack_idle)) yp = play_tail(planted, quick, {h.slots[s].on.id}, every);
        close_instance(cut);
        close_instance(never);
        close_instance(planted);
        const bool rings = energy_between(yn, kTailFromBoundS, kTailToBoundS) > 0;
        ringing += rings;
        std::printf("     %s: %s after the engine falls silent\n", name.c_str(), rings ? "rings" : "is silent");
        std::size_t first = 0;
        while (first < yc.size() && first < yn.size() && yc[first] == yn[first]) ++first;
        bool zero_after = yc.size() == yn.size();
        double residue = 0;
        for (std::size_t i = first; i < yc.size() && zero_after; ++i) zero_after = yc[i] == 0, residue = std::max(residue, std::fabs(double(yn[i])));
        if (first < yc.size())
          std::printf("     %s: the cut render leaves the never-cut one at %.3f s, where that one plays at most %.1f dB\n", name.c_str(), double(first / 2) / 44100,
                      20 * std::log10(residue));
        check(!yc.empty() && zero_after, tag + name + " idle: bit-identical to an instance that never cuts it until its declared tail ends, exact zero after");
        check(!rings || energy_between(yc, kTailFromBoundS, kTailToBoundS) > 0, tag + name + " idle: it rings on the idle path while it has a tail");
        check(unmetered == 0, tag + name + ": every block it writes, on the idle path too, is guarded and metered (" + std::to_string(unmetered) + " blocks not)");
        if (cut_given) check(!yp.empty() && (!rings || energy_between(yp, kTailFromBoundS, kTailToBoundS) == 0), tag + "control: " + name + " in the build whose idle skip cuts the rack is silent there");
      }
      check(ringing > 0, tag + "control: at least one slot rings after the engine falls silent, so the idle checks above heard something");
      if (!cut_given) check(false, tag + "the idle-cut plant was not given, so its control did not run");
    }
    close_instance(ref);
  } else {
    check(false, tag + "the build with no rack module was not given, so off-is-no-module and the idle checks did not run");
  }

  // (6) The state round trip, on a non-default fixture (critic finding 20): every slot on and every key a step from
  // its default, saved, loaded into a new instance, saved again. On fresh instances of their own, so neither holds a
  // tail the chunk rightly does not save. Played with NO preset change after the state is set (B714 S2: a preset
  // change is a patch load, which puts the rack dry): each is re-activated instead, a new engine at clock 0 and every
  // slot cleared, so what the loaded one plays follows from what its state load put in the rack, units included.
  {
    std::vector<std::pair<clap_id, double>> fixture;
    for (std::size_t s = 0; s < h.slots.size(); ++s) {
      fixture.emplace_back(h.slots[s].on.id, 1);
      for (const SlotKey& k : h.slots[s].keys) {
        const double def = host_form(k, k.def);
        const double v = k.stepped ? (def == 1 ? 0 : 1) : (def == 0.375 ? 0.625 : 0.375);
        fixture.emplace_back(k.id, v);
      }
    }
    Loaded src, q, plain;
    const int preset = find_preset("Smoke lead");
    check(src.open(clap), tag + "a fresh instance for the round trip loads");
    if (src.plugin) fresh(src, preset);   // the rack at its defaults, so the chunk is saved on the preset played below
    if (src.plugin) set_hosts(src, fixture);
    std::string chunk;
    bool every_slot = src.plugin && save_to(src, chunk) && chunk.rfind("horde-engine-preview 7", 0) == 0 && has(chunk, "\nfx 1\n");
    for (const SlotDesc& s : h.slots) every_slot = every_slot && has(chunk, "\nfx.slot " + std::to_string(s.n) + " " + s.module + " ");
    check(every_slot, tag + "the saved chunk is version 7 and its fx section holds every slot's record");
    check(q.open(clap) && load_from(q, chunk), tag + "a new instance loads it");
    bool same = src.plugin && q.plugin;
    for (const auto& [id, v] : fixture) {
      double a = NAN, b = NAN;
      same = same && src.params->get_value(src.plugin, id, &a) && q.params->get_value(q.plugin, id, &b) && a == b;
    }
    check(same, tag + "every switch and key loads back exactly");
    std::string again;
    check(q.plugin && save_to(q, again) && again == chunk, tag + "save, load, save is byte-identical");
    std::vector<float> saved_plays, loaded_plays, plain_plays;
    if (src.plugin && q.plugin) {
      reactivate(src);
      reactivate(q);
      saved_plays = play_here(src, {128});   // main's render: 2 s at blocks of 128, released at 1.5 s
      loaded_plays = play_here(q, {128});
    }
    check(src.plugin && q.plugin && saved_plays == loaded_plays, tag + "the loaded instance plays what the saved one plays, bit for bit");
    // Its control: the same preset on an instance whose rack never left its defaults plays otherwise, so the bit-for-bit
    // match above heard the rack the state load set, not two dry renders.
    if (plain.open(clap)) {
      fresh(plain, preset);
      reactivate(plain);
      plain_plays = play_here(plain, {128});
    }
    check(!plain_plays.empty() && peak(saved_plays) > 0 && saved_plays != plain_plays,
          tag + "control: the rack those two play is heard (an instance on the same preset with the rack at its defaults plays otherwise)");
    close_instance(src);
    close_instance(q);
    close_instance(plain);
  }
  close_instance(p);
}

// ---- B438: the device's fixed last stage, as the player hears it (every other check leaves it out: Loaded::master) ------
// Its description, its latency told to the host, a quiet patch passed sample for sample, a loud one held under its
// ceiling, off no louder than the input and still in time, and its settings the device's: a preset change leaves them, a
// project carries them.
double sample_peak(const std::vector<float>& x) {
  double most = 0;
  for (float v : x) most = std::max(most, std::fabs(double(v)));
  return most;
}
void master_checks(const char* clap) {
  Loaded with, without;
  with.master = true;
  if (!open_dry(with, clap) || !open_dry(without, clap)) { check(false, "master stage: two instances open"); return; }
  const preview_bridge_ext* bridge = bridge_of(with);
  long long seq = 0;
  const RackHello h = rack_hello(with, bridge, seq);
  const auto* latency = static_cast<const clap_plugin_latency_t*>(with.plugin->get_extension(with.plugin, CLAP_EXT_LATENCY));
  const std::uint32_t late = latency ? latency->get(with.plugin) : 0;
  check(h.master.size() == 1 && h.master[0].on.def == 1 && late > 0 && late < 44100 / 100,
        "master stage: hello.slots gives one, on by default, and the host is told its latency, under 10 ms (" + std::to_string(late) + " samples at 44100 Hz)");
  if (h.master.size() != 1 || !late) return;
  // How far the stage's output is from its input, `late` samples earlier.
  const auto apart = [&](const std::vector<float>& out, const std::vector<float>& in) {
    double most = 0;
    for (std::size_t i = 2 * std::size_t(late); i < out.size(); ++i) most = std::max(most, std::fabs(double(out[i]) - double(in[i - 2 * late])));
    return most;
  };
  int quiet = 0, moved = 0, loudest = -1;
  double most = 0, worst = 0;
  std::vector<float> loud_in;
  hot_render = true;   // the bank's loudest may be loud: a mute shows as a chord that is cut, below
  const double ceiling = std::pow(10.0, -1.0 / 20);   // the stage's default
  for (int i = 0; i < kBankSize; ++i) {
    if (wet(i)) continue;
    const std::vector<float> in = play(without, i, {128});
    const double peak_in = sample_peak(in);
    if (peak_in > most) most = peak_in, loudest = i, loud_in = in;
    if (peak_in == 0 || peak_in > 0.5 * ceiling) continue;   // well under, so no peak between samples reaches it either
    if (quiet == 12) continue;
    ++quiet;
    const double d = apart(play(with, i, {128}), in);
    moved += d > 0;
    worst = std::max(worst, d);
  }
  check(quiet > 0 && worst <= 1e-7, "master stage: a patch well under the ceiling passes unchanged but for the latency (" + std::to_string(quiet) + " presets, " +
                                        std::to_string(moved) + " differ at all, by at most " + num17(worst) + ")");
  std::printf("     master stage: the bank's loudest chord peaks at %.2f dBFS (%s)\n", 20 * std::log10(most), loudest < 0 ? "none" : kBank[loudest].name);
  const std::vector<float> held = play(with, loudest, {128});
  std::printf("     master stage: that chord leaves it at %.2f dBFS\n", 20 * std::log10(sample_peak(held)));
  check(most > ceiling && sample_peak(held) <= ceiling * 1.0001 && sample_peak(held) > 0.5 * ceiling,
        "master stage: the bank's loudest chord, over the ceiling without it, is held at it");
  set_hosts(with, {{h.master[0].on.id, 0}});
  blocks_of(with.plugin, 4, 512);   // past its fade out
  const std::vector<float> off = play(with, loudest, {128});   // through a preset change, which must leave the switch
  double now = NAN;
  with.params->get_value(with.plugin, h.master[0].on.id, &now);
  check(now == 0 && apart(off, loud_in) <= 1e-7 && latency->get(with.plugin) == late,
        "master stage: switched off, and through a preset change since, the sound is its input again at the same latency (" + num17(apart(off, loud_in)) + ")");
  // Each slot on, its output gain at the top, under the loudest chord: the stage holds it, and the synth isn't muted. The
  // control is the same without the stage, where some of them must mute, or this proves nothing.
  std::string muted_with;
  int muted_without = 0, tried = 0;
  double hottest = 0;
  for (Loaded* p : {&with, &without}) {
    set_hosts(*p, {{h.master[0].on.id, 1}});
    blocks_of(p->plugin, 8, 512);   // past its fade in: until then the level is still the sound's own
    for (const SlotDesc& s : h.slots) {
      const auto k = std::find_if(s.keys.begin(), s.keys.end(), [](const SlotKey& q) { return q.key.ends_with("io.outGain"); });
      if (k == s.keys.end()) continue;
      fresh(*p, loudest);
      set_hosts(*p, {{s.on.id, 1}, {k->id, host_max(*k)}});
      const double most_here = sample_peak(play_here(*p, {128}));
      const bool muted = *bridge_of(*p)->trip(p->plugin);
      if (p == &with) {
        ++tried;
        hottest = std::max(hottest, most_here);
        if (muted) muted_with += " " + s.name;
      } else {
        muted_without += muted;
      }
      if (muted) bridge_of(*p)->trip_clear(p->plugin);
      set_hosts(*p, {{s.on.id, 0}, {k->id, host_form(*k, k->def)}});
    }
  }
  check(tried > 0 && muted_with.empty() && hottest <= ceiling * 1.0001 && muted_without > 0,
        "master stage: an effect's output gain at its top is held at the ceiling, never muted (" + std::to_string(tried) + " slots, " + std::to_string(muted_without) +
            " mute without the stage" + (muted_with.empty() ? "" : "; muted:" + muted_with) + ")");
  hot_render = false;
  // Every key a step from its default, kept by a preset change and carried by a save.
  std::vector<std::pair<clap_id, double>> set;
  for (const SlotKey& k : h.master[0].keys) set.emplace_back(k.id, k.stepped ? (host_form(k, k.def) == 1 ? 0 : 1) : (host_form(k, k.def) == 0.375 ? 0.625 : 0.375));
  set.emplace_back(h.master[0].on.id, 0);
  set_hosts(with, set);
  fresh(with, dry_entry(loudest));
  const int after_preset = values_apart(with, set);
  std::string saved;
  Loaded again;
  const bool carried = save_to(with, saved) && again.open(clap) && values_apart(again, set) > 0 && load_from(again, saved) && values_apart(again, set) == 0;
  check(after_preset == 0 && carried, "master stage: a preset change leaves its settings alone, and a project carries them (it was at its defaults before the load)");
  close_instance(again);
  close_instance(with);
  close_instance(without);
}

// ---- B714 S2: a patch load replaces the FX (RS-6.15; ADR-410 ruling 2; ADR-411's Q18 (a), X115 (a)) -----------------
// Every bank entry carries no FX, so every preset change loads the rack dry: every switch off, every key but the
// Device keys at its module's default, and the Device keys where they ran (RS-4.5, until S4's approval screen). The
// instance under test does not hold its FX (Loaded::hold_fx), so what it reads is the load's own doing. The fixture:
// every slot on and every key a step from its default, Device keys too. `keeps` is the build whose preset change keeps
// the FX (S1's behaviour, preview_plugin.cpp's preset-keeps-fx plant): the checks that see the load must fail on it.
// A corner preset's FX (Q18 (a), its corner half) are stage 5's, which builds per-corner FX (ADR-416, the human's
// ruling of 2026-11-27): the test plug-in's rack holds one value per key until then, so nothing here claims them.
std::vector<std::pair<clap_id, double>> s2_fixture(const RackHello& h) {
  std::vector<std::pair<clap_id, double>> out;
  for (const SlotDesc& s : h.slots) {
    out.emplace_back(s.on.id, 1);
    for (const SlotKey& k : s.keys) {
      const double def = host_form(k, k.def);
      out.emplace_back(k.id, k.stepped ? (def == 1 ? 0 : 1) : (def == 0.375 ? 0.625 : 0.375));
    }
  }
  return out;
}
// A host's state restore while a preset's engine waits for the audio thread (S2 round 2, critic finding): the preset is
// chosen and its engine built on the main thread, then the chunk with FX loads before any block takes that engine.
// The waiting preset's dry FX were staged before the restore, so they must not overwrite it: every switch and key reads
// as saved after the swaps, and a save writes the chunk's fx lines again. 1: they do; 0: the restore's FX were lost;
// -1: it could not run (the instance, its slots, or the waiting engine).
int restore_while_waiting(const char* path, int preset, int other) {
  Loaded a;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  if (!bridge || preset == other) {
    close_instance(a);
    return -1;
  }
  long long seq = 0;
  const RackHello h = rack_hello(a, bridge, seq);
  const std::vector<std::pair<clap_id, double>> fixture = s2_fixture(h);
  fresh(a, preset);
  set_hosts(a, fixture);
  std::string with_fx, again;
  save_to(a, with_fx);
  float l[64], r[64];
  Events choose;
  choose.param(0xB00001, other);
  callback_requested = false;
  process(a.plugin, choose, l, r, 64);
  const bool waiting = callback_requested;   // the main thread is asked to build the preset's engine; no block takes it
  callback_requested = false;
  if (waiting) a.plugin->on_main_thread(a.plugin);
  int result = -1;
  if (!h.slots.empty() && waiting && fx_lines(with_fx).find("fx.on ") != std::string::npos && load_from(a, with_fx)) {
    blocks_of(a.plugin, 4, 256);
    if (callback_requested) { callback_requested = false; a.plugin->on_main_thread(a.plugin); }
    bool same = true;
    for (const auto& [id, v] : fixture) {
      double got = NAN;
      same = same && a.params->get_value(a.plugin, id, &got) && got == v;
    }
    // The whole save (ADR-418 r1, stage A review round 3): the restore is the patch, engine values and morph with the FX.
    result = same && save_to(a, again) && again == with_fx ? 1 : 0;
  }
  close_instance(a);
  return result;
}
// A host's state load alone: no block after it and no main-thread callback, so the engine it asks for is not built yet.
bool state_only(Loaded& p, const std::string& text) {
  struct Buffer { const std::string* text; std::size_t read = 0; } b{&text};
  clap_istream_t is{&b, [](const clap_istream_t* st, void* data, std::uint64_t size) -> std::int64_t {
    auto* buf = static_cast<Buffer*>(st->ctx);
    const std::size_t n = std::min<std::size_t>(size, buf->text->size() - buf->read);
    std::memcpy(data, buf->text->data() + buf->read, n);
    buf->read += n;
    return std::int64_t(n);
  }};
  return p.state->load(p.plugin, &is);
}
// What a patch load left in the rack, against the S2 fixture it replaced: every switch, each key but a Device key at
// its default (all_default), each Device key as the fixture set it (devices), and the save it makes now.
struct RackAfter {
  bool read = false, switches = false, keys_default = false, devices_kept = false, saved_dry = false, saved_devices = false;
};
RackAfter rack_after(Loaded& a, const RackHello& h, const std::vector<std::pair<clap_id, double>>& fixture, const std::string& with_fx,
                     const std::vector<int>& on_slots = {}) {
  RackAfter out;
  out.read = !h.slots.empty();
  out.switches = out.keys_default = out.devices_kept = out.read;
  const auto reads = [&](clap_id id) {
    double v = NAN;
    a.params->get_value(a.plugin, id, &v);
    return v;
  };
  for (std::size_t i = 0; i < h.slots.size(); ++i) {
    const SlotDesc& sd = h.slots[i];
    const bool on = std::find(on_slots.begin(), on_slots.end(), int(i)) != on_slots.end();
    out.switches = out.switches && reads(sd.on.id) == (on ? 1 : 0);
    for (const SlotKey& k : sd.keys) {
      double want = host_form(k, k.def);
      if (k.cls == "device") {
        for (const auto& [id, v] : fixture)
          if (id == k.id) want = v;
        out.devices_kept = out.devices_kept && reads(k.id) == want;
      } else {
        out.keys_default = out.keys_default && reads(k.id) == want;
      }
    }
  }
  std::string after;
  out.saved_dry = save_to(a, after) && !has(after, "\nfx.key ");
  for (std::size_t i = 0; i < h.slots.size(); ++i) {
    const bool on = std::find(on_slots.begin(), on_slots.end(), int(i)) != on_slots.end();
    for (int c = 0; c < 4 && !on; ++c) out.saved_dry = out.saved_dry && !has(after, "\nfx.on " + std::to_string(h.slots[i].n) + " " + std::to_string(c) + " 1\n");
  }
  out.saved_devices = !lines_of(with_fx, "fx.device ").empty() && lines_of(after, "fx.device ") == lines_of(with_fx, "fx.device ");
  return out;
}
// Every engine row of `a` reads what `ref` reads (NaN alike): the engine plays that preset's own values.
bool same_engine(Loaded& a, Loaded& ref) {
  const preview_bridge_ext* ba = bridge_of(a);
  const preview_bridge_ext* br = bridge_of(ref);
  if (!ba || !br) return false;
  bool same = horde::manifest_size() > 0;
  for (std::size_t i = 0; i < horde::manifest_size(); ++i) {
    const clap_id id = horde::manifest_param(i).id;
    const double x = ba->engine_v(a.plugin, id), y = br->engine_v(ref.plugin, id);
    same = same && ((std::isnan(x) && std::isnan(y)) || x == y);
  }
  return same;
}
// A host's state restore, then a preset change before the restored engine is built (S2 round 3, critic finding): the
// later event wins, so `other` loads as a patch, its dry FX (the chunk's Device keys kept) and its own engine values,
// not the restore's. 1: so; 0: not; -1: it could not run.
int restore_then_preset(const char* path, int preset, int other) {
  Loaded a, ref;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  if (!bridge || preset == other || !ref.open(path)) {
    close_instance(a);
    close_instance(ref);
    return -1;
  }
  long long seq = 0;
  const RackHello h = rack_hello(a, bridge, seq);
  const std::vector<std::pair<clap_id, double>> fixture = s2_fixture(h);
  fresh(a, preset);
  set_hosts(a, fixture);
  std::string with_fx;
  save_to(a, with_fx);
  int result = -1;
  if (!h.slots.empty() && has(with_fx, "\nfx.on ") && state_only(a, with_fx)) {
    float l[64], r[64];
    Events choose;
    choose.param(0xB00001, other);
    callback_requested = false;
    process(a.plugin, choose, l, r, 64);   // the change, in the first block after the restore: nothing built yet
    if (callback_requested) { callback_requested = false; a.plugin->on_main_thread(a.plugin); }
    blocks_of(a.plugin, 2, 256);           // takes the engine built for `other`
    if (callback_requested) { callback_requested = false; a.plugin->on_main_thread(a.plugin); }
    fresh(ref, other);
    blocks_of(ref.plugin, 1, 64);
    const RackAfter x = rack_after(a, h, fixture, with_fx);
    double now = -1;
    a.params->get_value(a.plugin, 0xB00001, &now);
    result = int(now) == other && x.switches && x.keys_default && x.devices_kept && x.saved_dry && x.saved_devices && same_engine(a, ref) ? 1 : 0;
  }
  close_instance(a);
  close_instance(ref);
  return result;
}
// The loads made while the plug-in is not active (S2 round 3: the call sites the first review found untested), each on
// an instance of its own over the S2 fixture, the host offering its params extension so its rescans are counted.
// `via`: Page, the page's preset load, completed by the next frame (load_completes); Host, the host's Preset change in
// a flush, followed in the same flush by the first slot's switch on, which must land on the new patch; Window (S2 round
// 6, critic finding), the AppKit window's own call (preview::edit, as its menu, Prev and Next make it), then the first
// slot's switch on through the same edit queue, which the host's flush drains. Then the plug-in is activated again:
// the activation loads nothing over it, and the engine plays `other`'s own values. S2 round 8 (reviewer findings: the
// frame loaded the page's load a second time): PageThenHost, the page's load, then the host's switch of the first slot
// on in the same flush, after the drain, which must survive the frame; PageReload, the same with the page's load of
// `preset` itself, the preset playing (a reload is a load: bridge_receive), its engine then `preset`'s own values.
enum class Via { Page, Host, Window, PageThenHost, PageReload };
struct InactiveRun { bool ran = false, rescanned = false, dry = false, devices = false, saved = false, after_activation = false, engine = false; };
InactiveRun inactive_load_run(const char* path, int preset, int other, Via via) {
  const bool page = via == Via::Page || via == Via::PageThenHost || via == Via::PageReload;
  const int target = via == Via::PageReload ? preset : other;   // the preset loaded
  InactiveRun out;
  Loaded a, ref;
  offer_host_params = true;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  offer_host_params = false;
  if (!bridge || preset == other || !ref.open(path)) {
    close_instance(a);
    close_instance(ref);
    return out;
  }
  long long seq = 0;
  const RackHello h = rack_hello(a, bridge, seq);
  const std::vector<std::pair<clap_id, double>> fixture = s2_fixture(h);
  fresh(a, preset);
  set_hosts(a, fixture);
  std::string with_fx;
  save_to(a, with_fx);
  a.plugin->stop_processing(a.plugin);
  a.plugin->deactivate(a.plugin);
  // A rescan the instance still had pending from before (its last swap asked for one) is taken now, so the count below
  // is the load's alone.
  a.plugin->on_main_thread(a.plugin);
  callback_requested = false;
  value_rescans = 0;
  const std::vector<int> on_after = via == Via::Page ? std::vector<int>{} : std::vector<int>{0};
  Events e;
  if (page) bridge->receive(a.plugin, ("{\"type\":\"preset\",\"seq\":" + std::to_string(++seq) + ",\"index\":" + std::to_string(target) + "}").c_str());
  if (via == Via::Page || h.slots.empty()) {
  } else if (via == Via::Window) {
    bridge->edit(a.plugin, 0xB00001, other);
    bridge->edit(a.plugin, h.slots[0].on.id, 1);
  } else if (via == Via::Host) {
    e.param(0xB00001, other), e.param(h.slots[0].on.id, 1);
  } else {
    e.param(h.slots[0].on.id, 1);   // the host's, in the flush that drains the page's load: after it
  }
  e.seal();
  clap_input_events_t in{&e, events_size, events_get};
  clap_output_events_t sink{nullptr, out_push};
  a.params->flush(a.plugin, &in, &sink);   // inactive: the main thread drains the page's or the window's edits, or takes the host's events
  if (page) (void)bridge->frame(a.plugin);   // the frame completes the page's load
  if (callback_requested) { callback_requested = false; a.plugin->on_main_thread(a.plugin); }
  out.ran = !h.slots.empty() && has(with_fx, "\nfx.on ");
  out.rescanned = value_rescans > 0;
  const RackAfter x = rack_after(a, h, fixture, with_fx, on_after);
  out.dry = x.switches && x.keys_default;
  out.devices = x.devices_kept && x.saved_devices;
  out.saved = x.saved_dry;
  const bool live = a.plugin->activate(a.plugin, 44100, 1, 512) && a.plugin->start_processing(a.plugin);
  blocks_of(a.plugin, 2, 256);
  if (callback_requested) { callback_requested = false; a.plugin->on_main_thread(a.plugin); }
  const RackAfter y = rack_after(a, h, fixture, with_fx, on_after);
  out.after_activation = live && y.switches && y.keys_default && y.devices_kept;
  fresh(ref, target);
  blocks_of(ref.plugin, 1, 64);
  double now = -1;
  a.params->get_value(a.plugin, 0xB00001, &now);
  out.engine = int(now) == target && same_engine(a, ref);
  close_instance(a);
  close_instance(ref);
  return out;
}
// Re-activating on the preset already built is no load: the FX stay as they were (README). 1: so; 0: not; -1: no run.
int reactivation_keeps(const char* path, int preset) {
  Loaded a;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  if (!bridge) return -1;
  long long seq = 0;
  const RackHello h = rack_hello(a, bridge, seq);
  const std::vector<std::pair<clap_id, double>> fixture = s2_fixture(h);
  fresh(a, preset);
  set_hosts(a, fixture);
  bool landed = !h.slots.empty(), kept = true;
  for (const auto& [id, v] : fixture) {
    double got = NAN;
    landed = landed && a.params->get_value(a.plugin, id, &got) && got == v;
  }
  reactivate(a);
  blocks_of(a.plugin, 2, 256);
  if (callback_requested) { callback_requested = false; a.plugin->on_main_thread(a.plugin); }
  for (const auto& [id, v] : fixture) {
    double got = NAN;
    kept = kept && a.params->get_value(a.plugin, id, &got) && got == v;
  }
  close_instance(a);
  return landed ? (kept ? 1 : 0) : -1;
}
// A deactivation while a preset's engine waits for the audio thread (S2 round 4): the preset is changed, the main
// thread builds it (so the plug-in counts it built), and the host deactivates before any block takes it, as a track
// disable or a rate change can. The activation after it sees no change, so the waiting slot's FX are its only load: they
// must land, every slot off, every key at its default but the Device keys, and a save carries them dry. 1: so; 0: the
// old patch's FX remain; -1: no run (nothing waited, or the fixture never landed).
int deactivate_while_waiting(const char* path, int preset, int other) {
  Loaded a;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  if (!bridge || preset == other) {
    close_instance(a);
    return -1;
  }
  long long seq = 0;
  const RackHello h = rack_hello(a, bridge, seq);
  const std::vector<std::pair<clap_id, double>> fixture = s2_fixture(h);
  fresh(a, preset);
  set_hosts(a, fixture);
  std::string with_fx;
  save_to(a, with_fx);
  bool landed = !h.slots.empty() && has(with_fx, "\nfx.on ");
  for (const auto& [id, v] : fixture) {
    double got = NAN;
    landed = landed && a.params->get_value(a.plugin, id, &got) && got == v;
  }
  float l[64], r[64];
  Events choose;
  choose.param(0xB00001, other);
  callback_requested = false;
  process(a.plugin, choose, l, r, 64);
  const bool waiting = callback_requested;   // the main thread is asked to build the preset's engine
  callback_requested = false;
  if (waiting) a.plugin->on_main_thread(a.plugin);   // the build: its slot waits in `incoming`, and no block takes it
  reactivate(a);   // no process call between the build and the deactivation
  blocks_of(a.plugin, 2, 256);
  if (callback_requested) { callback_requested = false; a.plugin->on_main_thread(a.plugin); }
  const RackAfter x = rack_after(a, h, fixture, with_fx);
  close_instance(a);
  if (!landed || !waiting || !x.read) return -1;
  return x.switches && x.keys_default && x.devices_kept && x.saved_dry && x.saved_devices ? 1 : 0;
}
// A save made after a preset's engine is built and before the audio thread swaps it in (S2 round 6, critic finding).
// The later event wins: the preset change is later than the FX the rack still plays, so the save writes the patch the
// swap will make (the new preset's index with its dry FX, the Device keys as they run), the same fx lines a save after
// the swap writes. `stopped`: the host keeps the plug-in active but stops calling process (CLAP stop_processing) and
// changes the preset in a flush, so the waiting slot waits for as long as the host likes; it then starts again and the
// swap lands. 1: so; 0: not; -1: no run (nothing waited, or the fixture never landed).
int save_while_waiting(const char* path, int preset, int other, bool stopped) {
  Loaded a;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  if (!bridge || preset == other) {
    close_instance(a);
    return -1;
  }
  long long seq = 0;
  const RackHello h = rack_hello(a, bridge, seq);
  const std::vector<std::pair<clap_id, double>> fixture = s2_fixture(h);
  fresh(a, preset);
  set_hosts(a, fixture);
  std::string with_fx;
  save_to(a, with_fx);
  const bool landed = !h.slots.empty() && has(with_fx, "\nfx.on ") && !lines_of(with_fx, "fx.device ").empty();
  Events choose;
  choose.param(0xB00001, other);
  callback_requested = false;
  if (stopped) {
    a.plugin->stop_processing(a.plugin);
    choose.seal();
    clap_input_events_t in{&choose, events_size, events_get};
    clap_output_events_t sink{nullptr, out_push};
    a.params->flush(a.plugin, &in, &sink);   // active, not processing: CLAP's flush, on the audio thread
  } else {
    float l[64], r[64];
    process(a.plugin, choose, l, r, 64);
  }
  const bool waiting = callback_requested;
  callback_requested = false;
  if (waiting) a.plugin->on_main_thread(a.plugin);   // the build: its slot waits for a block to take it
  std::string during, after;
  const bool saved = save_to(a, during);
  if (stopped) a.plugin->start_processing(a.plugin);
  blocks_of(a.plugin, 2, 256);   // the swap lands
  if (callback_requested) { callback_requested = false; a.plugin->on_main_thread(a.plugin); }
  const bool saved_after = save_to(a, after);
  close_instance(a);
  if (!landed || !waiting || !saved || !saved_after) return -1;
  bool dry = !has(during, "\nfx.key ") && lines_of(during, "fx.device ") == lines_of(with_fx, "fx.device ");
  for (const SlotDesc& sd : h.slots)
    for (int c = 0; c < 4; ++c) dry = dry && !has(during, "\nfx.on " + std::to_string(sd.n) + " " + std::to_string(c) + " 1\n");
  // The fx lines alone, not the whole save: `during` is made while a preset change is due and not yet built, whose
  // engine values a save writes from the shadow, the old preset's under the new index (ADR-418 H4). The stage that fixes
  // H4 (a save writes what the plug-in has been sent, r2) makes this comparison whole.
  const bool same = lines_of(during, "preset ") == "preset " + std::to_string(chunk_of_preset(other)) + "\n" && fx_lines(during) == fx_lines(after) &&
                    lines_of(after, "preset ") == lines_of(during, "preset ");
  return dry && same ? 1 : 0;
}
// THE LATER EVENT WINS while active (S2 round 6; the human, 2026-11-27): a rack value the host sets after a Preset change
// and before that preset's swap survives the load. `order`: After, later in the same process block as the change (at
// sample 32 of 64); Flush, in a flush the host makes while not processing, after a block that carried the change;
// Before, earlier in the same block than the change, which the patch must replace. The value: the first slot's switch
// on and its first non-Device continuous key at 0.8125 (off its default and off the fixture's). After the swap, and in a
// save made between the build and the swap, the value reads as the order says, every other slot as the dry patch left
// it. 1: so; 0: not; -1: no run. Resend (S2 round 7, reviewer finding): After, and then the host sends the same Preset
// value again later in the block (an automation point, a transport restart): a re-send is no change, so the value set
// after the change still survives, as it does while inactive.
// `lost`, `none` (S2 round 9): the run's late_lost count and none_lost's verdict on it, for the overflow count's control.
enum class Order { After, Flush, Before, Resend };
// The late-set record's overflow count reads zero: a rack set it had no entry for is counted in late_lost (latched,
// never dropped silently). Every "none lost" clause reads it through this one predicate, so the control that makes a
// set unindexed (preview-plant-late-unindexed) shows that the very clause the runs use reads red when one is lost.
bool none_lost(const preview_bridge_ext* bridge, const clap_plugin_t* plugin) { return bridge->late_lost(plugin) == 0; }
int late_set_run(const char* path, int preset, int other, Order order, std::uint64_t* lost = nullptr, bool* none = nullptr) {
  Loaded a;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  if (!bridge || preset == other) {
    close_instance(a);
    return -1;
  }
  long long seq = 0;
  const RackHello h = rack_hello(a, bridge, seq);
  const SlotKey* key = nullptr;
  if (!h.slots.empty())
    for (const SlotKey& k : h.slots[0].keys)
      if (!key && k.cls != "device" && !k.stepped) key = &k;
  if (!key || h.slots.size() < 2) {
    close_instance(a);
    return -1;
  }
  const std::vector<std::pair<clap_id, double>> fixture = s2_fixture(h);
  fresh(a, preset);
  set_hosts(a, fixture);
  constexpr double kLate = 0.8125;
  float l[64], r[64];
  Events block;
  const auto late = [&](Events& e, std::uint32_t at) {
    e.param(h.slots[0].on.id, 1);
    e.param(key->id, kLate);
    for (std::size_t i = e.params.size() - 2; i < e.params.size(); ++i) e.params[i].header.time = at;
  };
  if (order == Order::Before) late(block, 0);
  block.param(0xB00001, other);
  if (order == Order::After || order == Order::Resend) late(block, 32);
  if (order == Order::Resend) {
    block.param(0xB00001, other);
    block.params.back().header.time = 48;
  }
  callback_requested = false;
  process(a.plugin, block, l, r, 64);
  const bool waiting = callback_requested;
  callback_requested = false;
  if (waiting) a.plugin->on_main_thread(a.plugin);   // the build: the patch's FX are staged and wait for the swap
  if (order == Order::Flush) {   // the host stops processing; its flush (CLAP: the audio thread) carries the values
    a.plugin->stop_processing(a.plugin);
    Events e;
    late(e, 0);
    e.seal();
    clap_input_events_t in{&e, events_size, events_get};
    clap_output_events_t sink{nullptr, out_push};
    a.params->flush(a.plugin, &in, &sink);
  }
  std::string during;
  save_to(a, during);
  if (order == Order::Flush) a.plugin->start_processing(a.plugin);
  blocks_of(a.plugin, 2, 256);
  if (callback_requested) { callback_requested = false; a.plugin->on_main_thread(a.plugin); }
  const auto reads = [&](clap_id id) {
    double v = NAN;
    a.params->get_value(a.plugin, id, &v);
    return v;
  };
  const bool kept = order != Order::Before;
  bool ok = waiting && reads(h.slots[0].on.id) == (kept ? 1 : 0) && reads(key->id) == (kept ? kLate : host_form(*key, key->def));
  for (std::size_t i = 1; i < h.slots.size(); ++i) ok = ok && reads(h.slots[i].on.id) == 0;
  std::string after;
  // The fx lines alone, not the whole save: `during` is made while a preset change is due and not yet built, whose
  // engine values a save writes from the shadow, the old preset's under the new index (ADR-418 H4). The stage that fixes
  // H4 (a save writes what the plug-in has been sent, r2) makes this comparison whole.
  ok = ok && save_to(a, after) && fx_lines(during) == fx_lines(after) && has(after, "\nfx.on " + std::to_string(h.slots[0].n) + " 0 1\n") == kept;
  ok = ok && none_lost(bridge, a.plugin);
  if (lost) *lost = bridge->late_lost(a.plugin);
  if (none) *none = none_lost(bridge, a.plugin);
  close_instance(a);
  return ok ? 1 : 0;
}
// The first slot's first non-Device continuous key, and the second slot's: the late sets' values (late_set_run's choice).
const SlotKey* late_key(const RackHello& h, std::size_t slot) {
  if (h.slots.size() <= slot) return nullptr;
  for (const SlotKey& k : h.slots[slot].keys)
    if (k.cls != "device" && !k.stepped) return &k;
  return nullptr;
}
// A page reload of the preset already playing (S2 round 7, reviewer finding): an explicit load, so it counts as a change
// of its own (Plugin::preset_sets). `after`: the rack value is set after the reload, and survives its load; otherwise it
// is set before it, and the patch replaces it. The value as late_set_run's: the first slot on, its key at 0.8125.
// 1: so; 0: not; -1: no run.
int reload_run(const char* path, int preset, bool after) {
  Loaded a;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  if (!bridge) {
    close_instance(a);
    return -1;
  }
  long long seq = 0;
  const RackHello h = rack_hello(a, bridge, seq);
  const SlotKey* key = late_key(h, 0);
  if (!key || h.slots.size() < 2) {
    close_instance(a);
    return -1;
  }
  fresh(a, preset);
  set_hosts(a, s2_fixture(h));
  constexpr double kLate = 0.8125;
  const auto late = [&] { set_hosts(a, {{h.slots[0].on.id, 1}, {key->id, kLate}}); };
  if (!after) late();
  callback_requested = false;
  bridge->receive(a.plugin, ("{\"type\":\"preset\",\"seq\":" + std::to_string(++seq) + ",\"index\":" + std::to_string(preset) + "}").c_str());
  if (after) late();   // the block also drains the page's edit of Preset, the same value: no change of its own
  else blocks_of(a.plugin, 1, 64);
  a.plugin->on_main_thread(a.plugin);   // the reload's build (force_build): its FX wait for the swap
  blocks_of(a.plugin, 2, 256);
  if (callback_requested) { callback_requested = false; a.plugin->on_main_thread(a.plugin); }
  const auto reads = [&](clap_id id) {
    double v = NAN;
    a.params->get_value(a.plugin, id, &v);
    return v;
  };
  bool ok = reads(h.slots[0].on.id) == (after ? 1 : 0) && reads(key->id) == (after ? kLate : host_form(*key, key->def));
  for (std::size_t i = 1; i < h.slots.size(); ++i) ok = ok && reads(h.slots[i].on.id) == 0;   // the reload did load (dry)
  close_instance(a);
  return ok ? 1 : 0;
}
// A SECOND preset change while the first one's built slot waits for its swap (S2 round 7, reviewer finding). A block
// changes Preset to `other` and sets Y (the first slot on, its key at 0.8125) after it; the main thread builds `other`;
// the host stops processing, and a flush changes Preset to `third` and sets X (the second slot on, its key at 0.6875).
// build_wanted refuses `third` while `other` waits. The later event wins: X is after the latest change and survives
// its load, Y is before it and `third`'s (dry) patch replaces it. Save: a save in that window writes `third` with that
// patch, the fx lines a save writes once both swaps have landed. Deactivate: the host deactivates there and activates
// again, and the activation's rack holds that patch. 1: so; 0: not; -1: no run.
enum class Second { Save, Deactivate };
int second_change_run(const char* path, int preset, int other, int third, Second mode) {
  Loaded a;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  if (!bridge || preset == other || third == other || third == preset) {
    close_instance(a);
    return -1;
  }
  long long seq = 0;
  const RackHello h = rack_hello(a, bridge, seq);
  const SlotKey* key0 = late_key(h, 0);
  const SlotKey* key1 = late_key(h, 1);
  if (!key0 || !key1) {
    close_instance(a);
    return -1;
  }
  fresh(a, preset);
  set_hosts(a, s2_fixture(h));
  constexpr double kY = 0.8125, kX = 0.6875;
  float l[64], r[64];
  Events block;
  block.param(0xB00001, other);
  block.param(h.slots[0].on.id, 1);
  block.param(key0->id, kY);
  for (std::size_t i = 1; i < block.params.size(); ++i) block.params[i].header.time = 32;
  callback_requested = false;
  process(a.plugin, block, l, r, 64);
  const bool waiting = callback_requested;
  callback_requested = false;
  if (waiting) a.plugin->on_main_thread(a.plugin);   // `other` built: its slot waits for a block to take it
  a.plugin->stop_processing(a.plugin);
  Events e;
  e.param(0xB00001, third);
  e.param(h.slots[1].on.id, 1);
  e.param(key1->id, kX);
  e.seal();
  clap_input_events_t in{&e, events_size, events_get};
  clap_output_events_t sink{nullptr, out_push};
  a.params->flush(a.plugin, &in, &sink);   // active, not processing: CLAP's flush, on the audio thread
  if (callback_requested) { callback_requested = false; a.plugin->on_main_thread(a.plugin); }   // builds nothing: `other` waits
  std::string during;
  const bool saved = mode == Second::Save && save_to(a, during);
  if (mode == Second::Deactivate) {
    a.plugin->deactivate(a.plugin);
    a.plugin->activate(a.plugin, 44100, 1, 512);
  }
  a.plugin->start_processing(a.plugin);
  for (int i = 0; i < 3; ++i) {   // each swap, and the build after it
    blocks_of(a.plugin, 2, 256);
    if (callback_requested) { callback_requested = false; a.plugin->on_main_thread(a.plugin); }
  }
  const auto reads = [&](clap_id id) {
    double v = NAN;
    a.params->get_value(a.plugin, id, &v);
    return v;
  };
  double now_preset = -1;
  a.params->get_value(a.plugin, 0xB00001, &now_preset);
  bool ok = waiting && now_preset == third && reads(h.slots[0].on.id) == 0 && reads(key0->id) == host_form(*key0, key0->def) && reads(h.slots[1].on.id) == 1 &&
            reads(key1->id) == kX;
  for (std::size_t i = 2; i < h.slots.size(); ++i) ok = ok && reads(h.slots[i].on.id) == 0;
  std::string after;
  ok = ok && save_to(a, after) && none_lost(bridge, a.plugin);
  // The fx lines alone, not the whole save: `during` is made while a preset change is due and not yet built, whose
  // engine values a save writes from the shadow, the old preset's under the new index (ADR-418 H4). The stage that fixes
  // H4 (a save writes what the plug-in has been sent, r2) makes this comparison whole.
  if (mode == Second::Save)
    ok = ok && saved && lines_of(during, "preset ") == "preset " + std::to_string(chunk_of_preset(third)) + "\n" && fx_lines(during) == fx_lines(after);
  close_instance(a);
  return ok ? 1 : 0;
}
// A state restore that begins INSIDE the late sets' replay at a swap (S2 round 7, reviewer finding: the replay ran after
// the adoption returned, so a restore could write while it went on). A block changes Preset and sets a late value
// after it (late_set_run's); the main thread builds the preset; at the swap, the replay's seam (preview_bridge_ext::
// replay_seam, on the audio thread) starts the host's state restore of a chunk saved before the change on a second
// thread and holds until that restore returns (the fault: it wrote while the replay was under way) or the rack says it
// waits for the adoption (the rule), events not deadlines. The restore must win whole: every value the chunk holds,
// the late value not over it, and a save writes the chunk's fx lines. 1: so; 0: not; -1: no run (no race happened);
// -2: stuck (race_wait's bound tripped: red for the clean build and for its plant alike, never read as a plant firing).
// RACE SEAMS' WAITS (S2 round 12, reviewer finding: the seams spun with no bound, so a deadlock between the drain or the
// replay and the restore hung the smoke, and ./verify with it, instead of reading red). Passing stays event-driven:
// `done` is the event the seam waits for, and it returns the moment it holds. The bound is a fallback only, generous
// (10 s against a race that resolves in microseconds), in this test's code alone: the plug-in never waits on a clock.
// False when it tripped; the caller then records the run stuck and releases its seam, so the drain or replay goes on.
template <class Done>
bool race_wait(Done done, double seconds = 10) {
  const auto until = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
  while (!done()) {
    if (std::chrono::steady_clock::now() > until) return false;
    std::this_thread::yield();
  }
  return true;
}
// A restore thread that is still running after its seam was released (race_wait tripped twice) holds the instance this
// run would close: it can be neither joined nor destroyed under it, so the smoke stops here, red, saying so.
void race_stuck_exit(const char* what) {
  std::printf("FAIL %s: the state restore thread is still running 10 s after its seam was released (a deadlock); the smoke stops here\n", what);
  std::printf("engine-preview smoke: RED (stuck in %s)\n", what);
  std::fflush(stdout);
  std::_Exit(1);
}
int replay_race_run(const char* path, int preset, int other) {
  Loaded a;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  if (!bridge || preset == other) {
    close_instance(a);
    return -1;
  }
  long long seq = 0;
  const RackHello h = rack_hello(a, bridge, seq);
  const SlotKey* key = late_key(h, 0);
  if (!key) {
    close_instance(a);
    return -1;
  }
  const std::vector<std::pair<clap_id, double>> fixture = s2_fixture(h);
  fresh(a, preset);
  set_hosts(a, fixture);
  std::string chunk;
  if (!save_to(a, chunk) || !has(chunk, "\nfx.on ")) {
    close_instance(a);
    return -1;
  }
  float l[64], r[64];
  Events block;
  block.param(0xB00001, other);
  block.param(h.slots[0].on.id, 1);
  block.param(key->id, 0.8125);
  for (std::size_t i = 1; i < block.params.size(); ++i) block.params[i].header.time = 32;
  callback_requested = false;
  process(a.plugin, block, l, r, 64);
  const bool waiting = callback_requested;
  callback_requested = false;
  if (waiting) a.plugin->on_main_thread(a.plugin);   // the build: its FX wait for the swap
  struct Race {
    Loaded* a;
    const preview_bridge_ext* bridge;
    const std::string* chunk;
    int calls = 0;
    std::atomic<bool> restored{false};
    bool loaded = false, returned_inside = false, stuck = false;
    std::thread main;
  } race{&a, bridge, &chunk};
  bridge->replay_seam(a.plugin, [](void* ctx) {
    auto* x = static_cast<Race*>(ctx);
    if (x->calls++) return;
    x->main = std::thread([x] {
      x->loaded = state_only(*x->a, *x->chunk);
      x->restored.store(true);
    });
    x->stuck = !race_wait([x] { return x->restored.load() || x->bridge->restores_waiting(x->a->plugin) != 0; });
    x->returned_inside = x->restored.load();
  }, &race);
  blocks_of(a.plugin, 1, 64);   // the swap: the adoption, the replay inside it, and the restore that races it
  bridge->replay_seam(a.plugin, nullptr, nullptr);
  if (race.main.joinable() && !race_wait([&] { return race.restored.load(); })) race_stuck_exit("the replay race");
  if (race.main.joinable()) race.main.join();
  if (race.stuck) {
    std::printf("     replay race on %s: STUCK, the restore neither returned nor waited within 10 s\n", path);
    close_instance(a);
    return -2;
  }
  blocks_of(a.plugin, 2, 256);
  if (callback_requested) { callback_requested = false; a.plugin->on_main_thread(a.plugin); }
  blocks_of(a.plugin, 2, 256);
  int result = -1;
  if (waiting && race.calls > 0 && race.loaded) {
    bool same = true;
    for (const auto& [id, v] : fixture) {
      double got = NAN;
      same = same && a.params->get_value(a.plugin, id, &got) && got == v;
    }
    std::string again;
    // The whole save (ADR-418 r1, stage A review round 3): the restore is the patch, engine values and morph with the FX.
    result = !race.returned_inside && same && save_to(a, again) && again == chunk ? 1 : 0;
  }
  close_instance(a);
  return result;
}
// S2 round 8 (reviewer finding: the frame loaded the page's load a second time). The page's preset load, drained by an
// ACTIVE block (the change, its build not yet made), then the host deactivates, which loads the change still due; the
// host then switches the first slot on in an inactive flush, and only after that does the page's frame complete the
// load. The set is the later event: it survives the frame, every other slot as the dry patch left it, and the plug-in
// names `other`. 1: so; 0: not; -1: no run.
int page_load_deactivate_run(const char* path, int preset, int other) {
  Loaded a;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  if (!bridge || preset == other) {
    close_instance(a);
    return -1;
  }
  long long seq = 0;
  const RackHello h = rack_hello(a, bridge, seq);
  if (h.slots.empty()) {
    close_instance(a);
    return -1;
  }
  const std::vector<std::pair<clap_id, double>> fixture = s2_fixture(h);
  fresh(a, preset);
  set_hosts(a, fixture);
  std::string with_fx;
  save_to(a, with_fx);
  bridge->receive(a.plugin, ("{\"type\":\"preset\",\"seq\":" + std::to_string(++seq) + ",\"index\":" + std::to_string(other) + "}").c_str());
  callback_requested = false;
  blocks_of(a.plugin, 1, 64);   // the block drains the page's edit (and its ack): the change, its build left waiting
  callback_requested = false;
  a.plugin->stop_processing(a.plugin);
  a.plugin->deactivate(a.plugin);   // the change still due: loaded here
  Events e;
  e.param(h.slots[0].on.id, 1);
  e.seal();
  clap_input_events_t in{&e, events_size, events_get};
  clap_output_events_t sink{nullptr, out_push};
  a.params->flush(a.plugin, &in, &sink);   // inactive: the host's set, after the deactivation's load
  (void)bridge->frame(a.plugin);           // the frame completes the page's load
  if (callback_requested) { callback_requested = false; a.plugin->on_main_thread(a.plugin); }
  const RackAfter x = rack_after(a, h, fixture, with_fx, {0});
  double now = -1;
  a.params->get_value(a.plugin, 0xB00001, &now);
  const bool ok = x.read && x.switches && x.keys_default && x.devices_kept && int(now) == other;
  a.plugin->activate(a.plugin, 44100, 1, 512);
  a.plugin->start_processing(a.plugin);
  close_instance(a);
  return ok ? 1 : 0;
}
// S2 round 8 (a reviewer's hypothesis: "the first activation adopts the default preset's dry patch over a rack value
// an inactive flush set before it"). An instance only initialised; an inactive flush switches the first slot on and
// sets its first non-Device continuous key at 0.8125 (late_key); then its FIRST activation, and blocks. The values the
// flush set are the later event: they survive the activation, every other slot as the opening preset has it, and a save
// carries them. The rack's
// ids come from a second instance's hello (an instance never active has had no block to drain the page's hello).
// 1: so; 0: not; -1: no run.
int first_activation_run(const char* path) {
  Loaded ref, a;
  const preview_bridge_ext* bridge = ref.open(path) ? bridge_of(ref) : nullptr;
  if (!bridge || !a.open(path, false)) {
    close_instance(ref);
    if (a.plugin) a.plugin->destroy(a.plugin);
    return -1;
  }
  long long seq = 0;
  const RackHello h = rack_hello(ref, bridge, seq);
  std::vector<double> opening(h.slots.size());   // each switch as the opening preset has it: a test patch opens on a reverb
  for (std::size_t i = 0; i < h.slots.size(); ++i) ref.params->get_value(ref.plugin, h.slots[i].on.id, &opening[i]);
  close_instance(ref);
  const SlotKey* key = late_key(h, 0);
  if (!key || h.slots.size() < 2) {
    a.plugin->destroy(a.plugin);
    return -1;
  }
  constexpr double kLate = 0.8125;
  Events e;
  e.param(h.slots[0].on.id, 1);
  e.param(key->id, kLate);
  e.seal();
  clap_input_events_t in{&e, events_size, events_get};
  clap_output_events_t sink{nullptr, out_push};
  a.params->flush(a.plugin, &in, &sink);   // before any activation: the main thread
  callback_requested = false;
  const bool live = a.plugin->activate(a.plugin, 44100, 1, 512) && a.plugin->start_processing(a.plugin);
  blocks_of(a.plugin, 2, 256);
  if (callback_requested) { callback_requested = false; a.plugin->on_main_thread(a.plugin); }
  blocks_of(a.plugin, 2, 256);
  const auto reads = [&](clap_id id) {
    double v = NAN;
    a.params->get_value(a.plugin, id, &v);
    return v;
  };
  bool ok = live && reads(h.slots[0].on.id) == 1 && reads(key->id) == kLate;
  for (std::size_t i = 1; i < h.slots.size(); ++i) ok = ok && reads(h.slots[i].on.id) == opening[i];
  std::string saved;
  ok = ok && save_to(a, saved) && has(saved, "\nfx.on " + std::to_string(h.slots[0].n) + " 0 1\n");
  close_instance(a);
  return ok ? 1 : 0;
}
// S2 round 8 (reviewer finding: build_wanted reads the wanted preset, then the count of changes, as two loads). A block
// changes Preset to `other`; the main thread's build of it is entered, and between its two reads (build_seam, once) a
// block changes Preset to `third` and sets X after it (the first slot on, its key at 0.8125), as an audio block that
// preempts the main thread would. So `other`'s slot carries `third`'s count. The later event wins: X is later than
// both changes and must survive both swaps (`third` is the patch at the end, its dry FX but X): that survival is the
// evidence on this fault. The run also reads late_lost as 0, but that count cannot see this fault (an entry forgotten
// too early is not counted lost: S2 round 9, reviewer finding), so it is a clause of its own, not this one's evidence.
// 1: so; 0: not; -1: no run (the seam never ran).
int build_race_run(const char* path, int preset, int other, int third) {
  Loaded a;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  if (!bridge || preset == other || third == other || third == preset) {
    close_instance(a);
    return -1;
  }
  long long seq = 0;
  const RackHello h = rack_hello(a, bridge, seq);
  const SlotKey* key = late_key(h, 0);
  if (!key || h.slots.size() < 2) {
    close_instance(a);
    return -1;
  }
  fresh(a, preset);
  set_hosts(a, s2_fixture(h));
  constexpr double kX = 0.8125;
  float l[64], r[64];
  Events block;
  block.param(0xB00001, other);
  callback_requested = false;
  process(a.plugin, block, l, r, 64);   // the first change; its build is the main thread's
  struct Race {
    const clap_plugin_t* plugin;
    clap_id on, key;
    double x;
    int third, calls = 0;
  } race{a.plugin, h.slots[0].on.id, key->id, kX, third};
  bridge->build_seam(a.plugin, [](void* ctx) {
    auto* x = static_cast<Race*>(ctx);
    if (x->calls++) return;
    Events b;
    b.param(0xB00001, x->third);
    b.param(x->on, 1);
    b.param(x->key, x->x);
    for (std::size_t i = 1; i < b.params.size(); ++i) b.params[i].header.time = 32;
    float bl[64], br[64];
    process(x->plugin, b, bl, br, 64);   // the second change and X, between the build's two reads
  }, &race);
  callback_requested = false;
  a.plugin->on_main_thread(a.plugin);   // builds `other` with the count read after `third`'s change
  bridge->build_seam(a.plugin, nullptr, nullptr);
  for (int i = 0; i < 3; ++i) {   // `other`'s swap, `third`'s build, its swap
    blocks_of(a.plugin, 2, 256);
    if (callback_requested) { callback_requested = false; a.plugin->on_main_thread(a.plugin); }
  }
  const auto reads = [&](clap_id id) {
    double v = NAN;
    a.params->get_value(a.plugin, id, &v);
    return v;
  };
  double now = -1;
  a.params->get_value(a.plugin, 0xB00001, &now);
  bool ok = now == third && reads(h.slots[0].on.id) == 1 && reads(key->id) == kX;
  for (std::size_t i = 1; i < h.slots.size(); ++i) ok = ok && reads(h.slots[i].on.id) == 0;
  ok = ok && none_lost(bridge, a.plugin);   // kept, but no evidence on this fault: a forgotten entry is not counted lost
  const int calls = race.calls;
  close_instance(a);
  return calls == 0 ? -1 : ok ? 1 : 0;
}
// ---- S2 round 9: ADR-417 r3 and r4, and the round's review findings ------------------------------------------------
// The page's preset load as the page sends it (bridge_receive, Kind::Preset); `seq` is the message's.
void page_preset(Loaded& a, const preview_bridge_ext* bridge, long long& seq, int index) {
  bridge->receive(a.plugin, ("{\"type\":\"preset\",\"seq\":" + std::to_string(++seq) + ",\"index\":" + std::to_string(index) + "}").c_str());
}
// An inactive flush (the main thread) with `e`'s events, or none.
void inactive_flush(Loaded& a, Events& e) {
  e.seal();
  clap_input_events_t in{&e, events_size, events_get};
  clap_output_events_t sink{nullptr, out_push};
  a.params->flush(a.plugin, &in, &sink);
}
void main_if_asked(Loaded& a) {
  if (callback_requested) { callback_requested = false; a.plugin->on_main_thread(a.plugin); }
}
// Every value of `fixture` reads as it was set: the rack holds a restore of the chunk saved with it.
bool holds(Loaded& a, const std::vector<std::pair<clap_id, double>>& fixture) {
  bool same = !fixture.empty();
  for (const auto& [id, v] : fixture) {
    double got = NAN;
    same = same && a.params->get_value(a.plugin, id, &got) && got == v;
  }
  return same;
}
int preset_of(Loaded& a) {
  double now = -1;
  a.params->get_value(a.plugin, 0xB00001, &now);
  return int(now);
}

// ORDER OF ARRIVAL (ADR-417 r3, the human 2026-11-28, "The saved state"): the page's preset load and a host state
// restore, both arrived before either is applied (no block, flush or main-thread callback between them), in both
// orders. The chunk: `preset` with the S2 fixture (every slot on, every key off its default). The page loads `other`.
// PageFirst: the page's load arrived first, so it loses although its edit drains after the restore: the plug-in names
// `preset`, every switch and key reads as the chunk saved it, and the page's frame still completes its load (its ack
// reaches the load's seq: the page is never left waiting). RestoreFirst: the page's load arrived after the restore, so
// it wins (the later event): `other` with its own dry patch, the chunk's Device keys kept. `active`: an audio block
// drains the page's edit, then the main thread builds and a block swaps; otherwise the host deactivates first, an
// inactive flush drains it, and the plug-in is activated again after (the state must stand there too). 1: so; 0: not;
// -1: no run.
int arrival_order_run(const char* path, int preset, int other, bool page_first, bool active) {
  Loaded a;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  if (!bridge || preset == other) {
    close_instance(a);
    return -1;
  }
  long long seq = 0;
  const RackHello h = rack_hello(a, bridge, seq);
  const std::vector<std::pair<clap_id, double>> fixture = s2_fixture(h);
  fresh(a, preset);
  set_hosts(a, fixture);
  std::string with_fx;
  if (h.slots.empty() || !save_to(a, with_fx) || !has(with_fx, "\nfx.on ")) {
    close_instance(a);
    return -1;
  }
  if (!active) {
    a.plugin->stop_processing(a.plugin);
    a.plugin->deactivate(a.plugin);
    a.plugin->on_main_thread(a.plugin);
  }
  callback_requested = false;
  bool restored = false;
  if (page_first) {
    page_preset(a, bridge, seq, other);
    restored = state_only(a, with_fx);
  } else {
    restored = state_only(a, with_fx);
    page_preset(a, bridge, seq, other);
  }
  const long long page_seq = seq;
  std::string frame;
  if (active) {
    for (int i = 0; i < 3; ++i) {   // the drain, the build, the swap, and the frame that completes the page's load
      blocks_of(a.plugin, 1, 64);
      main_if_asked(a);
      blocks_of(a.plugin, 2, 256);
      frame = bridge->frame(a.plugin);
      main_if_asked(a);
    }
  } else {
    Events none;
    inactive_flush(a, none);
    frame = bridge->frame(a.plugin);
    main_if_asked(a);
  }
  const RackAfter x = rack_after(a, h, fixture, with_fx);
  const auto stands = [&] {
    return page_first ? preset_of(a) == preset && holds(a, fixture) : preset_of(a) == other && x.switches && x.keys_default && x.devices_kept;
  };
  bool ok = restored && ack_of(frame) >= page_seq && stands();
  if (!active) {
    ok = ok && a.plugin->activate(a.plugin, 44100, 1, 512) && a.plugin->start_processing(a.plugin);
    blocks_of(a.plugin, 2, 256);
    main_if_asked(a);
    blocks_of(a.plugin, 2, 256);
    ok = ok && (page_first ? preset_of(a) == preset && holds(a, fixture) : preset_of(a) == other && rack_after(a, h, fixture, with_fx).switches);
  }
  close_instance(a);
  return ok ? 1 : 0;
}

// ORDER OF ARRIVAL's other half (ADR-417 r3; S2 round 10, reviewer finding: only the drain that sees the restore's
// count was ever run). The page's load of `other` arrives first; an ACTIVE block drains it, and inside the drain, past
// its check of the count and before its write (preview_bridge_ext::page_load_seam, on the audio thread), the host's
// state restore of `preset` with the S2 fixture starts on a second thread. The seam holds until that restore returns
// (the fault: it wrote while the drain still would) or the plug-in says it waits for the drain (the rule), events not
// deadlines. The restore is later than the load, so it stands: the plug-in names `preset`, every fixture value reads as
// the chunk saved it, a save writes the chunk's fx lines, the page's frame completes its load, and the host never
// hears the page's preset on the draining block's output events (the drain reports it dropped). `race` false is the
// run's control, the seam unset: that block's drain applies the load, and the host hears Preset = `other` on it (so
// the output capture can see the value the race run must not carry). 1: so; 0: not; -1: no run (the race never ran).
// `need_wait` (round 11, reviewer finding: the no-wait plant failed on the wait count it removes, never on an outcome)
// says which way the race is proven reached. True, the rule: the restore said it waits (the clean build's proof). False,
// only for the no-wait plant: the restore returned while the drain was held past its check, so the drain's write comes
// after it; that run is judged on what the plug-in ends on alone (the preset, the fixture, the saved fx, the host not
// told), so its control fires only if the drain's write landed over the restore. A race not reached either way is -1;
// a race whose seam's wait tripped race_wait's bound is -2, stuck (red for the clean build and for every plant alike).
// Round 12 (reviewer finding: only the draining block's output events were read): the host is not told the page's
// preset on the three build, swap and frame cycles after it either (`told_after`), so a later block that reported the
// dropped load would read red too.
int page_load_race_run(const char* path, int preset, int other, bool race, bool need_wait = true) {
  Loaded a;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  if (!bridge || preset == other) {
    close_instance(a);
    return -1;
  }
  long long seq = 0;
  const RackHello h = rack_hello(a, bridge, seq);
  const std::vector<std::pair<clap_id, double>> fixture = s2_fixture(h);
  fresh(a, preset);
  set_hosts(a, fixture);
  std::string chunk;
  if (h.slots.empty() || !save_to(a, chunk) || !has(chunk, "\nfx.on ")) {
    close_instance(a);
    return -1;
  }
  callback_requested = false;
  page_preset(a, bridge, seq, other);
  const long long page_seq = seq;
  struct Race {
    Loaded* a;
    const preview_bridge_ext* bridge;
    const std::string* chunk;
    int calls = 0;
    std::atomic<bool> restored{false};
    bool loaded = false, returned_inside = false, waited = false, stuck = false;
    std::thread main;
  } x{&a, bridge, &chunk};
  if (race)
    bridge->page_load_seam(a.plugin, [](void* ctx) {
      auto* r = static_cast<Race*>(ctx);
      if (r->calls++) return;
      r->main = std::thread([r] {
        r->loaded = state_only(*r->a, *r->chunk);
        r->restored.store(true);
      });
      r->stuck = !race_wait([r] { return r->restored.load() || r->bridge->page_load_waits(r->a->plugin) != 0; });
      r->returned_inside = r->restored.load();
      r->waited = !r->returned_inside && !r->stuck;
    }, &x);
  float l[256], r[256];
  Events drain;
  Heard heard;
  process(a.plugin, drain, l, r, 64, &heard);   // the drain, and (race) the restore that begins inside it
  bridge->page_load_seam(a.plugin, nullptr, nullptr);
  if (x.main.joinable() && !race_wait([&] { return x.restored.load(); })) race_stuck_exit("the page-load race");
  if (x.main.joinable()) x.main.join();
  if (x.stuck) {
    std::printf("     page-load race on %s: STUCK, the restore neither returned nor waited within 10 s\n", path);
    close_instance(a);
    return -2;
  }
  const auto tells = [&](const Heard& got, int index) {
    bool any = false;
    for (const auto& [kind, id, v] : got.list) any = any || (kind == 'v' && id == 0xB00001 && v == double(index));
    return any;
  };
  const bool told = tells(heard, other);
  std::string frame;
  Heard after;   // every output event of the blocks below
  for (int i = 0; i < 3; ++i) {   // the build, the swap, and the frame that completes the page's load
    main_if_asked(a);
    for (int b = 0; b < 2; ++b) {
      Events none;
      process(a.plugin, none, l, r, 256, &after);
    }
    frame = bridge->frame(a.plugin);
    main_if_asked(a);
  }
  const bool told_after = tells(after, other);
  int result = -1;
  if (!race) {
    // The capture's own control for `told_after`: a page load drained on a block after those cycles, captured the same
    // way, is heard (so the after-capture can see a Preset value the race run must not carry). Read the outcome first:
    // this later load changes the preset.
    const bool applied = told && preset_of(a) == other;
    page_preset(a, bridge, seq, preset);
    Heard echo;
    Events none;
    process(a.plugin, none, l, r, 64, &echo);
    const bool heard_later = tells(echo, preset);
    result = applied && heard_later ? 1 : 0;
    std::printf("     page-load race control on %s: host told %d on the draining block, the later capture hears a later load %d\n", path, told, heard_later);
  } else if (x.calls > 0 && x.loaded && (need_wait ? x.waited : x.returned_inside)) {
    std::string again;
    // The whole save (ADR-418 r1, stage A review round 3): the restore is the patch, engine values and morph with the FX.
    const bool named = preset_of(a) == preset, held = holds(a, fixture), saved = save_to(a, again) && again == chunk;
    const bool acked = ack_of(frame) >= page_seq;
    // The restore's standing is the outcome; the frame's ack is the page's, and the no-wait plant is not judged on it.
    const bool stands = !told && !told_after && named && held && saved;
    result = (need_wait ? stands && acked : stands) ? 1 : 0;
    std::printf("     page-load race on %s: the restore %s; it names its preset %d, holds the fixture %d, saves its fx %d, host told %d (after it %d), frame acked %d\n",
                path, need_wait ? "waited for the drain" : "returned while the drain was held", named, held, saved, told, told_after, acked);
  }
  close_instance(a);
  return result;
}

// ADR-417 r4 (the human 2026-11-28, "Preset FX, then value"), on preview-testfx-default, whose DEFAULT preset is the
// entry carrying FX (every default module's slot on, keys at their defaults). An instance only initialised; an
// inactive flush switches the first slot OFF and sets its first non-Device continuous key at 0.8125; then its FIRST
// activation. The default preset's patch is loaded first and the host's values land on it: every other slot on, every
// key at its default but that one, the first slot off with its key at 0.8125, a save carrying the same, and the engine
// playing the default preset's own values (one call loads both: inactive_load, from the shadow the activation builds
// from), not the manifest's defaults. The rack's ids and the reference engine come from a second instance, opened and
// activated as a host would. 1: so; 0: not; -1: no run.
// Round 12 (reviewer finding: same_engine could not be shown to fail here): `differing`, when given, counts the host
// rows (every non-reserved manifest row, each of which same_engine reads) where the reference's engine, the default
// preset's own values, differs from the manifest's defaults, read as the plug-in reads them (an unprepared engine's
// param_v, preview_plugin.cpp's Rows). Zero would mean the two are the same values, and same_engine could not tell an
// engine built from the manifest's defaults (the first-flush-unloaded plant's) from the preset's.
int first_activation_fx_run(const char* path, int* differing = nullptr) {
  Loaded ref, a;
  const preview_bridge_ext* bridge = ref.open(path) ? bridge_of(ref) : nullptr;
  if (!bridge || !a.open(path, false)) {
    close_instance(ref);
    if (a.plugin) a.plugin->destroy(a.plugin);
    return -1;
  }
  long long seq = 0;
  const RackHello h = rack_hello(ref, bridge, seq);
  const SlotKey* key = late_key(h, 0);
  if (!key || h.slots.size() < 2) {
    close_instance(ref);
    a.plugin->destroy(a.plugin);
    return -1;
  }
  constexpr double kLate = 0.8125;
  Events e;
  e.param(h.slots[0].on.id, 0);
  e.param(key->id, kLate);
  inactive_flush(a, e);   // before any activation: the main thread
  callback_requested = false;
  const bool live = a.plugin->activate(a.plugin, 44100, 1, 512) && a.plugin->start_processing(a.plugin);
  blocks_of(a.plugin, 2, 256);
  main_if_asked(a);
  blocks_of(a.plugin, 2, 256);
  set_hosts(ref, {{h.slots[0].on.id, 0}, {key->id, kLate}});   // round 13: the reference's save holds the same sets
  blocks_of(ref.plugin, 2, 256);
  main_if_asked(ref);
  const auto reads = [&](clap_id id) {
    double v = NAN;
    a.params->get_value(a.plugin, id, &v);
    return v;
  };
  bool ok = live && reads(h.slots[0].on.id) == 0 && reads(key->id) == kLate;
  for (std::size_t i = 0; i < h.slots.size(); ++i) {
    if (i > 0) ok = ok && reads(h.slots[i].on.id) == 1;
    for (const SlotKey& k : h.slots[i].keys)
      if (&k != key) ok = ok && reads(k.id) == host_form(k, k.def);
  }
  std::string saved;
  ok = ok && save_to(a, saved) && !has(saved, "\nfx.on " + std::to_string(h.slots[0].n) + " 0 1\n");
  for (std::size_t i = 1; i < h.slots.size(); ++i) ok = ok && has(saved, "\nfx.on " + std::to_string(h.slots[i].n) + " 0 1\n");
  ok = ok && same_engine(a, ref);
  // Round 13 (reviewer finding: the save was read only for its fx.on lines): the whole save against the reference's,
  // exactly. ADR-418 r1: whole, the morph's lines included (round 13 left them out as a hole awaiting a ruling; the
  // instance holds the default's corners from its creation now, ADR-418 r4).
  std::string expected;
  const bool whole = save_to(ref, expected) && saved == expected;
  std::printf("     first activation's load on %s: the save as the reference's, whole %d (%d lines apart)\n", path, whole, lines_apart(saved, expected));
  ok = ok && whole;
  if (differing) {
    *differing = 0;
    const preview_bridge_ext* br = bridge_of(ref);
    auto manifest = horde::make_engine();
    for (std::size_t i = 0; manifest && br && i < horde::manifest_size(); ++i) {
      const horde::ParamInfo& row = horde::manifest_param(i);
      if (row.reserved) continue;
      const double preset_v = br->engine_v(ref.plugin, row.id), default_v = manifest->param_v(row.id);
      *differing += !std::isnan(preset_v) && !std::isnan(default_v) && preset_v != default_v;
    }
  }
  close_instance(a);
  close_instance(ref);
  return ok ? 1 : 0;
}

// ADR-417 r4's guard's three no-load cases (S2 rounds 12 and 13). ADR-418 r4 retired that guard (the instance holds the
// default preset from its creation, plugin_init, so no flush loads it); the three cases hold by construction now and
// these runs assert exactly what they asserted. On preview-testfx-default, an instance only initialised, before its
// FIRST activation:
//   AfterRestore: the host restores a chunk naming `preset` (NOT the default) with the S2 fixture (every slot on, every
//     key a step from its default), then an inactive flush sets the first slot's first continuous key at 0.8125, then
//     the first activation. The flush must not load anything: the restore set the shadow and the rack.
//   TwoFlushes: a flush sets X (the first slot's key at 0.8125), a second flush sets Y (the second slot's key at
//     0.1875), then the first activation. Neither flush loads the default over the other's values.
//   EmptyFlush (round 13): an inactive flush with nothing in it, then the first activation. The flush must load nothing,
//     so the instance plays the default preset as it was created, its corners too.
// Judged on what the plug-in ends on: the preset it names, every rack value, its engine values and a save, each against
// a reference instance opened and activated as a host would and given the same restore or sets. The save is compared
// WHOLE in every mode (ADR-418 r1; round 13 left the morph's lines out of two of them as a hole awaiting a ruling). Its
// plants keep the retired guard's faults (preview_plugin.cpp, params_flush): preview-plant-first-flush-reloads (a flush
// before the first activation loads the wanted preset over what the instance holds) loads `preset`'s own dry patch over
// the restore, or the default's over X; preview-plant-first-flush-empty-loads (the retired mechanism whole: no default
// at creation, the old load of values and FX at a flush with nothing in it) leaves the activation keeping a shadow with
// no corners (the manifest's defaults are saved as corners B to D). Every run prints its outcome terms. 1: so; 0: not;
// -1: no run.
enum class Guard { AfterRestore, TwoFlushes, EmptyFlush };
int first_flush_guard_run(const char* path, int preset, Guard mode) {
  Loaded ref, a;
  const preview_bridge_ext* bridge = ref.open(path) ? bridge_of(ref) : nullptr;
  if (!bridge || !a.open(path, false)) {
    close_instance(ref);
    if (a.plugin) a.plugin->destroy(a.plugin);
    return -1;
  }
  long long seq = 0;
  const RackHello h = rack_hello(ref, bridge, seq);
  const SlotKey* x = late_key(h, 0);
  const SlotKey* y = late_key(h, 1);
  const int default_preset = preset_of(ref);
  if (!x || !y || h.slots.size() < 2 || preset < 0 || preset == default_preset) {
    close_instance(ref);
    a.plugin->destroy(a.plugin);
    return -1;
  }
  constexpr double kX = 0.8125, kY = 0.1875;
  std::vector<std::pair<clap_id, double>> fixture, sets;
  std::string chunk;
  if (mode == Guard::AfterRestore) {
    fixture = s2_fixture(h);
    fresh(ref, preset);
    set_hosts(ref, fixture);
    if (!save_to(ref, chunk) || !has(chunk, "\nfx.on ") || lines_of(chunk, "preset ") != "preset " + std::to_string(chunk_of_preset(preset)) + "\n" ||
        !state_only(a, chunk)) {
      close_instance(ref);
      a.plugin->destroy(a.plugin);
      return -1;
    }
    sets = {{x->id, kX}};
    Events e;
    e.param(x->id, kX);
    inactive_flush(a, e);   // after the restore, before any activation: the main thread
  } else if (mode == Guard::EmptyFlush) {
    Events none;
    inactive_flush(a, none);   // an input list of size 0, before any activation
  } else {
    sets = {{x->id, kX}, {y->id, kY}};
    Events first, second;
    first.param(x->id, kX);
    second.param(y->id, kY);
    inactive_flush(a, first);
    inactive_flush(a, second);
  }
  callback_requested = false;
  set_hosts(ref, sets);   // the reference: the same values on the same patch, set as a host would while it plays
  const bool live = a.plugin->activate(a.plugin, 44100, 1, 512) && a.plugin->start_processing(a.plugin);
  blocks_of(a.plugin, 2, 256);
  main_if_asked(a);
  blocks_of(a.plugin, 2, 256);
  blocks_of(ref.plugin, 2, 256);
  main_if_asked(ref);
  // The restore's fixture under the set: every fixture value but the one the flush set; then the sets themselves.
  std::vector<std::pair<clap_id, double>> want;
  for (const auto& [id, v] : fixture)
    if (id != x->id) want.emplace_back(id, v);
  const bool named = preset_of(a) == (mode == Guard::AfterRestore ? preset : default_preset);
  const bool kept = want.empty() || holds(a, want);
  const bool set_on_top = sets.empty() || holds(a, sets);   // holds() reads an empty list as false
  std::string saved, expected;
  const bool saves = save_to(a, saved) && save_to(ref, expected);
  const bool same_save = saves && saved == expected;   // whole, every mode (ADR-418 r1)
  const bool engine = same_engine(a, ref);
  const char* name = mode == Guard::AfterRestore ? "after a restore" : mode == Guard::TwoFlushes ? "two flushes" : "an empty flush";
  std::printf("     first-flush guard (%s) on %s: names preset %d (want %d) %d, %s %d, the set%s on top %d, save as the reference's (whole) %d (%d lines apart), engine as the reference's %d\n",
              name, path, preset_of(a), mode == Guard::AfterRestore ? preset : default_preset,
              named, mode == Guard::AfterRestore ? "the restore's fixture kept" : "(no fixture)", kept,
              mode == Guard::AfterRestore ? "" : mode == Guard::TwoFlushes ? "s (X and Y)" : "s (none)", set_on_top, same_save,
              saves ? lines_apart(saved, expected) : -1, engine);
  const bool ok = live && named && kept && set_on_top && same_save && engine;
  close_instance(a);
  close_instance(ref);
  return ok ? 1 : 0;
}

// ---- ADR-418 (the human 2026-11-28: "when ableton saves, whatever was being worked on is what loads") ---------------
// The first line of a chunk (its version), for the runs' printed outcome terms.
std::string head_of(const std::string& chunk) { return chunk.substr(0, chunk.find('\n')); }

// The frame's corner texts and heard texts, as the page reads them: the morph member's `ratios` (four corners' two
// texts) and `texts` (the two the engine heard last), each as its JSON text. A hello makes the frame that answers it
// carry everything again, and `want` asks for the morph. Blocks of 128 frames, within every activation these runs make.
// While the morph is off the sound's texts are state NO save carries (the audible corner is skipped, no row holds a
// text: r5's self-contained save is a later stage's), so a reactivation run reads them here, never through a save
// (ADR-418 stage A review round 2: a check through the save shares the save's blind spot).
struct FrameTexts { std::string corners, heard; bool read = false; };
std::string member_in(const std::string& frame, const std::string& tag, const char* close) {
  const std::size_t at = frame.find(tag);
  if (at == std::string::npos) return "";
  const std::size_t end = frame.find(close, at + tag.size());
  return end == std::string::npos ? "" : frame.substr(at, end + std::strlen(close) - at);
}
FrameTexts texts_in(Loaded& p, const preview_bridge_ext* bridge, long long& seq) {
  FrameTexts out;
  post(p.plugin, bridge, seq, "\"type\":\"want\",\"osc\":[],\"members\":false,\"morph\":true");
  const long long mine = ++seq;
  bridge->receive(p.plugin, ("{\"seq\":" + std::to_string(mine) + ",\"type\":\"hello\"}").c_str());
  for (int round = 0; round < 6; ++round) {
    float l[128], r[128];
    Events none;
    process(p.plugin, none, l, r, 128);
    const std::string frame = bridge->frame(p.plugin);
    if (ack_of(frame) < mine) continue;
    out.corners = member_in(frame, "\"ratios\":[[", "]]");
    out.heard = member_in(frame, "\"texts\":[", "]");
    out.read = !out.corners.empty() && !out.heard.empty() && out.heard != "\"texts\":[\"\",\"\"]";
    break;
  }
  return out;
}

// H1: A REACTIVATION IS NOT A PATCH LOAD. A host deactivates and activates an instance (a track frozen or disabled, a
// sample-rate or buffer change, an offline render) and every edit must survive it. On `preset`: the S2 fixture (every
// slot on, every key a step from its default), osc1.detune moved by the host, out.level moved by the page's `set`, and
// osc1.detune in corner C moved by the page's `corner` message (the morph off at A, so corner C is frozen and saved).
// Then save, deactivate, activate, play the chord (2 s at blocks of 128, released at 1.5 s), save again. The two saves
// must be byte-identical, and the render must equal what a never-activated instance plays after a host restore of the
// first save (a reactivation is the instance restoring its own work). Live: the edits made on the built preset.
// Restored: a host restore of that save into another instance, built, then the reactivation there (the restored
// chunk's work survives too). MorphOn (stage A review round 2): Live's edits, then the morph on with a non-default law
// and glide, the pad between corners (host automation of morph.x and morph.y), a waypoint on osc1.detune, a region
// lock on osc1.octave, a key mode and a count, so the reactivation's fresh resolver has the whole morph system to
// rebuild. In every mode the frame's corner texts and heard texts after the reactivation must equal those before it
// (texts_in: state the save comparison cannot see). `rate` and `max`: the reactivation's (and the reference's)
// activation, 44100 and 512 or a host's other rate and buffer. Controls: the first save holds every edit (so the
// comparison is of a save with work in it), and an instance on the same preset with the same fixture and (MorphOn) the
// same morph system, but without the engine and corner edits, plays otherwise (so the render compares heard edits, not
// the rack or the morph settings, which a reset keeps). In MorphOn (stage A review round 3, the reviewer's finding: the
// render could not tell a reset from a kept patch there) a second corner edit, mix.osc1 in corner C, carries the
// render: with the morph on, osc1.detune is the waypoint's at every pad position and out.level is under a count, so the
// first corner edit and the engine edits are not heard, but corner C weighs at the pad (0.3125, 0.6875) and mix.osc1 has
// no waypoint, mode or lock. The reactivation-resets plant (the build before ADR-418, keeps_shadow alone) must fail it,
// and `legs` reports the save and render legs on their own so the call site holds each to 0 on it: a conjunction that
// reads 0 on one leg alone hides a blind render (it did, in MorphOn, before round 3). 1: so; 0: not; -1: no run.
enum class Rework { Live, Restored, MorphOn };
struct ReworkLegs { int save = -1, render = -1; };
int reactivation_keeps_edits_run(const char* path, int preset, Rework mode, double rate = 44100, std::uint32_t max = 512, ReworkLegs* legs = nullptr) {
  Loaded a, sub, ref, plain;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  const horde::ParamInfo* detune = horde::find_param("osc1.detune");
  const horde::ParamInfo* level = horde::find_param("out.level");
  const horde::ParamInfo* mix = horde::find_param("mix.osc1");
  if (!bridge || !detune || !level || !mix) {
    close_instance(a);
    return -1;
  }
  long long seq = 0;
  const RackHello h = rack_hello(a, bridge, seq);
  const std::vector<std::pair<clap_id, double>> fixture = s2_fixture(h);
  std::vector<std::pair<clap_id, double>> sets = fixture;
  fresh(a, preset);
  // Dyadic values a step from the preset's own (no threshold: a value, not a tolerance).
  const double own_detune = bridge->engine_v(a.plugin, detune->id), own_level = bridge->engine_v(a.plugin, level->id);
  const double new_detune = own_detune == 0.8125 ? 0.1875 : 0.8125, new_level = own_level == 0.4375 ? 0.5625 : 0.4375;
  sets.emplace_back(detune->id, new_detune);
  set_hosts(a, sets);
  const bool page_set = !send_until_acked(a.plugin, bridge, seq, set_body("out.level", new_level)).empty();
  const bool corner_set = !send_until_acked(a.plugin, bridge, seq, "\"type\":\"corner\",\"index\":2,\"values\":{\"osc1.detune\":0.0625}").empty();
  // MorphOn's heard corner edit (round 3): mix.osc1 in corner C, a step from that corner's own value (a value, not a
  // tolerance), the one edit the morph lets the render hear.
  const double own_mix = bridge->engine_v(a.plugin, mix->id), new_mix = own_mix == 0.9375 ? 0.0625 : 0.9375;
  const bool mix_set = mode != Rework::MorphOn ||
                       !send_until_acked(a.plugin, bridge, seq, "\"type\":\"corner\",\"index\":2,\"values\":{\"mix.osc1\":" + num17(new_mix) + "}").empty();
  // The morph system, after the engine edits (a set of a key the morph resolves is refused while it is on), on the
  // subject and on the unedited control alike, so the control differs from the subject by the edits alone.
  const auto morph_system = [](Loaded& p, const preview_bridge_ext* b, long long& n) {
    post(p.plugin, b, n, "\"type\":\"morph\",\"settings\":{\"morph.on\":1,\"morph.law\":0.25,\"morph.glide\":0.0625}");
    post(p.plugin, b, n, "\"type\":\"modes\",\"modes\":{\"osc1.octave\":\"quantum\"},\"counts\":{\"out.level\":2}");
    post(p.plugin, b, n, "\"type\":\"waypoints\",\"key\":\"osc1.detune\",\"points\":[{\"x\":0.5,\"y\":0.5,\"v\":0.9375}]");
    post(p.plugin, b, n, "\"type\":\"lock\",\"key\":\"osc1.octave\",\"offsets\":[0.5,-0.25,0.125]");
    const bool acked = !send_until_acked(p.plugin, b, n, "\"type\":\"waypointLaw\",\"law\":\"tin\",\"clamp\":false").empty();
    pad_to(p, 0.3125, 0.6875);
    return acked;
  };
  const bool morph_set = mix_set && (mode != Rework::MorphOn || morph_system(a, bridge, seq));
  blocks_of(a.plugin, 2, 256);
  main_if_asked(a);
  std::string first;
  bool ran = !h.slots.empty() && page_set && corner_set && morph_set && save_to(a, first);
  bool work = ran && has(first, "\nfx.on ") && has(first, "\n" + std::to_string(detune->id) + " " + num17(new_detune) + "\n") &&
              has(first, "\n" + std::to_string(level->id) + " " + num17(new_level) + "\n") &&
              has(first, "\nmorph corner 2 " + std::to_string(detune->id) + " 0.0625\n");
  if (mode == Rework::MorphOn)
    work = work && has(first, "\nmorph setting morph.on ") && has(first, "\nmorph setting morph.law ") && has(first, "\nmorph position ") &&
           has(first, "\nmorph mode ") && has(first, "\nmorph waypoints ") && has(first, "\nmorph lock ") && has(first, "\nmorph waypointlaw ") &&
           has(first, "\nmorph corner 2 " + std::to_string(mix->id) + " ");
  Loaded* subject = &a;
  const preview_bridge_ext* subject_bridge = bridge;
  long long sub_seq = 0;
  long long* subject_seq = &seq;
  bool restored_same = true;
  if (ran && mode == Rework::Restored) {
    std::string built;
    ran = sub.open(path) && load_from(sub, first) && save_to(sub, built);
    restored_same = built == first;
    subject = &sub;
    subject_bridge = ran ? bridge_of(sub) : nullptr;
    subject_seq = &sub_seq;
    ran = ran && subject_bridge;
  }
  FrameTexts before, after;
  std::string second;
  std::vector<float> heard, expected, unedited;
  if (ran) {
    before = texts_in(*subject, subject_bridge, *subject_seq);
    std::string again;   // the texts' read changes nothing a save holds
    ran = save_to(*subject, again) && again == first;
  }
  if (ran) {
    reactivate(*subject, rate, max);
    heard = play_here(*subject, {128});
    ran = save_to(*subject, second);
    after = texts_in(*subject, subject_bridge, *subject_seq);
  }
  if (ran) {   // the reference: a never-activated instance, a host restore of the first save, its first activation
    ran = ref.open(path, false) && state_only(ref, first) && ref.plugin->activate(ref.plugin, rate, 1, max) && ref.plugin->start_processing(ref.plugin);
    if (ran) expected = play_here(ref, {128});
  }
  const preview_bridge_ext* plain_bridge = ran && plain.open(path) ? bridge_of(plain) : nullptr;
  if (plain_bridge) {   // the control: the same preset, fixture and morph system, with none of the engine or corner edits
    long long plain_seq = 0;
    (void)rack_hello(plain, plain_bridge, plain_seq);
    fresh(plain, preset);
    set_hosts(plain, fixture);
    if (mode != Rework::MorphOn || morph_system(plain, plain_bridge, plain_seq)) {
      blocks_of(plain.plugin, 2, 256);
      main_if_asked(plain);
      reactivate(plain, rate, max);
      unedited = play_here(plain, {128});
    }
  }
  const bool same_save = ran && second == first, same_render = ran && !heard.empty() && heard == expected && peak(heard) > 0;
  const bool edits_heard = !unedited.empty() && unedited != heard;
  if (legs) *legs = ReworkLegs{ran ? int(same_save) : -1, ran ? int(same_render) : -1};
  const bool texts_read = before.read && after.read, same_texts = texts_read && before.corners == after.corners && before.heard == after.heard;
  const char* what = mode == Rework::Live ? "edits on the built preset" : mode == Rework::Restored ? "a restored chunk, built" : "the morph on between corners";
  std::printf("     reactivation (%s, at %.0f Hz, %u frames) on %s: the first save holds the work %d (%s), restored as saved %d, the save after it byte-identical %d (%d lines apart), the render as a restore of the first save's %d, the edits heard (the same fixture and morph without them plays otherwise) %d, the frame's corner and heard texts read %d and kept %d\n",
              what, rate, max, path, work, head_of(first).c_str(), restored_same, same_save, ran ? lines_apart(first, second) : -1, same_render, edits_heard,
              texts_read, same_texts);
  if (texts_read && !same_texts)
    std::printf("       texts before: %s %s\n       texts after:  %s %s\n", before.corners.c_str(), before.heard.c_str(), after.corners.c_str(), after.heard.c_str());
  close_instance(a);
  close_instance(sub);
  close_instance(ref);
  close_instance(plain);
  if (!ran || !work || !texts_read) return -1;
  return same_save && same_render && restored_same && edits_heard && same_texts ? 1 : 0;
}

// H1, THE SOUND'S TEXTS (stage A review round 2, the reviewer's finding: with the morph off, a reactivation gave the
// sound the preset's ratios texts, and no save could see it). While the morph is off the sound's texts are the audible
// corner's, which a save skips, so this run reads the frame's texts and the render, never the save. Setup: `preset`
// saved with the morph on, that chunk given corner D (index 3) another ratios text for osc1 (`kOtherText`, the text
// every other bank entry holds, so the engine takes it), restored; then the page turns the morph off with corner D
// audible (v 1: the setting's last option), and the hand-over (MO-20) gives the engine corner D's sound, that text
// included. Then deactivate, activate (`rate`, `max`), play the chord. Kept: the frame's heard texts and corner texts
// after the reactivation equal those before it, and the heard text before it is kOtherText (the control: the sound's
// text is not the preset's, so a reset is visible). The render is a never-activated instance's
// that restores the save made before the reactivation, sample for sample, though that save loses the sound's texts (it
// skips that corner: r5's later stage): the engine carries a text but plays none since the blades left it. Should a text
// be played again, this goes red, and the render has to tell the two apart as it did. `preset` is Smoke ratios (the call
// site's), the one entry whose own osc1 text is another.
// preview-plant-reactivation-resets-texts (the kept build before this round, which gave the audible corner the
// preset's texts) and preview-plant-reactivation-resets must fail it. 1: so; 0: not; -1: no run.
constexpr const char* kOtherText = "1, 5/4, 3/2";
int reactivation_keeps_texts_run(const char* path, int preset, double rate = 44100, std::uint32_t max = 512) {
  Loaded maker, a, ref;
  const preview_bridge_ext* mb = maker.open(path) ? bridge_of(maker) : nullptr;
  long long mseq = 0;
  std::string made;
  if (mb) {
    fresh(maker, preset);
    (void)send_until_acked(maker.plugin, mb, mseq, "\"type\":\"morph\",\"settings\":{\"morph.on\":1,\"morph.glide\":0}");
    blocks_of(maker.plugin, 2, 256);
  }
  const std::string on_line = "\nmorph setting morph.on 1\n";
  const bool saved = mb && save_to(maker, made) && has(made, on_line) && !has(made, "\nmorph ratios ");
  close_instance(maker);
  if (!saved) return -1;
  std::string chunk = made;
  chunk.insert(chunk.find(on_line) + on_line.size(), std::string("morph ratios 3 0 \"") + kOtherText + "\"\n");
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  long long seq = 0;
  bool ran = bridge && load_from(a, chunk);
  ran = ran && !send_until_acked(a.plugin, bridge, seq, "\"type\":\"morph\",\"settings\":{\"morph.on\":0,\"morph.audible\":1}").empty();
  if (ran) {
    blocks_of(a.plugin, 2, 256);
    main_if_asked(a);
  }
  FrameTexts before, after;
  std::string first, second;
  std::vector<float> heard, textless;
  if (ran) {
    before = texts_in(a, bridge, seq);
    ran = save_to(a, first);
  }
  if (ran) {
    reactivate(a, rate, max);
    heard = play_here(a, {128});
    ran = save_to(a, second);
    after = texts_in(a, bridge, seq);
  }
  if (ran) {   // the save's restore, which plays the preset's texts: the save does not carry the sound's (r5's)
    ran = ref.open(path, false) && state_only(ref, first) && ref.plugin->activate(ref.plugin, rate, 1, max) && ref.plugin->start_processing(ref.plugin);
    if (ran) textless = play_here(ref, {128});
  }
  const std::string other = std::string("\"texts\":[\"") + kOtherText + "\",";
  const bool control = before.read && before.heard.rfind(other, 0) == 0;
  const bool texts_read = before.read && after.read, kept = texts_read && before.corners == after.corners && before.heard == after.heard;
  const bool same_save = ran && first == second;   // blind to the texts (the audible corner is skipped), held anyway
  const bool same_sound = ran && !heard.empty() && heard == textless && peak(heard) > 0;
  std::printf("     reactivation (the morph off on a corner whose texts are not the preset's, at %.0f Hz, %u frames) on %s: the sound's heard text is the corner's %d, the frame's corner and heard texts read %d and kept %d, the save after it byte-identical %d, the render a restore's of that save, which loses the texts nothing plays, %d\n",
              rate, max, path, control, texts_read, kept, same_save, same_sound);
  if (texts_read && !kept)
    std::printf("       texts before: %s %s\n       texts after:  %s %s\n", before.corners.c_str(), before.heard.c_str(), after.corners.c_str(), after.heard.c_str());
  close_instance(a);
  close_instance(ref);
  if (!ran || !texts_read || !control) return -1;
  return kept && same_save && same_sound ? 1 : 0;
}

// R4 AND H3: AN INSTANCE HOLDS THE DEFAULT PRESET FROM ITS CREATION. A save from an instance never activated and never
// flushed (a project saved with the audio engine off, a wrapper's state read before activation, a validator's round
// trip) is the default preset: byte for byte the save of a fresh activated instance, and of an instance that loaded the
// default through a preset change (the reference no creation path shares, so a creation that loads the values but not
// the corners cannot match it). Every host parameter a never-activated instance reports (params_get_value) is the
// fresh activated one's. A next session that restores that save renders what a fresh instance renders. Controls: the
// first-flush-unloaded plant (created holding the manifest's defaults) and the inactive-load-no-morph plant (created
// without the default's corners) must fail it. 1: so; 0: not; -1: no run.
int never_activated_run(const char* path) {
  Loaded never, activated, loaded, next, fresh_one;
  if (!never.open(path, false) || !activated.open(path) || !loaded.open(path)) {
    if (never.plugin) never.plugin->destroy(never.plugin);
    close_instance(activated);
    close_instance(loaded);
    return -1;
  }
  const int def = preset_of(activated);
  fresh(loaded, def);
  blocks_of(loaded.plugin, 2, 256);
  main_if_asked(loaded);
  std::string n, a, l;
  const bool saves = save_to(never, n) && save_to(activated, a) && save_to(loaded, l);
  const bool same = saves && n == a && a == l;
  // Every host parameter, by its index: the never-activated instance against the activated one.
  int values = 0, apart = 0;
  for (std::uint32_t i = 0; i < activated.params->count(activated.plugin); ++i) {
    clap_param_info_t info{};
    double x = NAN, y = NAN;
    if (!activated.params->get_info(activated.plugin, i, &info)) continue;
    ++values;
    const bool both = never.params->get_value(never.plugin, info.id, &x) && activated.params->get_value(activated.plugin, info.id, &y);
    apart += !both || !(x == y || (std::isnan(x) && std::isnan(y)));
  }
  std::vector<float> restored, created;
  bool played = saves && next.open(path, false) && state_only(next, n) && next.plugin->activate(next.plugin, 44100, 1, 512) &&
                next.plugin->start_processing(next.plugin) && fresh_one.open(path);
  if (played) {
    restored = play_here(next, {128});
    created = play_here(fresh_one, {128});
  }
  const bool same_render = played && restored == created && peak(restored) > 0;
  std::printf("     never-activated save on %s: as a fresh activated instance's %d and as a load of the default's %d (%d and %d lines apart; \"%s\", \"%s\", \"%s\"), its host values as the activated one's on %d of %d, a next session restoring it renders as a fresh instance %d\n",
              path, saves && n == a, saves && a == l, saves ? lines_apart(n, a) : -1, saves ? lines_apart(a, l) : -1, head_of(n).c_str(), head_of(a).c_str(),
              head_of(l).c_str(), values - apart, values, same_render);
  never.plugin->destroy(never.plugin);
  close_instance(activated);
  close_instance(loaded);
  close_instance(next);
  close_instance(fresh_one);
  return same && values > 0 && apart == 0 && same_render ? 1 : 0;
}

// H2: A LOAD WHILE INACTIVE IS A WHOLE PATCH LOAD. The same preset change, made while active (built and swapped) and
// while inactive (loaded at once), from the same patch `from`, must leave the same patch: byte-identical saves, both
// while inactive and after the activation (which loads nothing more). `via`: the page's preset message, the host's
// Preset (an event in a block, or in a flush), or the window's own (its menu, Prev and Next: an edit the next block or
// flush drains). From a demo to a factory preset, the stale corners would be the demo's; from a factory preset to a
// demo, the demo's corners and morph would be missing. The inactive-load-no-morph plant (S2 round 13's inactive load:
// the shadow and the FX alone) must fail it. 1: so; 0: not; -1: no run.
int inactive_vs_active_run(const char* path, int from, int to, Via via) {
  Loaded x, y;
  const preview_bridge_ext* bx = x.open(path) ? bridge_of(x) : nullptr;
  const preview_bridge_ext* by = y.open(path) ? bridge_of(y) : nullptr;
  if (!bx || !by || from == to) {
    close_instance(x);
    close_instance(y);
    return -1;
  }
  long long sx = 0, sy = 0;
  fresh(x, from);
  fresh(y, from);
  // Active: the change, its build and its swap.
  if (via == Via::Page) {
    (void)send_until_acked(x.plugin, bx, sx, "\"type\":\"preset\",\"index\":" + std::to_string(to));
  } else if (via == Via::Window) {
    bx->edit(x.plugin, 0xB00001, to);
    blocks_of(x.plugin, 1, 64);
  } else {
    set_hosts(x, {{0xB00001, double(to)}});
  }
  for (int i = 0; i < 2; ++i) {
    main_if_asked(x);
    blocks_of(x.plugin, 2, 256);
  }
  // Inactive: the host deactivates first, then the change arrives; a flush applies it.
  y.plugin->stop_processing(y.plugin);
  y.plugin->deactivate(y.plugin);
  main_if_asked(y);
  Events e;
  if (via == Via::Page) page_preset(y, by, sy, to);
  else if (via == Via::Window) by->edit(y.plugin, 0xB00001, to);
  else e.param(0xB00001, to);
  inactive_flush(y, e);
  if (via == Via::Page) (void)by->frame(y.plugin);
  main_if_asked(y);
  std::string active, inactive, after;
  bool ran = preset_of(x) == to && preset_of(y) == to && save_to(x, active) && save_to(y, inactive);
  if (ran) {
    ran = y.plugin->activate(y.plugin, 44100, 1, 512) && y.plugin->start_processing(y.plugin);
    for (int i = 0; ran && i < 2; ++i) {
      blocks_of(y.plugin, 2, 256);
      main_if_asked(y);
    }
    ran = ran && save_to(y, after);
  }
  const char* how = via == Via::Page ? "the page's preset message" : via == Via::Window ? "the window's preset menu" : "the host's Preset";
  std::printf("     %s from %s to %s on %s: the inactive load's save as the active one's %d (%d lines apart; \"%s\" against \"%s\"), after the activation %d\n", how,
              kBank[from].name, kBank[to].name, path, ran && inactive == active, ran ? lines_apart(inactive, active) : -1, head_of(inactive).c_str(),
              head_of(active).c_str(), ran && after == active);
  close_instance(x);
  close_instance(y);
  if (!ran) return -1;
  return inactive == active && after == active ? 1 : 0;
}

// ADR-418 stage A review round 13: the window's and the page's edits of the order runs below: the window's Preset menu
// to `other` (preview::edit, the call its menu, Prev and Next make), the page's value set and its corner edit, each a
// value apart from what the patch `preset` holds.
constexpr double kOrderSet = 0.8125, kOrderCorner = 0.6875;
const char* const kOrderKey = "voice.gravity";   // a continuous host parameter, its host form its v
void order_edits(Loaded& a, const preview_bridge_ext* bridge, long long& seq, int other) {
  bridge->edit(a.plugin, 0xB00001, other);
  post(a.plugin, bridge, seq, set_body(kOrderKey, kOrderSet));
  post(a.plugin, bridge, seq, std::string("\"type\":\"corner\",\"index\":2,\"values\":{\"") + kOrderKey + "\":" + num17(kOrderCorner) + "}");
}
// ORDER OF ARRIVAL FOR EVERY WINDOW AND PAGE EDIT (ADR-418 r3, stage A review round 13, reviewer finding: a window Preset
// pick queued before a host state restore and drained after it replaced the whole restored document, FX included; only
// page preset loads were stamped). The chunk: `preset` saved as it plays. Then the window's Preset `other`, the page's
// value set and its corner edit (order_edits) arrive BEFORE the restore of that chunk (`after` false: the rule), with
// no block, flush or main-thread callback between, and the queue is then drained: by blocks (`how` Active), by an
// inactive flush (Flushed), or by the save alone (Saved: a host that saves with neither, the VST3's inactive case).
// The save after it must be the chunk BYTE FOR BYTE: every edit lost to the restore. `after` true is the run's control:
// the same edits arriving AFTER the restore win (the plug-in names `other`) and the save reads apart from the chunk, so
// the comparison sees them. 1: so; 0: not; -1: no run. The edit-beats-restore plant (the drain's check removed) must
// read 0 in the rule.
// Stage A review round 14 (reviewer finding: the control checked only the window's Preset and that the save moved, so
// it read green while the blocks' drain lost the page's value set and its corner edit to the pick's build): `after`
// now also requires the save to hold the set and the corner edit and a fresh instance given it to read the set (each
// KEPT), and `save` hands the save back so the caller holds the three drains' after-saves byte for byte against each
// other. The edits-before-swap plant (the drain applies the set and the corner to the engine the pick's swap replaces,
// as before this round) must read 0 in the blocks' control.
enum class Drain { Active, Flushed, Saved };
int edit_restore_order_run(const char* path, int preset, int other, Drain how, bool after, std::string* save = nullptr) {
  Loaded a;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  if (!bridge || preset == other) {
    close_instance(a);
    return -1;
  }
  long long seq = 0;
  fresh(a, preset);
  std::string chunk;
  if (!save_to(a, chunk)) {
    close_instance(a);
    return -1;
  }
  if (how != Drain::Active) {
    a.plugin->stop_processing(a.plugin);
    a.plugin->deactivate(a.plugin);
    main_if_asked(a);
  }
  callback_requested = false;
  bool restored = false;
  if (after) {
    restored = state_only(a, chunk);
    order_edits(a, bridge, seq, other);
  } else {
    order_edits(a, bridge, seq, other);
    restored = state_only(a, chunk);
  }
  if (how == Drain::Active) {
    for (int i = 0; i < 3; ++i) {
      blocks_of(a.plugin, 1, 64);
      main_if_asked(a);
      blocks_of(a.plugin, 2, 256);
      (void)bridge->frame(a.plugin);
      main_if_asked(a);
    }
  } else if (how == Drain::Flushed) {
    Events none;
    inactive_flush(a, none);
    (void)bridge->frame(a.plugin);
    main_if_asked(a);
  }
  std::string got;
  const bool saved = save_to(a, got);
  const char* drain = how == Drain::Active ? "blocks" : how == Drain::Flushed ? "an inactive flush" : "the save alone";
  std::printf("     window and page edits %s a restore, drained by %s, on %s: the save as the chunk %d (%d lines apart; \"%s\" against \"%s\"), the plug-in names %s\n",
              after ? "after" : "before", drain, path, saved && got == chunk, saved ? lines_apart(got, chunk) : -1, head_of(got).c_str(), head_of(chunk).c_str(),
              kBank[preset_of(a)].name);
  const bool ran = restored && saved;
  const clap_id key = horde::find_param(kOrderKey)->id;
  const bool corner_kept = has(got, "\nmorph corner 2 " + std::to_string(key) + " " + num17(kOrderCorner) + "\n");
  double reopened = NAN;
  if (after && saved) {
    Loaded c;
    if (c.open(path) && load_from(c, got)) (void)c.params->get_value(c.plugin, key, &reopened);
    close_instance(c);
    std::printf("       after the restore, the edits in that save: the window's Preset %s, the page's %s %.17g reopened (set %.17g), its corner edit %s\n",
                kBank[preset_of(a)].name, kOrderKey, reopened, kOrderSet, corner_kept ? "KEPT" : "LOST");
  }
  const bool ok = after ? got != chunk && preset_of(a) == other && reopened == kOrderSet && corner_kept : got == chunk && preset_of(a) == preset;
  if (save) *save = got;
  if (how == Drain::Active) close_instance(a);
  else close_inactive(a);
  if (!ran) return -1;
  return ok ? 1 : 0;
}

// EDITS AFTER A PAGE RELOAD LAND ON ITS PATCH (ADR-418 r3, stage A review round 15, reviewer finding: the reload half
// of load_on_its_way had no test that failed without it). While active the page reloads the preset playing, then sends
// its value set and its corner edit, and one block drains all three. A reload changes no preset, so only the count of
// reloads drained (Plugin::reloads_drained against the live slot's) tells the drain a build is on its way; that build
// loads the preset over the shadow (keeps_shadow: a reload is due), so the two edits must wait for its swap. After
// main-thread callbacks, blocks and frames, the save must hold the set and the corner edit, and a fresh instance given
// it must read the set (each KEPT). The reload-passes-drain plant (load_on_its_way without its reload half) must read
// 0. The CLAP smoke is this run's level: the drain is format-neutral (the AU and VST3 reach the same queue through
// clap-wrapper), and the reload is a page message no host format carries. 1: so; 0: not; -1: no run.
int reload_then_edits_run(const char* path, int preset) {
  Loaded a;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  if (!bridge) {
    close_instance(a);
    return -1;
  }
  long long seq = 0;
  fresh(a, preset);
  callback_requested = false;
  page_preset(a, bridge, seq, preset);
  post(a.plugin, bridge, seq, set_body(kOrderKey, kOrderSet));
  post(a.plugin, bridge, seq, std::string("\"type\":\"corner\",\"index\":2,\"values\":{\"") + kOrderKey + "\":" + num17(kOrderCorner) + "}");
  blocks_of(a.plugin, 1, 64);   // the one block that drains the reload and, under the plant, both edits after it
  for (int i = 0; i < 3; ++i) {
    main_if_asked(a);
    blocks_of(a.plugin, 2, 256);
    (void)bridge->frame(a.plugin);
  }
  main_if_asked(a);
  std::string got;
  const bool saved = save_to(a, got);
  const clap_id key = horde::find_param(kOrderKey)->id;
  const bool corner_kept = has(got, "\nmorph corner 2 " + std::to_string(key) + " " + num17(kOrderCorner) + "\n");
  double reopened = NAN;
  if (saved) {
    Loaded c;
    if (c.open(path) && load_from(c, got)) (void)c.params->get_value(c.plugin, key, &reopened);
    close_instance(c);
  }
  std::printf("     the page's reload of %s, then its value set and corner edit, drained by one block, on %s: the save names %s, reopened %s %.17g (set %.17g), its corner edit %s\n",
              kBank[preset].name, path, kBank[preset_of(a)].name, kOrderKey, reopened, kOrderSet, corner_kept ? "KEPT" : "LOST");
  const bool same = preset_of(a) == preset;
  close_instance(a);
  if (!saved) return -1;
  return same && reopened == kOrderSet && corner_kept ? 1 : 0;
}

// THE SAVE HOLDS WHAT THE PLUG-IN HAS BEEN SENT (ADR-418 r2, stage A review round 13). Inactive (the host deactivated
// it), the window's Preset `other` and the page's value set arrive and nothing drains them: no block, no flush (a VST3
// host's inactive instance gets no idle). The save must be byte for byte the save of the same instance after an
// inactive flush applied them (`b`, the reference: a host that flushes), the host must be asked to read the values
// again inside the save (no output event reaches it from there), and a fresh instance given that save reads `other`
// and the page's value (each KEPT). The save-no-drain plant must read 0. 1: so; 0: not; -1: no run.
int inactive_save_edits_run(const char* path, int preset, int other) {
  Loaded a, b, c;
  offer_host_params = true;
  const preview_bridge_ext* ba = a.open(path) ? bridge_of(a) : nullptr;
  offer_host_params = false;
  const preview_bridge_ext* bb = b.open(path) ? bridge_of(b) : nullptr;
  if (!ba || !bb || !c.open(path) || preset == other) {
    close_instance(a);
    close_instance(b);
    close_instance(c);
    return -1;
  }
  long long sa = 0, sb = 0;
  fresh(a, preset);
  fresh(b, preset);
  for (Loaded* l : {&a, &b}) {
    l->plugin->stop_processing(l->plugin);
    l->plugin->deactivate(l->plugin);
    main_if_asked(*l);
  }
  callback_requested = false;
  ba->edit(a.plugin, 0xB00001, other);
  post(a.plugin, ba, sa, set_body(kOrderKey, kOrderSet));
  bb->edit(b.plugin, 0xB00001, other);
  post(b.plugin, bb, sb, set_body(kOrderKey, kOrderSet));
  Events none;
  inactive_flush(b, none);
  main_if_asked(b);
  const int rescans = value_rescans;
  std::string unflushed, flushed;
  const bool saves = save_to(a, unflushed) && save_to(b, flushed);
  const int asked = value_rescans - rescans;
  const clap_id key = horde::find_param(kOrderKey)->id;
  double set = NAN;
  const bool reopened = saves && load_from(c, unflushed) && c.params->get_value(c.plugin, key, &set);
  const bool kept = reopened && preset_of(c) == other && set == kOrderSet;
  std::printf("     an inactive save with the window's Preset and the page's value queued on %s: as the flushed save %d (%d lines apart; \"%s\" against \"%s\"), the host asked to rescan %d time(s) inside it, reopened: Preset %s, %s %.17g (set %.17g)\n",
              path, saves && unflushed == flushed, saves ? lines_apart(unflushed, flushed) : -1, head_of(unflushed).c_str(), head_of(flushed).c_str(), asked,
              reopened ? kBank[preset_of(c)].name : "-", kOrderKey, set, kOrderSet);
  close_inactive(a);
  close_inactive(b);
  close_instance(c);
  if (!saves || !reopened) return -1;
  return unflushed == flushed && asked > 0 && kept ? 1 : 0;
}

// THE PAGE SEES WHAT A RESTORE KEPT (stage A review round 14, reviewer finding: a page edit a restore arrived after is
// dropped at its drain, ADR-418 r3, but the page kept showing it: the frame between the restore and the drain carried
// the restored value under an ack below the edit's seq, which the page skips as stale, and no later frame said it
// again). After the chunk is saved, a first value set and corner edit are drained and heard; then the page's value set
// and its corner edit are posted, a host state restore of the chunk follows (`restore` false: none, the control), a
// frame runs before the drain (with the restore it must carry the restored value under the stale ack), then the drain
// (blocks, or an inactive flush), then frames. The page is emulated as device.js reads frames: it takes a row's value, and a
// corner's, only from a frame whose ack reaches its own send of it (sentSeq, cornerSeq). What it shows at the end must
// be what the plug-in holds: the chunk's value and corner with the restore, its own edits without. The
// restore-no-resync plant (no resend after the restore) must read 0. 1: so; 0: not; -1: no run.
// A row's v in a snapshot's `params` member alone (param_in reads on into `morph`), or NaN.
double param_only(const std::string& frame, const char* key) {
  const std::size_t at = frame.find("\"params\":{");
  if (at == std::string::npos) return NAN;
  const std::size_t end = frame.find('}', at), k = frame.find(std::string("\"") + key + "\":", at);
  return k == std::string::npos || k > end ? NAN : std::strtod(frame.c_str() + k + std::strlen(key) + 3, nullptr);
}
int restore_resync_run(const char* path, int preset, Drain how, bool restore) {
  Loaded a;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  if (!bridge) {
    close_instance(a);
    return -1;
  }
  long long seq = 0;
  fresh(a, preset);
  post(a.plugin, bridge, seq, "\"type\":\"want\",\"osc\":[],\"members\":false,\"morph\":true");
  blocks_of(a.plugin, 2, 256);
  const std::string first = bridge->frame(a.plugin);   // the page's session settled: every row and corner sent once
  const clap_id key = horde::find_param(kOrderKey)->id;
  const double chunk_corner = number_after(corner_in(morph_of(first), 2), kOrderKey);
  double chunk_v = NAN;
  std::string chunk;
  if (!save_to(a, chunk) || !a.params->get_value(a.plugin, key, &chunk_v) || std::isnan(chunk_corner)) {
    close_instance(a);
    return -1;
  }
  // A first set and corner edit, drained and heard by the page, so the shadow it was last sent differs from the chunk's
  // and the frame between the restore and the drain carries the restored value under an ack below the next edits' (the
  // reviewer's sequence; `stale_seen` says that frame did).
  constexpr double kOrderEarlier = 0.25;
  post(a.plugin, bridge, seq, set_body(kOrderKey, kOrderEarlier));
  post(a.plugin, bridge, seq, std::string("\"type\":\"corner\",\"index\":2,\"values\":{\"") + kOrderKey + "\":" + num17(kOrderEarlier) + "}");
  blocks_of(a.plugin, 2, 256);
  (void)bridge->frame(a.plugin);
  if (how != Drain::Active) {
    a.plugin->stop_processing(a.plugin);
    a.plugin->deactivate(a.plugin);
    main_if_asked(a);
  }
  double page_v = kOrderSet, page_c = kOrderCorner;
  bool stale_seen = false;
  post(a.plugin, bridge, seq, set_body(kOrderKey, kOrderSet));
  const long long set_seq = seq;
  post(a.plugin, bridge, seq, std::string("\"type\":\"corner\",\"index\":2,\"values\":{\"") + kOrderKey + "\":" + num17(kOrderCorner) + "}");
  const long long corner_seq = seq;
  const auto read = [&]() {   // device.js's onSnapshot and adoptMorph, for these two
    const std::string f = bridge->frame(a.plugin);
    const long long ack = ack_of(f);
    const double v = param_only(f, kOrderKey), c = number_after(corner_in(morph_of(f), 2), kOrderKey);
    if (!std::isnan(v) && ack >= set_seq) page_v = v;
    if (!std::isnan(c) && ack >= corner_seq) page_c = c;
    return !std::isnan(v) && ack < set_seq;
  };
  const bool restored = !restore || state_only(a, chunk);
  stale_seen = read();   // a frame between the restore and the drain
  if (how == Drain::Active) {
    for (int i = 0; i < 3; ++i) {
      blocks_of(a.plugin, 1, 64);
      main_if_asked(a);
      blocks_of(a.plugin, 2, 256);
      read();
      main_if_asked(a);
    }
  } else {
    Events none;
    inactive_flush(a, none);
    main_if_asked(a);
  }
  for (int i = 0; i < 2; ++i) read();
  double held = NAN;
  std::string now;
  const bool saved = a.params->get_value(a.plugin, key, &held) && save_to(a, now);
  // Corner C as the save holds it: its line, or, with none, the preset's own, which the chunk's frame showed.
  const std::string line = "\nmorph corner 2 " + std::to_string(key) + " ";
  const std::size_t at = saved ? now.find(line) : std::string::npos;
  const double held_c = !saved ? NAN : at == std::string::npos ? chunk_corner : std::strtod(now.c_str() + at + line.size(), nullptr);
  const double want_v = restore ? chunk_v : kOrderSet, want_c = restore ? chunk_corner : kOrderCorner;
  std::printf("     the page's value set and corner edit, %s, drained by %s, on %s: the frame before the drain carried the restored value under a stale ack %d; the page shows %s %.17g and corner C %.17g; the plug-in holds %.17g and %.17g (want %.17g and %.17g)\n",
              restore ? "then a host state restore" : "no restore (the control)", how == Drain::Active ? "blocks" : "an inactive flush", path, stale_seen, kOrderKey,
              page_v, page_c, held, held_c, want_v, want_c);
  if (how == Drain::Active) close_instance(a);
  else close_inactive(a);
  if (!restored || !saved || (restore && !stale_seen)) return -1;   // not the sequence this run is for
  return page_v == held && page_c == held_c && held == want_v && held_c == want_c ? 1 : 0;
}

// A save racing an audio-thread Preset change (S2 round 9, reviewer finding: the save read the wanted preset once for
// the chunk's index and again for its FX, and the count a third time). On preview-testfx, whose Smoke pad carries
// FX: `dry` built and playing, then a save whose seam (preview_bridge_ext::save_seam, right after the save's one read of
// the preset and the count) runs an audio block that changes Preset to `wet`. That change is later than the save: the
// chunk names `dry` and carries its dry FX, no slot on. 1: so; 0: not; -1: no run (the seam never ran).
int save_race_run(const char* path, int dry, int wet) {
  Loaded a;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  if (!bridge || dry < 0 || wet < 0 || dry == wet) {
    close_instance(a);
    return -1;
  }
  long long seq = 0;
  const RackHello h = rack_hello(a, bridge, seq);
  fresh(a, dry);
  blocks_of(a.plugin, 1, 64);
  struct Race {
    const clap_plugin_t* plugin;
    int wet, calls = 0;
  } race{a.plugin, wet};
  bridge->save_seam(a.plugin, [](void* ctx) {
    auto* x = static_cast<Race*>(ctx);
    if (x->calls++) return;
    Events b;
    b.param(0xB00001, x->wet);
    float bl[64], br[64];
    process(x->plugin, b, bl, br, 64);   // the change, between the save's read and its FX
  }, &race);
  std::string chunk;
  const bool saved = save_to(a, chunk);
  bridge->save_seam(a.plugin, nullptr, nullptr);
  main_if_asked(a);
  bool ok = !h.slots.empty() && saved && lines_of(chunk, "preset ") == "preset " + std::to_string(chunk_of_preset(dry)) + "\n";
  for (const SlotDesc& sd : h.slots)
    for (int c = 0; c < 4; ++c) ok = ok && !has(chunk, "\nfx.on " + std::to_string(sd.n) + " " + std::to_string(c) + " 1\n");
  // Its own control, in the run: the change in the seam did land, so the chunk is not simply a save with no change.
  blocks_of(a.plugin, 2, 256);
  main_if_asked(a);
  blocks_of(a.plugin, 2, 256);
  ok = ok && preset_of(a) == wet;
  const int calls = race.calls;
  close_instance(a);
  return calls == 0 ? -1 : ok ? 1 : 0;
}

// The page's reload of the preset playing, received while active and drained only after a deactivation (S2 round 9,
// reviewer finding: the reload marked itself at its arrival, so the deactivation loaded it and the inactive flush that
// drained it loaded it again, contradicting "loaded once"). It is loaded once, at its drain: counted as the host's
// rescans of the values (the instance offered the host's params extension, a main-thread callback after each step),
// none for the deactivation and one for the flush that drains it, and the rack holds the dry patch with the first slot
// on, which the host switched on in that flush after the drain. 1: so; 0: not; -1: no run.
int reload_deactivate_run(const char* path, int preset) {
  Loaded a;
  offer_host_params = true;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  offer_host_params = false;
  if (!bridge) {
    close_instance(a);
    return -1;
  }
  long long seq = 0;
  const RackHello h = rack_hello(a, bridge, seq);
  const std::vector<std::pair<clap_id, double>> fixture = s2_fixture(h);
  fresh(a, preset);
  set_hosts(a, fixture);
  std::string with_fx;
  if (h.slots.empty() || !save_to(a, with_fx)) {
    close_instance(a);
    return -1;
  }
  a.plugin->on_main_thread(a.plugin);   // a rescan the last swap left pending is taken now, so the counts are the load's
  callback_requested = false;
  page_preset(a, bridge, seq, preset);
  a.plugin->stop_processing(a.plugin);
  a.plugin->deactivate(a.plugin);
  value_rescans = 0;
  a.plugin->on_main_thread(a.plugin);
  const int at_deactivation = value_rescans;
  Events e;
  e.param(h.slots[0].on.id, 1);
  inactive_flush(a, e);   // drains the reload, then the host's set
  (void)bridge->frame(a.plugin);
  callback_requested = false;
  a.plugin->on_main_thread(a.plugin);
  const int at_drain = value_rescans - at_deactivation;
  const RackAfter x = rack_after(a, h, fixture, with_fx, {0});
  const bool ok = at_deactivation == 0 && at_drain == 1 && x.read && x.switches && x.keys_default && x.devices_kept && preset_of(a) == preset;
  a.plugin->activate(a.plugin, 44100, 1, 512);
  a.plugin->start_processing(a.plugin);
  close_instance(a);
  return ok ? 1 : 0;
}

// THE HOST READS THE RESTORED VALUES WHEN state_load RETURNS (ADR-418 stage A review round 4, the lead's reading of r5).
// A wrapped host (clap-wrapper's VST3, and its AU) caches the values it shows and refreshes that cache only inside the
// host params rescan; pluginval read the wrapped VST3's values right after setState and found the values it had set
// before the restore. So: the S2 fixture over `preset`, saved (X), then every host parameter but Preset set off X's
// value (a span's quarter away, or another step), and X state-loaded with no block and no main-thread callback after
// it. Before state_load returns the host must have seen a rescan of the values, reading inside that rescan every host
// parameter as it read when X was saved (AtRescan: what a wrapper's cache takes), and so after it; after the load's build (blocks and the main thread, activated again first when inactive)
// they still must. `active` false: the host deactivates, sets the other values in an inactive flush, then restores.
// A refused chunk loaded first must ask no rescan. Counted on the host's params extension (offer_host_params).
struct RestoreRescan {
  bool ran = false, refused_quiet = false;
  int rescans = -1, values = 0, apart_set = 0, apart_at_rescan = -1, apart_loaded = 0, apart_built = 0;
};
std::vector<std::pair<clap_id, double>> host_values(Loaded& a) {
  std::vector<std::pair<clap_id, double>> out;
  for (std::uint32_t i = 0; i < a.params->count(a.plugin); ++i) {
    clap_param_info_t info{};
    double v = NAN;
    if (a.params->get_info(a.plugin, i, &info) && a.params->get_value(a.plugin, info.id, &v)) out.emplace_back(info.id, v);
  }
  return out;
}
namespace {   // the one declared at the host's params extension above, which reads it inside a rescan
int values_apart(Loaded& a, const std::vector<std::pair<clap_id, double>>& want) {
  int apart = 0;
  for (const auto& [id, v] : want) {
    double now = NAN;
    apart += !(a.params->get_value(a.plugin, id, &now) && now == v);
  }
  return apart;
}
}  // namespace
RestoreRescan restore_rescan_run(const char* path, int preset, bool active, double rate) {
  RestoreRescan out;
  Loaded a;
  offer_host_params = true;
  const bool opened = a.open(path, false);
  offer_host_params = false;
  const preview_bridge_ext* bridge =
      opened && a.plugin->activate(a.plugin, rate, 1, 512) && a.plugin->start_processing(a.plugin) ? bridge_of(a) : nullptr;
  if (!bridge) {
    if (a.plugin) a.plugin->destroy(a.plugin);
    return out;
  }
  long long seq = 0;
  const RackHello h = rack_hello(a, bridge, seq);
  fresh(a, preset);
  set_hosts(a, s2_fixture(h));
  main_if_asked(a);
  std::string chunk;
  const bool saved = save_to(a, chunk);
  const std::vector<std::pair<clap_id, double>> at_save = host_values(a);
  // Every host value moved off the saved one, Preset alone kept: the restore names the same preset, so a stale cache
  // and a restored one differ on every other parameter.
  std::vector<std::pair<clap_id, double>> other;
  for (std::uint32_t i = 0; i < a.params->count(a.plugin); ++i) {
    clap_param_info_t info{};
    double v = NAN;
    if (!a.params->get_info(a.plugin, i, &info) || info.id == 0xB00001 || !a.params->get_value(a.plugin, info.id, &v)) continue;
    const double span = info.max_value - info.min_value;
    if (info.flags & CLAP_PARAM_IS_STEPPED) other.emplace_back(info.id, v == info.min_value ? info.min_value + 1 : info.min_value);
    else other.emplace_back(info.id, v < info.min_value + span / 2 ? v + span / 4 : v - span / 4);
  }
  if (active) {
    set_hosts(a, other);
  } else {
    a.plugin->stop_processing(a.plugin);
    a.plugin->deactivate(a.plugin);
    Events e;
    for (const auto& [id, v] : other) e.param(id, v);
    inactive_flush(a, e);
  }
  main_if_asked(a);   // every callback the set asked for is taken, so the host's view is the set values before the restore
  out.values = int(at_save.size());
  out.apart_set = values_apart(a, at_save);   // the control: with the values set and no load, the comparison reads them
  value_rescans = 0;
  callback_requested = false;
  out.refused_quiet = !state_only(a, "not a horde state\n") && value_rescans == 0;
  value_rescans = 0;
  at_rescan = AtRescan{&a, &at_save, -1};
  const bool loaded = state_only(a, chunk);
  out.rescans = value_rescans;   // read before any block or main-thread callback: only state_load itself could ask
  out.apart_at_rescan = at_rescan.apart;
  at_rescan = AtRescan{};
  out.apart_loaded = values_apart(a, at_save);
  if (!active) a.plugin->activate(a.plugin, rate, 1, 512), a.plugin->start_processing(a.plugin);
  blocks_of(a.plugin, 1, 64);
  main_if_asked(a);
  blocks_of(a.plugin, 2, 256);
  main_if_asked(a);
  out.apart_built = values_apart(a, at_save);
  out.ran = saved && loaded && !h.slots.empty() && out.values > 0 && int(other.size()) == out.values - 1;
  close_instance(a);
  return out;
}

// The page's reload of the preset a host state restore has just named, received after the restore and before the
// restore's build (S2 round 9, a reviewer's hypothesis: nobody loads it). It arrived after the restore, so it wins
// (ADR-417 r3): the preset's own patch, its dry FX with the chunk's Device keys kept, and its own engine values, not the
// chunk's (the chunk also moves one engine row, osc1.detune, off the preset's value). Active: an audio block drains
// it, then the main thread builds and a block swaps. DrainedThenDeactivate: a block drains it and the host deactivates
// before any main-thread callback (the reviewer's case), then activates again. Deactivated: the host deactivates
// first, an inactive flush drains it, then it activates again. The page's frame completes the load in each.
// 1: so; 0: not; -1: no run.
enum class AfterRestore { Active, DrainedThenDeactivate, Deactivated };
int reload_after_restore_run(const char* path, int preset, AfterRestore mode) {
  Loaded a, ref;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  const horde::ParamInfo* detune = horde::find_param("osc1.detune");
  if (!bridge || !detune || !ref.open(path)) {
    close_instance(a);
    close_instance(ref);
    return -1;
  }
  long long seq = 0;
  const RackHello h = rack_hello(a, bridge, seq);
  const std::vector<std::pair<clap_id, double>> fixture = s2_fixture(h);
  fresh(a, preset);
  set_hosts(a, fixture);
  const double own = bridge->engine_v(a.plugin, detune->id);
  set_hosts(a, {{detune->id, own == 0.75 ? 0.25 : 0.75}});   // off the preset's own value (no threshold: a value, not a tolerance)
  std::string with_fx;
  if (h.slots.empty() || !save_to(a, with_fx) || !has(with_fx, "\nfx.on ")) {
    close_instance(a);
    close_instance(ref);
    return -1;
  }
  callback_requested = false;
  bool ok = state_only(a, with_fx);
  if (mode == AfterRestore::Deactivated) {
    a.plugin->stop_processing(a.plugin);
    a.plugin->deactivate(a.plugin);
  }
  page_preset(a, bridge, seq, preset);
  const long long page_seq = seq;
  std::string frame;
  if (mode == AfterRestore::Active) {
    for (int i = 0; i < 3; ++i) {
      blocks_of(a.plugin, 1, 64);
      main_if_asked(a);
      blocks_of(a.plugin, 2, 256);
      frame = bridge->frame(a.plugin);
      main_if_asked(a);
    }
  } else {
    if (mode == AfterRestore::DrainedThenDeactivate) {
      blocks_of(a.plugin, 1, 64);   // the drain, and no main-thread callback before the deactivation
      a.plugin->stop_processing(a.plugin);
      a.plugin->deactivate(a.plugin);
    } else {
      Events none;
      inactive_flush(a, none);
    }
    frame = bridge->frame(a.plugin);
    callback_requested = false;
    a.plugin->on_main_thread(a.plugin);
    ok = ok && a.plugin->activate(a.plugin, 44100, 1, 512) && a.plugin->start_processing(a.plugin);
    for (int i = 0; i < 2; ++i) {
      blocks_of(a.plugin, 2, 256);
      main_if_asked(a);
    }
  }
  fresh(ref, preset);
  blocks_of(ref.plugin, 1, 64);
  const RackAfter x = rack_after(a, h, fixture, with_fx);
  ok = ok && ack_of(frame) >= page_seq && preset_of(a) == preset && x.switches && x.keys_default && x.devices_kept && same_engine(a, ref);
  close_instance(a);
  close_instance(ref);
  return ok ? 1 : 0;
}
// The bank's fx text, staged and adopted (S2 round 3): preview-testfx's one entry with FX (CMakeLists, test_bank_fx.inc:
// every default module's slot on at its defaults). A preset change to it from a dry entry turns every slot on, keys at
// their defaults, the save carries every slot on, and it plays otherwise than the build with no rack module; a change
// back to a dry entry turns them off again.
struct BankFxRun { bool ran = false, on = false, keys_default = false, saved_on = false, heard = false, dry_after = false, on_at_load = false; };
BankFxRun bank_fx_run(const char* path, const char* norack, int entry, int dry_entry) {
  BankFxRun out;
  Loaded a, ref;
  const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
  if (!bridge || entry < 0 || dry_entry < 0 || !norack || !ref.open(norack)) {
    close_instance(a);
    close_instance(ref);
    return out;
  }
  long long seq = 0;
  const RackHello h = rack_hello(a, bridge, seq);
  out.ran = !h.slots.empty();
  fresh(a, dry_entry);
  fresh(a, entry);
  blocks_of(a.plugin, 1, 64);   // the swap, and with it the entry's FX
  const std::vector<std::pair<clap_id, double>> none;
  const RackAfter x = rack_after(a, h, none, "", [&] {
    std::vector<int> all;
    for (std::size_t i = 0; i < h.slots.size(); ++i) all.push_back(int(i));
    return all;
  }());
  out.on = x.switches;   // every slot named on: every switch reads on
  out.keys_default = x.keys_default;
  std::string saved;
  out.saved_on = save_to(a, saved);
  for (const SlotDesc& sd : h.slots) out.saved_on = out.saved_on && has(saved, "\nfx.on " + std::to_string(sd.n) + " 0 1\n");
  const std::vector<float> wet = play(a, entry, {128}), dry = play(ref, entry, {128});
  out.heard = peak(wet) > 0 && wet != dry;
  // Every slot on again after fresh's intermediate preset (S2 round 4), which loads a dry patch of its own: so the dry
  // entry's own load is what turns them off.
  std::vector<std::pair<clap_id, double>> all_on;
  for (const SlotDesc& sd : h.slots) all_on.emplace_back(sd.on.id, 1);
  at_load = AtLoad{&all_on, a.plugin};
  fresh(a, dry_entry, &all_on);
  out.on_at_load = at_load.loads == 1 && at_load.missed == 0;   // the slots still on when the dry entry loads (AtLoad)
  at_load = AtLoad{};
  blocks_of(a.plugin, 1, 64);
  out.dry_after = out.ran;
  for (const SlotDesc& sd : h.slots) {
    double v = -1;
    out.dry_after = out.dry_after && a.params->get_value(a.plugin, sd.on.id, &v) && v == 0;
  }
  close_instance(a);
  close_instance(ref);
  return out;
}
struct S2Plants { const char* keeps; const char* stale; const char* shadow_wins; const char* no_rescan; const char* drops_device; const char* testfx; const char* fx_dropped;
                  const char* deactivate_drops_fx; const char* inactive_flush_keeps; const char* save_reads_rack; const char* late_dropped; const char* late_any;
                  // S2 round 7
                  const char* replay_outside; const char* resend_counts; const char* reload_no_count; const char* save_ignores_due; const char* deactivate_leaves_due;
                  // S2 round 8
                  const char* page_loads_twice; const char* first_activation_loads; const char* forget_own_count;
                  // S2 round 9 (ADR-417 r3, r4)
                  const char* page_load_beats_restore; const char* testfx_default; const char* first_flush_unloaded; const char* late_unindexed;
                  const char* save_reads_twice; const char* reload_at_arrival; const char* reload_keeps_restore;
                  // S2 round 10
                  const char* page_load_no_wait; const char* page_load_tells_host;
                  // S2 round 12
                  const char* first_flush_reloads;
                  // S2 round 13
                  const char* first_flush_empty_loads;
                  // ADR-418 stage A (H1, H2)
                  const char* reactivation_resets; const char* inactive_load_no_morph;
                  // ADR-418 stage A review round 2
                  const char* reactivation_resets_texts;
                  // ADR-418 stage A review round 4
                  const char* restore_no_rescan;
                  // ADR-418 stage A review round 13
                  const char* edit_beats_restore; const char* save_no_drain;
                  // ADR-418 stage A review round 14
                  const char* edits_before_swap; const char* restore_no_resync;
                  // ADR-418 stage A review round 15
                  const char* reload_passes_drain; };
void preset_load_checks(const char* clap, const char* norack, const S2Plants& plants) {
  const char* keeps = plants.keeps;
  const char* stale = plants.stale;
  const int preset = find_preset("Smoke lead"), other = find_preset("Smoke pad") >= 0 ? find_preset("Smoke pad") : 0;
  struct Run {
    bool ran = false, fixture_took = false, switches_off = false, keys_default = false, devices_kept = false, chunk_dry = false, devices_saved = false;
    bool restored = false, restored_plays = false, restore_heard = false, bank_dry = false;
    int devices = 0, identical = 0, loud = 0, first_bad = -1, presets = 0;
    std::string by, restored_by;   // where the first of them parts, and the restored chord, for a red line
    int demo = -1;   // the plant's few: one sounding demo, loaded over the fixture too (S2 round 4), and whether it matched
    bool demo_same = false;
    int at_loads = 0, at_missed = 0;   // fresh's read-back of the fixture at each entry's load (S2 round 5; AtLoad)
    bool probe_missed = false;         // its control: a preset change with no after_first finds the rack dry
  };
  // `bank`: how many bank entries the dry-load comparison plays (every one for the clean build; a few for the plant).
  const auto run = [&](const char* path, int bank) {
    Run out;
    Loaded a, ref, clean;
    a.hold_fx = false;
    const preview_bridge_ext* bridge = a.open(path) ? bridge_of(a) : nullptr;
    if (!bridge || !norack || !ref.open(norack) || !clean.open(clap)) {
      close_instance(a);
      close_instance(ref);
      close_instance(clean);
      return out;
    }
    long long seq = 0;
    const RackHello h = rack_hello(a, bridge, seq);
    const std::vector<std::pair<clap_id, double>> fixture = s2_fixture(h);
    const auto reads = [&](Loaded& l, clap_id id) {
      double v = NAN;
      l.params->get_value(l.plugin, id, &v);
      return v;
    };
    out.ran = !h.slots.empty();
    // The fixture, then a chunk of it (FX on), then a preset change.
    fresh(a, preset);
    set_hosts(a, fixture);
    out.fixture_took = out.ran;
    for (const auto& [id, v] : fixture) out.fixture_took = out.fixture_took && reads(a, id) == v;
    std::string with_fx;
    save_to(a, with_fx);
    at_load = AtLoad{&fixture, a.plugin};
    fresh(a, other, &fixture);   // the fixture again after fresh's intermediate preset, so `other`'s own load replaces it
    out.at_loads = at_load.loads, out.at_missed = at_load.missed;
    at_load = AtLoad{};
    blocks_of(a.plugin, 1, 64);   // the block that takes the new preset's engine, and with it its FX
    out.switches_off = out.keys_default = out.devices_kept = out.ran;
    for (const SlotDesc& s : h.slots) {
      out.switches_off = out.switches_off && reads(a, s.on.id) == 0;
      for (const SlotKey& k : s.keys) {
        double want = host_form(k, k.def);
        if (k.cls == "device") {
          ++out.devices;
          for (const auto& [id, v] : fixture)
            if (id == k.id) want = v;
          out.devices_kept = out.devices_kept && reads(a, k.id) == want;
        } else {
          out.keys_default = out.keys_default && reads(a, k.id) == want;
        }
      }
    }
    // A save now carries the new patch's FX: dry, every switch off and no key off its default but a Device key's.
    std::string after;
    out.chunk_dry = save_to(a, after) && !has(after, "\nfx.key ");
    for (const SlotDesc& s : h.slots)
      for (int c = 0; c < 4; ++c) out.chunk_dry = out.chunk_dry && !has(after, "\nfx.on " + std::to_string(s.n) + " " + std::to_string(c) + " 1\n");
    // ... and the Device keys it kept reach that save: its device lines are the chunk's before the change.
    out.devices_saved = !lines_of(with_fx, "fx.device ").empty() && lines_of(after, "fx.device ") == lines_of(with_fx, "fx.device ");
    // Back to the chunk with FX: every value as saved, and it plays what a fresh instance loading it plays.
    out.restored = load_from(a, with_fx);
    for (const auto& [id, v] : fixture) out.restored = out.restored && reads(a, id) == v;
    const std::vector<float> back = chord_here(a);
    Loaded b, dry;
    const bool b_loaded = b.open(path) && load_from(b, with_fx), dry_loaded = dry.open(norack) && load_from(dry, with_fx);
    const std::vector<float> fresh_back = b_loaded ? chord_here(b) : std::vector<float>{}, dry_back = dry_loaded ? chord_here(dry) : std::vector<float>{};
    out.restored_plays = b_loaded && back == fresh_back;
    if (!out.restored_plays) out.restored_by = parted(back, fresh_back);
    out.restore_heard = dry_loaded && peak(back) > 0 && back != dry_back;
    close_instance(b);
    close_instance(dry);
    // What an entry loaded over the fixture must play: the build with no rack module, or for a test patch with FX of its
    // own the plug-in where it loads over a dry rack (the Device keys as the fixture has them, since a load keeps those).
    std::vector<std::pair<clap_id, double>> devices;
    for (const SlotDesc& s : h.slots)
      for (const SlotKey& k : s.keys)
        for (const auto& [id, v] : fixture)
          if (id == k.id && k.cls == "device") devices.emplace_back(id, v);
    set_hosts(clean, devices);
    const auto alone = [&](int i) { return play(wet(i) ? clean : ref, i, {128}); };
    // The whole bank: each entry loaded over the fixture plays that, bit for bit. The fixture is
    // set again after fresh's intermediate preset (S2 round 4): that change loads its own patch, dry, so without it
    // every entry but the first two loaded over a rack already dry.
    const auto t0 = std::chrono::steady_clock::now();
    at_load = AtLoad{&fixture, a.plugin};
    for (int i = 0; i < kBankSize && out.presets < bank; ++i) {
      set_hosts(a, fixture);
      const std::vector<float> x = play(a, i, {128}, &fixture), y = alone(i);
      if (peak(y) <= 0 && bank < kBankSize) continue;   // the plant's few: only entries that sound, so a difference can show
      ++out.presets;
      out.identical += x == y;
      out.loud += peak(y) > 0;
      if (x != y && out.first_bad < 0) out.first_bad = i, out.by = parted(x, y);
    }
    for (int i = kFirstDemo; i < kBankSize && bank < kBankSize && out.demo < 0; ++i) {   // the plant's few: a demo too
      const std::vector<float> x = play(a, i, {128}, &fixture), y = alone(i);
      if (peak(y) <= 0) continue;
      out.demo = i;
      out.demo_same = x == y;
    }
    out.at_loads += at_load.loads, out.at_missed += at_load.missed;
    // The read-back's control: the fixture set, then a preset change WITHOUT after_first. Its intermediate preset loads
    // dry, so the read-back at the entry's load must miss; if it held, it could not tell a wet rack from a dry one.
    set_hosts(a, fixture);
    at_load = AtLoad{&fixture, a.plugin};
    fresh(a, other);
    out.probe_missed = at_load.loads == 1 && at_load.missed == 1;
    at_load = AtLoad{};
    std::printf("     S2 %s: %d presets loaded over the fixture and played twice in %.0f s\n", path, out.presets,
                std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    out.bank_dry = out.presets > 0 && out.identical == out.presets;
    close_instance(a);
    close_instance(ref);
    close_instance(clean);
    return out;
  };
  const Run c = run(clap, kBankSize);
  check(restore_while_waiting(clap, preset, other) == 1,
        "S2: a state restore while a preset's engine waits for the audio thread keeps the chunk's FX: every switch and key as saved, and the next save writes them");
  if (stale) check(restore_while_waiting(stale, preset, other) == 0, "control: the build whose waiting preset's FX win over a state restore loses the chunk's FX there");
  else check(false, "the build whose waiting preset's FX win over a state restore was not given, so its control did not run");
  check(c.ran && c.fixture_took, "S2: the fixture lands (every slot on, every key a step from its default), so a load has something to replace");
  check(c.switches_off, "S2: a preset change turns every slot off: the preset carries no FX and loads dry (ADR-410 ruling 2)");
  check(c.keys_default, "S2: a preset change puts every key but the Device keys at its module's default (RS-6.15)");
  check(c.devices > 0 && c.devices_kept, "S2: every Device key (" + std::to_string(c.devices) + ") keeps its value across a preset change (RS-4.5)");
  check(c.chunk_dry, "S2: a save after the preset change carries the new patch's FX, dry: no switch on, no key off its default but a Device key's");
  check(c.devices_saved, "S2: ... and it carries every Device key the change kept, as the chunk before it did (its fx.device lines)");
  check(c.restored, "S2: a chunk with FX, a preset change, then the chunk again: every switch and key is back as saved");
  check(c.restored_plays, "S2: ... and it plays what a fresh instance loading that chunk plays, bit for bit" + c.restored_by);
  check(c.restore_heard, "control: the restored FX are heard (the build with no rack module, loading the same chunk, plays otherwise)");
  check(c.bank_dry, "S2: every bank entry (" + std::to_string(c.presets) + ") loaded over the fixture is bit-identical to the build with no rack module, or with FX of its own to itself over a dry rack" +
                        (c.first_bad >= 0 ? " (first difference: " + std::string(kBank[c.first_bad].name) + c.by + "; " + std::to_string(c.presets - c.identical) + " in all)" : ""));
  check(c.at_loads == c.presets + 1 && c.at_missed == 0,
        "S2: the fixture is on the rack when each of those entries, and the preset change above, loads (" + std::to_string(c.at_missed) + " of " +
            std::to_string(c.at_loads) + " found it gone), so their dry checks hear each entry's own load");
  check(c.probe_missed, "control: a preset change without the fixture set again after its intermediate preset finds the rack dry at the load, so the read-back can miss");
  check(c.loud >= kLoudPresetsThreshold, "control: most of them make sound, so identical is not the silence of two dead builds (" + std::to_string(c.loud) + ")");
  if (!keeps) {
    check(false, "the build whose preset change keeps the FX was not given, so the S2 controls did not run");
  } else {
    const Run k = run(keeps, 3);
    check(k.ran && k.fixture_took && !k.switches_off, "control: the build whose preset change keeps the FX (S1's) leaves the slots on");
    check(k.ran && !k.keys_default, "control: ... and its keys off their defaults");
    check(k.ran && !k.chunk_dry, "control: ... and its save after the change still carries the old patch's FX");
    check(k.ran && k.presets > 0 && !k.bank_dry, "control: ... and the bank loaded over the fixture is not the build with no rack module (" + std::to_string(k.identical) + " of " +
                                                     std::to_string(k.presets) + " identical)");
    check(k.ran && k.demo >= 0 && !k.demo_same, "control: ... and a demo loaded over the fixture is not either, so the bank check hears each demo's own load" +
                                                    (k.demo >= 0 ? " (" + std::string(kBank[k.demo].name) + ")" : std::string(" (no sounding demo)")));
  }
  // S2 round 3. The Device keys' control: the build whose patch load sets them too (the rack's load-drops-device plant).
  if (plants.drops_device) {
    const Run d = run(plants.drops_device, 0);
    check(d.ran && d.fixture_took && !d.devices_kept, "control: the build whose patch load sets the Device keys too loses them at a preset change");
    check(d.ran && !d.devices_saved, "control: ... and its save after the change carries none of them");
  } else {
    check(false, "the build whose patch load sets the Device keys was not given, so their controls did not run");
  }
  // A restore, then a preset change before the restored engine is built: the change loads its own patch.
  check(restore_then_preset(clap, preset, other) == 1,
        "S2: a preset chosen after a state restore, before its engine is built, loads as a patch: dry FX with the chunk's Device keys kept (and saved), and its own engine values");
  if (plants.shadow_wins) check(restore_then_preset(plants.shadow_wins, preset, other) == 0, "control: the build where the restore's shadow wins keeps the chunk's FX there");
  else check(false, "the build where the restore's shadow wins was not given, so its control did not run");
  // The inactive loads: the page's, the host's Preset change in a flush, and the window's (S2 round 6).
  for (const Via via : {Via::Page, Via::Host, Via::Window}) {
    const bool page = via == Via::Page;
    const std::string what = page ? "the page's preset load while inactive" : via == Via::Host ? "the host's Preset change while inactive"
                                                                                                : "the window's preset change while inactive (its own edit call, drained by a flush)";
    const InactiveRun r = inactive_load_run(clap, preset, other, via);
    check(r.ran && r.dry, "S2: " + what + " loads the patch: every slot off, every key but the Device keys at its default" +
                              (page ? "" : " (the switch the same flush sets after the change is on)"));
    check(r.ran && r.devices && r.saved, "S2: ... the Device keys kept and saved, and a save carries the dry FX");
    check(r.ran && r.rescanned, "S2: ... and the host is asked to rescan the values");
    check(r.ran && r.after_activation && r.engine, "S2: ... and the activation after it loads nothing over it, and the engine plays that preset's own values");
    if (keeps) {
      const InactiveRun k = inactive_load_run(keeps, preset, other, via);
      check(k.ran && !k.dry, "control: in the build whose preset change keeps the FX, " + what + " leaves the slots as they were");
    }
    if (plants.no_rescan) {
      const InactiveRun n = inactive_load_run(plants.no_rescan, preset, other, via);
      check(n.ran && n.dry && !n.rescanned, "control: in the build that never asks, " + what + " leaves the host unasked");
    } else {
      check(false, "the build whose inactive load asks no rescan was not given, so its control did not run");
    }
  }
  // Since S2 round 6 preview-plant-shadow-wins plants one fault (a preset chosen after a restore keeps the restore's
  // shadow); the inactive flush's load has a plant of its own, the control of the host's change and the window's.
  for (const Via via : {Via::Host, Via::Window}) {
    const std::string what = via == Via::Host ? "the host's Preset change while inactive" : "the window's preset change while inactive";
    if (plants.inactive_flush_keeps) {
      const InactiveRun w = inactive_load_run(plants.inactive_flush_keeps, preset, other, via);
      check(w.ran && !w.dry && !w.engine, "control: in the build where an inactive flush's preset change is no load, " + what + " keeps the old FX and the old engine values");
    } else {
      check(false, "the build where an inactive flush's preset change is no load was not given, so its control did not run");
    }
  }
  const int kept = reactivation_keeps(clap, preset);
  check(kept == 1, "S2: re-activating on the preset already built is no load: every switch and key stays as it was");
  // ADR-418 H1: a reactivation keeps every edit, the engine's and the morph's too, not only the rack's.
  // Stage A review round 2: the morph on between corners with its whole system (MorphOn), the frame's texts read in
  // every mode, and a host's other rate and buffer (48000 Hz at 128 frames: a rate change makes a host reactivate).
  struct Reactivation { Rework mode; double rate; std::uint32_t max; };
  for (const Reactivation r : {Reactivation{Rework::Live, 44100, 512}, Reactivation{Rework::Restored, 44100, 512}, Reactivation{Rework::MorphOn, 44100, 512},
                               Reactivation{Rework::Live, 48000, 128}, Reactivation{Rework::MorphOn, 48000, 128}}) {
    const std::string what = std::string(r.mode == Rework::Live ? "edits made on the built preset" : r.mode == Rework::Restored ? "a host restore of them, built"
                                                                                                  : "those edits with the morph on between corners (law, glide, waypoint, lock, mode)") +
                             (r.rate == 44100 ? "" : " at 48000 Hz and 128 frames");
    check(reactivation_keeps_edits_run(clap, preset, r.mode, r.rate, r.max) == 1,
          "S2: a deactivation and activation keeps " + what +
              " (a host set, a page set and a corner edit, over every slot on): the save after it is byte-identical to the one before, the chord renders as a never-activated instance restoring that save does, and the frame's corner and heard texts are as before");
    if (plants.reactivation_resets) {
      // Each leg on its own (stage A review round 3): the save and the render must each see the reset, in every mode.
      ReworkLegs legs;
      check(reactivation_keeps_edits_run(plants.reactivation_resets, preset, r.mode, r.rate, r.max, &legs) == 0,
            "control: the build whose reactivation loads the preset again (before ADR-418) resets " + what + " to the bank's");
      check(legs.save == 0, "control: on the build whose reactivation loads the preset again, the save after it differs from the save before (" + what + ")");
      check(legs.render == 0, "control: on the build whose reactivation loads the preset again, the chord after it is not the one a restore of the first save plays (" + what + ")");
    } else
      check(false, "the build whose reactivation loads the preset again was not given, so its control did not run");
  }
  // ADR-418 H1, the sound's texts (stage A review round 2): read in the frame and heard in the render, never the save.
  const int clockwork = find_preset("Smoke ratios");
  for (const Reactivation r : {Reactivation{Rework::Live, 44100, 512}, Reactivation{Rework::Live, 48000, 128}}) {
    const std::string at = r.rate == 44100 ? "" : " at 48000 Hz and 128 frames";
    check(clockwork >= 0 && reactivation_keeps_texts_run(clap, clockwork, r.rate, r.max) == 1,
          "S2: a deactivation and activation" + at +
              " with the morph off on a corner whose ratios text is not the preset's keeps the sound's texts: the frame's corner and heard texts are as before, and the chord is the one a restore of the save plays");
    for (const char* plant : {plants.reactivation_resets_texts, plants.reactivation_resets}) {
      const std::string which = plant == plants.reactivation_resets_texts ? "the build whose kept build gives the audible corner the preset's texts"
                                                                          : "the build whose reactivation loads the preset again";
      if (plant)
        check(clockwork >= 0 && reactivation_keeps_texts_run(plant, clockwork, r.rate, r.max) == 0, "control: " + which + at + " plays the preset's texts after the reactivation");
      else
        check(false, which + " was not given, so its control did not run");
    }
  }
  // ADR-418 H2: a preset loaded while inactive is the patch a load while active makes, byte for byte.
  {
    const int demo = kFirstDemo < kBankSize ? kFirstDemo : -1, factory = other, def = find_preset("Init");
    struct Case { Via via; int from, to; const char* what; };
    const Case cases[] = {{Via::Page, demo, factory, "a factory preset after a demo"}, {Via::Host, demo, factory, "a factory preset after a demo"},
                          {Via::Window, demo, factory, "a factory preset after a demo"}, {Via::Page, factory, demo, "a demo"},
                          {Via::Host, factory, demo, "a demo"}, {Via::Window, factory, demo, "a demo"}, {Via::Host, demo, def, "the default preset"}};
    for (const Case& c : cases) {
      const std::string how = c.via == Via::Page ? "the page's preset message" : c.via == Via::Window ? "the window's preset menu" : "the host's Preset";
      check(demo >= 0 && inactive_vs_active_run(clap, c.from, c.to, c.via) == 1,
            "S2: " + std::string(c.what) + " loaded while inactive by " + how +
                " is the patch the same load makes while active: byte-identical saves, before the activation and after it (its corners, their texts and a demo's morph too)");
    }
    if (plants.inactive_load_no_morph) {
      check(demo >= 0 && inactive_vs_active_run(plants.inactive_load_no_morph, demo, factory, Via::Page) == 0,
            "control: the build whose inactive load sets no corners keeps the demo's corners and saves them under the factory preset");
      check(demo >= 0 && inactive_vs_active_run(plants.inactive_load_no_morph, factory, demo, Via::Host) == 0,
            "control: the build whose inactive load sets no corners loads a demo without its corners or its morph");
    } else {
      check(false, "the build whose inactive load sets no corners was not given, so its controls did not run");
    }
  }
  // ADR-418 stage A review round 4: a host state restore tells the host its values before state_load returns, so a
  // wrapped host's cache (clap-wrapper's VST3 and AU) shows the restored values, not the ones it set before.
  for (const bool live : {true, false})
    for (const double rate : {44100.0, 48000.0}) {
      const std::string what = std::string(live ? "while active" : "while inactive") + " at " + std::to_string(int(rate)) + " Hz";
      const RestoreRescan r = restore_rescan_run(clap, preset, live, rate);
      std::printf("     restore rescan %s: %d rescans of the values before state_load returned; of %d host values, %d apart from the save after the other set, %d inside the rescan, %d after the load, %d after its build; a refused chunk asked none %d\n",
                  what.c_str(), r.rescans, r.values, r.apart_set, r.apart_at_rescan, r.apart_loaded, r.apart_built, r.refused_quiet);
      check(r.ran && r.rescans > 0 && r.apart_at_rescan == 0 && r.apart_loaded == 0 && r.apart_built == 0,
            "S2: a host state restore " + what + " over other host values asks the host to rescan the values before state_load returns, every host parameter read inside that rescan reads as it read when the chunk was saved, and so it reads before the load's build and after it");
      check(r.ran && r.apart_set > 0, "control: with the other values set and no load, the comparison reads them apart from the save (" + std::to_string(r.apart_set) + " of " +
                                          std::to_string(r.values) + ", " + what + ")");
      check(r.ran && r.refused_quiet, "S2: a refused chunk " + what + " is refused and asks the host for no rescan");
      if (plants.restore_no_rescan) {
        const RestoreRescan n = restore_rescan_run(plants.restore_no_rescan, preset, live, rate);
        std::printf("     restore rescan on the build that asks none %s: %d rescans, %d host values apart after the load\n", what.c_str(), n.rescans, n.apart_loaded);
        check(n.ran && n.rescans == 0, "control: the build whose state_load asks no rescan leaves the host unasked when state_load returns (" + what + ")");
      } else {
        check(false, "the build whose state_load asks no rescan was not given, so its control did not run");
      }
    }
  // S2 round 4: a deactivation while a changed preset's engine waits, built, for the audio thread.
  check(deactivate_while_waiting(clap, preset, other) == 1,
        "S2: a preset built and waiting when the host deactivates still loads its patch: after re-activation every slot is off, every key but the Device keys at its default, and a save carries it dry");
  if (plants.deactivate_drops_fx)
    check(deactivate_while_waiting(plants.deactivate_drops_fx, preset, other) == 0,
          "control: the build whose deactivation throws the waiting slot away keeps the old patch's FX there");
  else
    check(false, "the build whose deactivation throws the waiting slot away was not given, so its control did not run");
  // S2 round 6: a save while a built preset's FX wait for their swap writes that patch, whether the host processes or not.
  for (const bool stopped : {false, true}) {
    const std::string what = stopped ? "a host that stops calling process (CLAP stop_processing) and changes the preset in a flush" : "a processing host";
    check(save_while_waiting(clap, preset, other, stopped) == 1,
          "S2: with " + what + ", a save made after the preset's engine is built and before its swap writes the new preset with its own (dry) FX, Device keys as they run: the fx lines a save after the swap writes");
    if (plants.save_reads_rack)
      check(save_while_waiting(plants.save_reads_rack, preset, other, stopped) == 0, "control: the build whose save reads the rack as it is writes the old patch's FX there (" + what + ")");
    else
      check(false, "the build whose save reads the rack as it is was not given, so its control did not run");
  }
  // S2 round 6, the later event wins while active: a rack set after the change survives its load; one before is replaced.
  for (const Order order : {Order::After, Order::Flush, Order::Before, Order::Resend}) {
    const std::string what = order == Order::After    ? "later in the same block as a Preset change"
                             : order == Order::Flush  ? "in a flush while not processing, after a Preset change"
                             : order == Order::Resend ? "after a Preset change, before the host re-sends the same Preset value in that block,"
                                                      : "earlier in the same block than a Preset change";
    check(late_set_run(clap, preset, other, order) == 1,
          "S2: a rack value the host sets " + what + (order == Order::Before ? " is replaced by the patch at the swap" : " survives the patch's load at the swap") +
              ", and a save made before the swap writes what the swap then holds (no late set lost)");
    const char* control = order == Order::Before ? plants.late_any : order == Order::Resend ? plants.resend_counts : plants.late_dropped;
    if (control)
      check(late_set_run(control, preset, other, order) == 0,
            std::string("control: the build whose ") +
                (order == Order::Before ? "swap replays sets made before the change too keeps that value"
                 : order == Order::Resend ? "count of Preset changes counts a same-value re-send as one replaces that value"
                                          : "swap drops the late sets loses that value"));
    else
      check(false, "a late-set plant was not given, so its control did not run");
  }
  // S2 round 7 (reviewer findings). The page's reload of the preset playing is a change of its own.
  for (const bool after : {true, false}) {
    check(reload_run(clap, preset, after) == 1, std::string("S2: a rack value set ") + (after ? "after the page's reload of the preset playing survives it" : "before the page's reload of the preset playing is replaced by its patch"));
    if (!after) {
      if (plants.reload_no_count)
        check(reload_run(plants.reload_no_count, preset, false) == 0, "control: the build whose reload counts as no change keeps that value over the reload");
      else
        check(false, "the build whose reload counts as no change was not given, so its control did not run");
    }
  }
  // A second preset change while the first one's slot waits: a save, and a deactivation, take the latest change's patch.
  {
    const int third = dry_entry(preset, other);
    check(second_change_run(clap, preset, other, third, Second::Save) == 1,
          "S2: a save made after a second preset change, while the first one's built slot waits, writes the second's patch: its index, its (dry) FX, the value set after it and not the one before, as the save after both swaps");
    if (plants.save_ignores_due)
      check(second_change_run(plants.save_ignores_due, preset, other, third, Second::Save) == 0, "control: the build whose save ignores a change still due writes the first change's patch there");
    else
      check(false, "the build whose save ignores a change still due was not given, so its control did not run");
    check(second_change_run(clap, preset, other, third, Second::Deactivate) == 1,
          "S2: a deactivation after a second preset change, while the first one's built slot waits, loads the second's patch: after re-activation the value set after it survives and the one before is replaced");
    if (plants.deactivate_leaves_due)
      check(second_change_run(plants.deactivate_leaves_due, preset, other, third, Second::Deactivate) == 0,
            "control: the build whose deactivation leaves a change still due to the activation loses the value set after it");
    else
      check(false, "the build whose deactivation leaves a change still due was not given, so its control did not run");
  }
  // A state restore that begins inside the late sets' replay waits for it (the replay is part of the adoption).
  check(replay_race_run(clap, preset, other) == 1,
        "S2: a state restore that begins while the swap replays the late sets waits for the replay, then wins whole: every value the chunk holds, none set before it over them, and a save writes the chunk's FX");
  if (plants.replay_outside)
    check(replay_race_run(plants.replay_outside, preset, other) == 0, "control: the build whose replay runs after the adoption returns lets the restore write first and the late value land over it");
  else
    check(false, "the build whose replay runs after the adoption returns was not given, so its control did not run");
  // S2 round 8 (reviewer findings). The page's load while inactive is loaded once: a rack value set after it, in the
  // flush that drains it, survives the frame that completes it; a reload of the preset playing too.
  for (const Via via : {Via::PageThenHost, Via::PageReload}) {
    const std::string what = via == Via::PageThenHost ? "the page's preset load while inactive" : "the page's reload of the preset playing while inactive";
    const InactiveRun r = inactive_load_run(clap, preset, other, via);
    check(r.ran && r.dry, "S2: " + what + " is loaded once, when its edit drains: every slot off but the first, which the host switched on after it in the same flush and the frame left on, every key but the Device keys at its default");
    check(r.ran && r.devices && r.saved, "S2: ... the Device keys kept and saved, and a save carries that patch");
    check(r.ran && r.rescanned, "S2: ... and the host is asked to rescan the values");
    check(r.ran && r.after_activation && r.engine, "S2: ... and the activation after it loads nothing over it, and the engine plays that preset's own values");
    if (plants.page_loads_twice) {
      const InactiveRun t = inactive_load_run(plants.page_loads_twice, preset, other, via);
      check(t.ran && !t.dry, "control: in the build whose frame loads the page's load again, " + what + " loses the switch set after it");
    } else {
      check(false, "the build whose frame loads the page's load again was not given, so its control did not run");
    }
  }
  check(page_load_deactivate_run(clap, preset, other) == 1,
        "S2: the page's preset load drained while active, then a deactivation (which loads it), then a rack value set in an inactive flush: the frame that completes the load leaves that value on");
  if (plants.page_loads_twice)
    check(page_load_deactivate_run(plants.page_loads_twice, preset, other) == 0, "control: the build whose frame loads the page's load again loses that value");
  else
    check(false, "the build whose frame loads the page's load again was not given, so the deactivation's control did not run");
  // An inactive flush's rack values before the first activation survive it (the shadow the flush marks is the build's).
  check(first_activation_run(clap) == 1, "S2: a rack value an inactive flush sets before the plug-in's first activation survives that activation, and a save carries it");
  if (plants.first_activation_loads)
    check(first_activation_run(plants.first_activation_loads) == 0, "control: the build whose first activation loads its preset's FX regardless loses that value");
  else
    check(false, "the build whose first activation loads its preset's FX regardless was not given, so its control did not run");
  // A second change between the build's read of the preset and its read of the count: nothing set after it is lost.
  {
    const int third = dry_entry(preset, other);
    check(build_race_run(clap, preset, other, third) == 1,
          "S2: a second preset change made between a build's read of the wanted preset and its read of the count of changes: a rack value set after the second change survives both swaps (the survival is the evidence; late_lost stays 0 too, though it does not count this fault)");
    if (plants.forget_own_count)
      check(build_race_run(plants.forget_own_count, preset, other, third) == 0, "control: the build whose swap forgets the entries at its own count loses that value, unreported");
    else
      check(false, "the build whose swap forgets the entries at its own count was not given, so its control did not run");
  }
  // S2 round 9. The late-set record's overflow count, shown to move (reviewer finding: every check read it as 0 and
  // nothing ever made it count): the build that gives the first slot's switch no entry loses that late set, counts it,
  // and the none-lost clause every run uses reads red on it.
  if (plants.late_unindexed) {
    std::uint64_t lost = 0;
    bool none = true;
    const int r = late_set_run(plants.late_unindexed, preset, other, Order::After, &lost, &none);
    check(r == 0 && lost >= 1 && !none, "control: in the build whose late-set record has no entry for the first slot's switch, a late set of it is counted lost (late_lost " +
                                            std::to_string(lost) + ") and the none-lost clause the runs use reads red");
  } else {
    check(false, "the build whose late-set record has an unindexed id was not given, so the overflow count's control did not run");
  }
  // ORDER OF ARRIVAL (ADR-417 r3): the page's load against a state restore, both orders, active and inactive.
  for (const bool active : {true, false}) {
    const std::string where = active ? " (active: an audio block drains it)" : " (inactive: a flush drains it)";
    check(arrival_order_run(clap, preset, other, true, active) == 1,
          "S2: a page preset load that arrived BEFORE a host state restore loses to it although its edit drains after it: the restored preset and rack stand, and the page's frame still completes its load" + where);
    check(arrival_order_run(clap, preset, other, false, active) == 1,
          "S2: a page preset load that arrived AFTER a host state restore wins over it: that preset's own dry patch, the chunk's Device keys kept" + where);
    if (plants.page_load_beats_restore)
      check(arrival_order_run(plants.page_load_beats_restore, preset, other, true, active) == 0,
            "control: the build where the drain's order wins lets the earlier page load over the restore" + where);
    else
      check(false, "the build where a page load beats a later restore was not given, so its control did not run");
  }
  // ADR-418 r3 for every window and page edit (stage A review round 13): the window's Preset, the page's value set and
  // its corner edit against a restore, drained by blocks, an inactive flush, or the save alone.
  std::string after_save[3];
  for (const Drain how : {Drain::Active, Drain::Flushed, Drain::Saved}) {
    const std::string where = how == Drain::Active ? " (active: blocks drain them)" : how == Drain::Flushed ? " (inactive: a flush drains them)" : " (inactive: the save alone drains them)";
    check(edit_restore_order_run(clap, preset, other, how, false) == 1,
          "S2: the window's Preset menu, the page's value set and its corner edit that arrived BEFORE a host state restore lose to it although they drain after it: the save is the restored chunk byte for byte" + where);
    check(edit_restore_order_run(clap, preset, other, how, true, &after_save[int(how)]) == 1,
          "control: the same edits arriving AFTER the restore win, each of them: the plug-in names the window's preset, the save holds the page's value set and its corner edit on it, and a fresh instance given that save reads the set" + where);
    if (plants.edit_beats_restore)
      check(edit_restore_order_run(plants.edit_beats_restore, preset, other, how, false) == 0,
            "control: the build whose drain drops no edit by its arrival lets the earlier window and page edits over the restore" + where);
    else
      check(false, "the build whose drain drops no edit by its arrival was not given, so its control did not run");
  }
  // Stage A review round 14: one order of edits, one save, whatever drains it.
  check(!after_save[0].empty() && after_save[0] == after_save[1] && after_save[1] == after_save[2],
        "S2: the window's Preset, the page's value set and its corner edit arriving after a restore save the same chunk byte for byte drained by blocks, by an inactive flush or by the save alone (" +
            std::to_string(lines_apart(after_save[0], after_save[1])) + " and " + std::to_string(lines_apart(after_save[1], after_save[2])) + " lines apart)");
  if (plants.edits_before_swap)
    check(edit_restore_order_run(plants.edits_before_swap, preset, other, Drain::Active, true) == 0,
          "control: the build whose drain applies edits queued after a preset change to the engine its swap replaces loses the page's value set and its corner edit (active: blocks drain them)");
  else
    check(false, "the build whose drain passes a preset load on its way was not given, so its control did not run");
  // Stage A review round 15: edits after the page's reload of the preset playing wait for its build.
  check(reload_then_edits_run(clap, preset) == 1,
        "S2: the page's value set and corner edit after its reload of the preset playing, drained by one active block with it, land on the reload's patch: the save holds both and a fresh instance given it reads the set (each KEPT)");
  if (plants.reload_passes_drain)
    check(reload_then_edits_run(plants.reload_passes_drain, preset) == 0,
          "control: the build whose drain passes a page reload on its way applies both edits to the engine the reload's build replaces, and loses them (each LOST)");
  else
    check(false, "the build whose drain passes a page reload on its way was not given, so its control did not run");
  // Stage A review round 14: the page shows what a restore kept of its edits.
  for (const Drain how : {Drain::Active, Drain::Flushed}) {
    const std::string where = how == Drain::Active ? " (active: blocks drain them)" : " (inactive: a flush drains them)";
    check(restore_resync_run(clap, preset, how, true) == 1,
          "S2: the page's value set and corner edit a host state restore arrived after are dropped, and the page then shows the restored value and corner, the ones the plug-in holds" + where);
    check(restore_resync_run(clap, preset, how, false) == 1,
          "control: with no restore the same edits apply, and the page shows them, the ones the plug-in holds" + where);
    if (plants.restore_no_resync)
      check(restore_resync_run(plants.restore_no_resync, preset, how, true) == 0,
            "control: the build that resends nothing after the restore leaves the page showing the dropped edits" + where);
    else
      check(false, "the build that resends nothing after a restore was not given, so its control did not run");
  }
  // ADR-418 r2 (stage A review round 13): an inactive save holds the window's and the page's edits still queued.
  check(inactive_save_edits_run(clap, preset, other) == 1,
        "S2: an inactive save with the window's Preset and the page's value set queued and nothing drained is the save a flush would have made, byte for byte; the host is asked to rescan inside it; a fresh instance given it reads both (KEPT)");
  if (plants.save_no_drain)
    check(inactive_save_edits_run(plants.save_no_drain, preset, other) == 0,
          "control: the build whose save leaves the queue writes neither edit (each LOST)");
  else
    check(false, "the build whose save leaves the queue was not given, so its control did not run");
  // ... and the restore that begins inside the page load's drain, past its check: it waits for the drain and stands.
  check(page_load_race_run(clap, preset, other, false) == 1,
        "control: the page's preset load drained by an audio block with no restore applies, and the host hears Preset = that preset on the block's output events; a later load on a block after the three cycles is heard by the same capture");
  check(page_load_race_run(clap, preset, other, true) == 1,
        "S2: a host state restore that begins inside the page load's drain, past its check and before its write, waits for the drain and stands: the restored preset and rack, a save of them, the page's frame completed, and the host never told the page's preset, on the draining block or the three build, swap and frame cycles after it");
  if (plants.page_load_no_wait)
    check(page_load_race_run(plants.page_load_no_wait, preset, other, true, false) == 0,
          "control: the build whose restore never waits for a page load's drain lets the drain's write over the restore (judged on the preset, rack and save it ends on, not on the wait it removes)");
  else
    check(false, "the build whose restore never waits for a page load's drain was not given, so its control did not run");
  if (plants.page_load_tells_host)
    check(page_load_race_run(plants.page_load_tells_host, preset, other, true) == 0,
          "control: the build whose drain does not read the count again tells the host the page's preset the restore replaces");
  else
    check(false, "the build whose page load tells the host the replaced preset was not given, so its control did not run");
  // ADR-417 r4: before the first activation, the default preset's FX, then the host's value on top (held since ADR-418 r4
  // by the default the instance holds from its creation).
  if (plants.testfx_default) {
    int differing = 0;
    check(first_activation_fx_run(plants.testfx_default, &differing) == 1,
          "S2: a rack value an inactive flush sets before the first activation lands on the default preset's patch (the test build whose default carries FX): every other slot on with its keys at their defaults, the set slot and key as the host set them, a save carrying the same, and the engine plays the default preset's own values");
    check(differing >= 1, "control: ... the default preset's own engine values differ from the manifest's defaults on " + std::to_string(differing) +
                              " host rows the engine comparison reads, so that comparison can fail on an engine built from the manifest's defaults");
    // The retired guard's two exceptions, by construction now: not after a state restore, and not again after an earlier flush.
    check(first_flush_guard_run(plants.testfx_default, preset, Guard::AfterRestore) == 1,
          "S2: before the first activation, a host state restore of a non-default preset with every slot on and every key off its default, then an inactive flush setting one key: the flush loads nothing, so the chunk's preset and rack stand with the set on top, the engine plays the chunk's values, and a save says the same");
    check(first_flush_guard_run(plants.testfx_default, preset, Guard::TwoFlushes) == 1,
          "S2: before the first activation, a flush setting X, then a flush setting Y on another slot's key: neither loads the default preset over the other's values, so X survives with Y beside it on the default's patch, and a save says the same");
    if (plants.first_flush_reloads) {
      check(first_flush_guard_run(plants.first_flush_reloads, preset, Guard::AfterRestore) == 0,
            "control: the build whose flush before the first activation loads the wanted preset (the retired guard without !apply_shadow) loads the restored preset's own dry patch over the restore at the flush, so the chunk's rack is lost");
      check(first_flush_guard_run(plants.first_flush_reloads, preset, Guard::TwoFlushes) == 0,
            "control: the build whose flush before the first activation loads the wanted preset (the retired guard without !apply_shadow) loads the default preset again at the second flush, over X");
    } else {
      check(false, "the build whose flush before the first activation loads the wanted preset was not given, so its controls did not run");
    }
    check(first_flush_guard_run(plants.testfx_default, preset, Guard::EmptyFlush) == 1,
          "S2: before the first activation, an inactive flush with nothing in it loads nothing, so the instance plays the default preset as it was created, its corners too: the save equals a fresh instance's whole, morph lines included");
    if (plants.first_flush_empty_loads)
      check(first_flush_guard_run(plants.first_flush_empty_loads, preset, Guard::EmptyFlush) == 0,
            "control: the build with the retired first-flush mechanism whole, without its (n > 0 || edits_waiting) term (no default at creation; the old load, values and FX, at an empty flush), keeps a shadow with no corners at the activation, and the save holds the manifest's defaults as corners B to D");
    else
      check(false, "the build with the retired first-flush mechanism loading at an empty flush was not given, so its control did not run");
    // ADR-418 r4 and H3: an instance holds the default preset from its creation (it was a hole, measured and never
    // gating, in round 13).
    for (const char* build : {clap, plants.testfx_default})
      check(never_activated_run(build) == 1,
            std::string("S2: a save from an instance never activated and never flushed is the default preset, byte for byte a fresh activated instance's save and that of the default loaded through a preset change; every host value it reports is the activated one's; and a next session restoring it renders as a fresh instance (") +
                (build == clap ? "the shipping build" : "the test build whose default carries FX") + ")");
    if (plants.first_flush_unloaded)
      check(never_activated_run(plants.first_flush_unloaded) == 0, "control: the build created holding the manifest's defaults saves, reports and restores those, not the default preset");
    else
      check(false, "the build created holding the manifest's defaults was not given, so the never-activated save's control did not run");
    if (plants.inactive_load_no_morph)
      check(never_activated_run(plants.inactive_load_no_morph) == 0,
            "control: the build whose inactive load sets no corners is created without the default's corners, and its never-activated save is not the default loaded through a preset change");
    else
      check(false, "the build whose inactive load sets no corners was not given, so the never-activated save's corner control did not run");
    if (plants.first_flush_unloaded)
      check(first_activation_fx_run(plants.first_flush_unloaded) == 0,
            "control: the build created holding the manifest's defaults (no default preset at creation, and none loaded by a flush) leaves the other slots off and the engine at the manifest's defaults");
    else
      check(false, "the build created holding the manifest's defaults was not given, so its control did not run");
  } else {
    check(false, "the test build whose default preset carries FX was not given, so the first activation's load did not run");
  }
  // A save racing an audio-thread Preset change writes one consistent patch (one read of the preset and its count).
  if (plants.testfx) {
    const int wet = find_preset("Smoke pad");
    check(save_race_run(plants.testfx, preset, wet) == 1,
          "S2: a save that an audio-thread Preset change interrupts right after its read of the preset writes that preset's index with that preset's own (dry) FX, never another's");
    if (plants.save_reads_twice)
      check(save_race_run(plants.save_reads_twice, preset, wet) == 0, "control: the build whose save reads the preset again for its FX writes one preset's index with the other's FX");
    else
      check(false, "the build whose save reads the preset twice was not given, so its control did not run");
  }
  // The page's reload, drained after a deactivation, is loaded once.
  check(reload_deactivate_run(clap, preset) == 1,
        "S2: the page's reload of the preset playing, received while active and drained after a deactivation, is loaded once, at its drain (one rescan, none at the deactivation), and the host's set after it stays");
  if (plants.reload_at_arrival)
    check(reload_deactivate_run(plants.reload_at_arrival, preset) == 0, "control: the build whose reload marks itself at its arrival loads it at the deactivation and again at its drain");
  else
    check(false, "the build whose reload marks itself at its arrival was not given, so its control did not run");
  // The page's reload of the preset a restore named, after the restore and before its build, is loaded (r3: later).
  for (const AfterRestore mode : {AfterRestore::Active, AfterRestore::DrainedThenDeactivate, AfterRestore::Deactivated}) {
    const std::string how = mode == AfterRestore::Active ? "drained and built while active"
                            : mode == AfterRestore::DrainedThenDeactivate ? "drained while active, then a deactivation before any main-thread callback"
                                                                          : "drained by an inactive flush after a deactivation";
    check(reload_after_restore_run(clap, preset, mode) == 1,
          "S2: the page's reload of the preset a state restore named, received after the restore and before its build (" + how +
              "), wins: that preset's own patch (dry FX, the chunk's Device keys kept) and its own engine values, and the page's frame completes it");
    if (mode == AfterRestore::Deactivated) continue;   // that path never asks whether the shadow is kept: no control there
    if (plants.reload_keeps_restore)
      check(reload_after_restore_run(plants.reload_keeps_restore, preset, mode) == 0, "control: the build whose reload after a restore keeps the restore's shadow leaves the restore standing (" + how + ")");
    else
      check(false, "the build whose reload after a restore keeps the restore's shadow was not given, so its control did not run");
  }
  // The bank's own fx text, staged and adopted (preview-testfx; every product entry is dry today).
  const int entry = find_preset("Smoke pad");
  if (plants.testfx) {
    const BankFxRun f = bank_fx_run(plants.testfx, norack, entry, preset);
    check(f.ran && f.on && f.keys_default, "S2: a bank entry with FX (the test build's Smoke pad) loads them: every slot on, every key at its default");
    check(f.ran && f.saved_on, "S2: ... a save then carries every slot on");
    check(f.ran && f.heard, "S2: ... it plays otherwise than the build with no rack module");
    check(f.ran && f.on_at_load && f.dry_after, "S2: ... and a change to a dry entry, made while every slot is still on, turns every slot off again");
    if (plants.fx_dropped) {
      const BankFxRun d = bank_fx_run(plants.fx_dropped, norack, entry, preset);
      check(d.ran && !d.on, "control: the test build whose entry's fx text is never read loads it dry");
    } else {
      check(false, "the test build whose bank fx is dropped was not given, so its control did not run");
    }
  } else {
    check(false, "the test build with a bank entry carrying FX was not given, so the bank's fx path did not run");
  }
}

// ---- What each module does, through the plug-in (B660's and B710's checks, kept) -------------------------------------
// Acceptance (1) bans a per-module branch in the HOSTING code (preview_plugin.cpp, bridge_core.*, the page bindings);
// a test may know what a module is for. Each module below is found by its manifest name in hello.slots and set by its
// keys' host ids, in the host form hello.slots states (v by law, an option's index). The thresholds are the ones the
// human approved for these checks before B714 (the filter's 20 dB, B660; the reverb's tail at -40 dB, the poll on
// B710), and each check keeps its no-op control: the build with no rack module at all, which must fail it.
// A missing key is a failed check naming it, never a silently skipped setting (a renamed address would otherwise
// leave a check running at the module's default and passing or failing for that reason).
const SlotKey* key_of(const RackHello& h, const char* module, const char* address) {
  for (const SlotDesc& s : h.slots)
    if (s.module == module)
      for (const SlotKey& k : s.keys)
        if (k.key == "fx/" + std::to_string(s.n) + "/" + address) return &k;
  check(false, std::string("module behaviour: hello.slots has no key ") + address + " on a " + module + " slot");
  return nullptr;
}
const SlotDesc* slot_named(const RackHello& h, const char* module) {
  for (const SlotDesc& s : h.slots)
    if (s.module == module) return &s;
  return nullptr;
}
// The high band: the second difference's energy, a crude high-pass; the left channel of `play`'s interleaved output.
double high_band(const std::vector<float>& x) {
  double e = 0;
  for (std::size_t i = 2; i < x.size() / 2; ++i) {
    const double d = double(x[2 * i]) - 2.0 * double(x[2 * i - 2]) + double(x[2 * i - 4]);
    e += d * d;
  }
  return e;
}
double rms_of(const std::vector<float>& x) {
  double e = 0;
  for (float v : x) e += double(v) * double(v);
  return std::sqrt(e / double(x.size()));
}
void module_behaviour_checks(const char* clap, const char* norack, const char* rack_idle, const char* novalues) {
  // These set a module up and then play a preset (play() changes preset first, which since S2 loads the rack dry), so
  // each rack instance holds its FX across that change (Loaded::hold_fx). What they hear is what the values do, not
  // what a load does: the S2 checks (preset_load_checks) hear that.
  Loaded p, ref;
  p.hold_fx = true;
  const preview_bridge_ext* bridge = open_dry(p, clap) ? bridge_of(p) : nullptr;
  if (!bridge || !norack || !ref.open(norack)) {
    check(false, "module behaviour: the plug-in or the build with no rack module was not given, so these checks did not run");
    close_instance(p);
    close_instance(ref);
    return;
  }
  long long seq = 0;
  const RackHello h = rack_hello(p, bridge, seq);
  const auto set_units = [&](Loaded& l, const SlotKey* k, double units) { if (k) set_hosts(l, {{k->id, host_form(*k, units)}}); };

  // The filter (Weir's SVF 12, fxfilter): LP at 200 Hz through the brightest smoke preset.
  if (const SlotDesc* filter = slot_named(h, "fxfilter")) {
    int bright = -1;
    double best = 0;
    for (const char* name : {"Smoke lead", "Smoke pad", "Smoke crunch", "Smoke bass"}) {
      const int i = find_preset(name);
      if (i < 0) continue;
      const std::vector<float> a = play(ref, i, {128});
      const double ratio = high_band(a) / (rms_of(a) * rms_of(a) + 1e-30);
      if (ratio > best) { best = ratio; bright = i; }
    }
    check(bright >= 0, "module behaviour: a bright preset to filter");
    if (bright >= 0) {
      const std::vector<float> dry = play(ref, bright, {128});
      const auto lp = [&](Loaded& l, double mix) {
        set_hosts(l, {{filter->on.id, 1}});
        set_units(l, key_of(h, "fxfilter", "fxfilter.mode"), 0);
        set_units(l, key_of(h, "fxfilter", "fxfilter.cutoff"), 200);
        set_units(l, key_of(h, "fxfilter", "fxfilter.resonance"), 0);
        set_units(l, key_of(h, "fxfilter", "fxfilter.morph"), 0);
        set_units(l, key_of(h, "fxfilter", "fxfilter.mix"), mix);
      };
      lp(p, 1);
      lp(ref, 1);   // the build with no rack module has no such parameter: what a no-op filter does with it
      const std::vector<float> wet = play(p, bright, {128}), noop = play(ref, bright, {128});
      const double drop = high_band(wet) / high_band(dry), noop_drop = high_band(noop) / high_band(dry);
      std::printf("     %s through the filter's LP at 200 Hz: high band x%.5f, level x%.3f; the no-op build: high band x%.3f\n", kBank[bright].name, drop,
                  rms_of(wet) / rms_of(dry), noop_drop);
      check(drop < 0.01 && rms_of(wet) > 1e-3 * rms_of(dry), std::string("the filter's LP at 200 Hz takes ") + kBank[bright].name + "'s high band down by more than 20 dB and is not a mute");
      check(noop_drop > 0.9 && !(noop_drop < 0.01), "control: a no-op filter (the build with no rack module) reads the same drop as 1, so the check above fails it");
      lp(p, 0);
      check(play(p, bright, {128}) == dry, "control: the filter on with mix 0 is bit-identical to the dry render");
      set_hosts(p, {{filter->on.id, 0}});
    }
  } else {
    check(false, "module behaviour: this build hosts no filter module (fxfilter)");
  }

  // The reverb (Scape): a hall, and its tail after the engine has fallen silent.
  if (const SlotDesc* reverb = slot_named(h, "scape")) {
    int quick = -1;
    for (const char* name : {"Smoke pluck", "Smoke crunch", "Smoke lead", "Smoke bass", "Smoke pad"}) {
      const int i = find_preset(name);
      if (i < 0) continue;
      const std::vector<float> a = play_tail(ref, i);
      if (peak(a) > 0 && energy_between(a, kTailFromBoundS, kTailToBoundS) == 0) { quick = i; break; }
    }
    check(quick >= 0, "module behaviour: a smoke preset that falls silent within 1.2 s of its note-off, to hear a tail after");
    if (quick >= 0) {
      const std::vector<float> dry = play_tail(ref, quick);
      const double note = energy_between(dry, 0, kTailFromBoundS);
      set_units(p, key_of(h, "scape", "verb.mix"), 0.5);
      set_units(p, key_of(h, "scape", "verb.decay"), 6);
      std::vector<clap_id> every;
      for (const SlotDesc& s : h.slots) every.push_back(s.on.id);
      const std::vector<float> wet = play_tail(p, quick, {reverb->on.id}, every);
      double on = 0;
      check(p.params->get_value(p.plugin, reverb->on.id, &on) && on >= 0.5, "the reverb reads on");
      Loaded cut;
      cut.hold_fx = true;
      std::vector<float> cut_wet;
      if (rack_idle && open_dry(cut, rack_idle)) {
        set_units(cut, key_of(h, "scape", "verb.mix"), 0.5);
        set_units(cut, key_of(h, "scape", "verb.decay"), 6);
        cut_wet = play_tail(cut, quick, {reverb->on.id}, every);
      }
      close_instance(cut);
      const double tail = energy_between(wet, kTailFromBoundS, kTailToBoundS), cut_tail = energy_between(cut_wet, kTailFromBoundS, kTailToBoundS);
      std::printf("     %s, note-off at 0.3 s: energy 1.5 to 4 s with the reverb %.4g, the note itself (dry, 0 to 1.5 s) %.4g; the idle-cut build %.4g\n",
                  kBank[quick].name, tail, note, cut_tail);
      // -40 dB of the note's energy (the human, 2026-11-24, by poll on B710: "Approve, smoke at -40 dB").
      check(tail > 1e-4 * note && peak(wet) > 0, std::string("the reverb on: ") + kBank[quick].name + "'s tail rings on for seconds after the engine has fallen silent");
      check(energy_between(play_tail(ref, quick), kTailFromBoundS, kTailToBoundS) == 0, "control: the build with no rack module, a no-op, is silent there, so it fails the bound");
      check(!cut_wet.empty() && cut_tail == 0, "control: the build whose idle skip cuts the rack is silent there, so the tail above is the idle loop's");
      // The values reach Scape through the plug-in (B710's two checks, kept): mix 0 with the slot on is the build with
      // no rack module bit for bit, and a long decay rings far longer than a short one. Each control is the build whose
      // rack never sends a value (rack.cpp's no-values plant: Scape plays its own defaults, mix 0.35), which must miss.
      Loaded deaf;
      deaf.hold_fx = true;
      const bool have_deaf = novalues && open_dry(deaf, novalues);
      check(have_deaf, "the build whose rack sends no value loads (the deaf control of the two checks below)");
      const auto mix0 = [&](Loaded& l) {
        set_units(l, key_of(h, "scape", "verb.mix"), 0);
        return play_tail(l, quick, {reverb->on.id}, every);
      };
      check(mix0(p) == dry, "Scape on with mix 0: bit-identical to the build with no rack module (the host's mix reaches Scape)");
      check(have_deaf && mix0(deaf) != dry, "control: the deaf build, Scape at its own mix 0.35, is not");
      const auto decay_ratio = [&](Loaded& l) {
        set_units(l, key_of(h, "scape", "verb.mix"), 0.5);
        set_units(l, key_of(h, "scape", "verb.decay"), 10);
        const double long_tail = energy_between(play_tail(l, quick, {reverb->on.id}, every), 2.5, kTailToBoundS);
        set_units(l, key_of(h, "scape", "verb.decay"), 0.3);
        const double short_tail = energy_between(play_tail(l, quick, {reverb->on.id}, every), 2.5, kTailToBoundS);
        return long_tail / (short_tail + 1e-300);
      };
      const double ratio = decay_ratio(p), deaf_ratio = have_deaf ? decay_ratio(deaf) : 0;
      std::printf("     tail energy 2.5 to 4 s, decay 10 s over decay 0.3 s: x%.3g; the deaf build x%.3g\n", ratio, deaf_ratio);
      check(ratio > 100, "Scape decay reaches Scape: 10 s rings far longer than 0.3 s");
      check(have_deaf && !(deaf_ratio > 100), "control: the deaf build reads both decays alike");
      close_instance(deaf);
      set_hosts(p, {{reverb->on.id, 0}});
    }
  } else {
    check(false, "module behaviour: this build hosts no reverb module (scape)");
  }
  close_instance(p);
  close_instance(ref);
}

// ---- Every slot at its corner through the plug-in, and the rack under flush-to-zero (B660's plug-in-level check) ----
// The adapter's stress probe isn't the host's to read, so the corner here is hello.slots': each slot alone, every
// value of its stepped keys crossed (over kEveryCombo of them, as an equaliser's bands: each value alone, at most
// kAlone of one key's, then kDraws seeded draws of all the keys at once: rack_test's sweep, with fewer draws), every continuous key at the top of its range but the slot's I/O pair (left at
// 0 dB: the corner is the module's, not a +24 dB gain stage), through the brightest smoke chord and its tail. Each run
// is finite and sounds (peak > 0), and no slot ran a block outside flush-to-zero (its meters' `unflushed`, rack.h),
// held against the build that calls the rack outside the scope (preview_plugin.cpp's no-ftz plant), which must count.
// No subnormal assertion: under flush-to-zero the rack's double-to-float conversion flushes one, so the output cannot
// hold a subnormal by construction and a count of 0 could not fail; what could fail is the scope itself, which the
// meter sees. The count is printed for both builds.
std::uint64_t unflushed_in(const std::string& frame) {
  std::uint64_t n = 0;
  for (std::size_t at = frame.find("\"unflushed\":"); at != std::string::npos; at = frame.find("\"unflushed\":", at + 1))
    n += std::strtoull(frame.c_str() + at + 12, nullptr, 10);
  return n;
}
void corner_checks(const char* clap, const char* noftz) {
  struct Run { bool finite = true, sounds = true, held = true; std::size_t subnormal = 0; std::uint64_t unflushed = 0; int runs = 0, late = 0; std::string bad; };
  const auto sweep = [](const char* path) {
    Run out;
    Loaded probe;
    const preview_bridge_ext* bridge = probe.open(path) ? bridge_of(probe) : nullptr;
    long long seq = 0;
    const RackHello h = bridge ? rack_hello(probe, bridge, seq) : RackHello{};
    close_instance(probe);
    out.finite = out.sounds = !h.slots.empty();
    const int preset = find_preset("Smoke lead");
    std::vector<clap_id> every;
    for (const SlotDesc& s : h.slots) every.push_back(s.on.id);
    for (const SlotDesc& s : h.slots) {
      std::vector<const SlotKey*> steps;
      constexpr std::size_t kEveryCombo = 64, kAlone = 24, kDraws = 16;
      const auto options = [](const SlotKey& k) { return std::size_t(k.last()) + 1; };
      double product = 1;   // of up to 65536 options a key, so not a size_t
      for (const SlotKey& k : s.keys)
        if (k.stepped) steps.push_back(&k), product *= double(options(k));
      std::vector<std::vector<std::size_t>> corners;   // each run's option of each stepped key
      if (product <= double(kEveryCombo)) {
        for (std::size_t c = 0; c < std::size_t(product); ++c) {
          std::size_t rest = c;
          corners.emplace_back();
          for (const SlotKey* k : steps) corners.back().push_back(rest % options(*k)), rest /= options(*k);
        }
      } else {
        std::vector<std::size_t> usual;
        for (const SlotKey* k : steps) usual.push_back(std::size_t(host_form(*k, k->def)));
        corners.push_back(usual);
        for (std::size_t i = 0; i < steps.size(); ++i) {
          const std::size_t n = options(*steps[i]), shown = std::min(n, kAlone);
          for (std::size_t o = 0; o < shown; ++o) {
            corners.push_back(usual);
            corners.back()[i] = shown < 2 ? 0 : o * (n - 1) / (shown - 1);
          }
        }
        std::mt19937 draw(714);   // the standard fixes its sequence, so every run draws the same
        for (std::size_t d = 0; d < kDraws; ++d) {
          corners.emplace_back();
          for (const SlotKey* k : steps) corners.back().push_back(draw() % options(*k));
        }
      }
      for (const std::vector<std::size_t>& chosen : corners) {
        Loaded p;   // one instance per run: a corner's tail never rings into the next
        // play_tail changes preset first, which since S2 loads the rack dry: hold the corner across it (Loaded::hold_fx),
        // as on main before S2, so the run plays the corner, not the defaults (S2 round 3; its control is `held` below).
        p.hold_fx = true;
        if (!open_dry(p, path)) { out.finite = false; continue; }
        std::vector<std::pair<clap_id, double>> corner;
        std::string label = "fx/" + std::to_string(s.n) + " " + s.module;
        for (const SlotKey& k : s.keys) {
          if (k.stepped) continue;
          const bool io = k.key.find("/io.") != std::string::npos;
          corner.emplace_back(k.id, io ? host_form(k, k.def) : 1.0);
        }
        for (std::size_t i = 0; i < steps.size(); ++i) {
          const SlotKey& k = *steps[i];
          corner.emplace_back(k.id, double(chosen[i]));
          label += " " + k.key.substr(k.key.rfind('/') + 1) + "=" + (k.labels.empty() ? std::to_string(chosen[i]) : k.labels[chosen[i]]);
        }
        set_hosts(p, corner);
        // A gain or a feedback at its top is meant to be hot: such a run may reach the trip guard, which then clears.
        hot_render = std::any_of(s.keys.begin(), s.keys.end(), [](const SlotKey& k) {
          return !k.stepped && k.key.find("/io.") == std::string::npos && ((k.unit == "dB" && k.max > 0) || (k.unit == "%" && k.max > 100));
        });
        std::vector<float> y = play_tail(p, preset, {s.on.id}, every);
        if (!(peak(y) > 0)) {   // all wet, and the longest delay is longer than the render: this combination at the keys' defaults
          Loaded q;
          q.hold_fx = true;
          if (open_dry(q, path)) {
            std::vector<std::pair<clap_id, double>> usual = corner;
            for (auto& [id, v] : usual)
              for (const SlotKey& k : s.keys)
                if (k.id == id && !k.stepped) v = host_form(k, k.def);
            set_hosts(q, usual);
            y = play_tail(q, preset, {s.on.id}, every);
            ++out.late;
          }
          close_instance(q);
        }
        hot_render = false;
        for (const auto& [id, v] : corner) {
          double got = NAN;
          out.held = out.held && p.params->get_value(p.plugin, id, &got) && got == v;
        }
        double on = 0;
        out.held = out.held && p.params->get_value(p.plugin, s.on.id, &on) && on == 1;
        bool finite = true;
        for (float v : y) finite = finite && std::isfinite(v), out.subnormal += std::fpclassify(v) == FP_SUBNORMAL;
        const bool sounds = peak(y) > 0;
        if ((!finite || !sounds) && out.bad.empty()) out.bad = label + (finite ? " (silent)" : " (not finite)");
        out.finite = out.finite && finite;
        out.sounds = out.sounds && sounds;
        const preview_bridge_ext* b = bridge_of(p);
        out.unflushed += b ? unflushed_in(b->frame(p.plugin)) : 0;
        ++out.runs;
        close_instance(p);
      }
    }
    return out;
  };
  const Run clean = sweep(clap);
  std::printf("     corner sweep through the plug-in: %d runs (%d silent at the top, played at the defaults too), %zu subnormal output samples, %llu slot blocks outside flush-to-zero\n", clean.runs, clean.late, clean.subnormal,
              (unsigned long long)clean.unflushed);
  check(clean.runs > 0 && clean.finite && clean.sounds, "every slot at its corner, every value of its stepped keys (" + std::to_string(clean.runs) +
                                                            " runs): finite and sounding" + (clean.bad.empty() ? "" : " (first not: " + clean.bad + ")"));
  check(clean.runs > 0 && clean.held, "control: after each run its slot reads on and every key at its corner, so the run played the corner, not the defaults");
  check(clean.runs > 0 && clean.unflushed == 0, "every slot ran every block under flush-to-zero (the slot meters' unflushed count is 0)");
  if (!noftz) {
    check(false, "the build that runs the rack outside flush-to-zero was not given, so the meter's control did not run");
    return;
  }
  const Run planted = sweep(noftz);
  std::printf("     the build that runs the rack outside flush-to-zero: %d runs, %zu subnormal output samples, %llu slot blocks outside it\n", planted.runs,
              planted.subnormal, (unsigned long long)planted.unflushed);
  check(planted.runs > 0 && planted.unflushed > 0, "control: the build that calls the rack outside flush-to-zero is counted (" + std::to_string(planted.unflushed) + " slot blocks)");
}

// ---- The idle path's cost (B714 review item 9), measured, never gated ------------------------------------------------
// Weir declares its tail over at the pre-B714 shell's level again (tail() under 1e-7, ADR-413), and the rack keeps
// double between slots, so Scape after it hears a non-zero input until then, where main's float chain may have
// flushed it sooner. build.sh prints this after every smoke. This drives either build through the same host ids (the pre-B714 numbers, whose host forms the two builds share:
// Weir's on, mode, cutoff position, resonance, ring and mix, and Scape's on): Weir's own audition setting (LP at
// 600 Hz, resonance 1, Ring 1, fully wet) and Scape at its defaults, a note held 0.3 s, then silence for three
// minutes. It prints the thread CPU per window of audio, and the last moment a block cost more than four times the
// final ten seconds' median block (when the slots stopped running). Configurations: both, Weir alone, Scape alone.
// The settings are held across the preset change fresh() makes (Loaded::hold_fx; since S2 a preset change loads the
// rack dry), and read back after the note's block: a configuration whose slots do not read as set is not measured, and
// the run fails (S2 round 3: the figures once described a dry rack under these labels).
bool idle_cost(const char* clap) {
  struct Config { const char* name; bool weir, scape; };
  const double cutoff_x = std::log(600.0 / 20.0) / std::log(1000.0);
  bool measured = true;
  for (const Config& c : {Config{"Weir and Scape", true, true}, Config{"Weir alone", true, false}, Config{"Scape alone", false, true}}) {
    Loaded p;
    p.hold_fx = true;
    if (!open_dry(p, clap)) { std::printf("idle cost: %s does not load\n", clap); return false; }
    const std::vector<std::pair<clap_id, double>> settings = {{0xA00010, c.weir ? 1.0 : 0.0}, {0xA00011, 0}, {0xA00012, cutoff_x}, {0xA00013, 1},
                                                              {0xA00014, 1}, {0xA00015, 1}, {0xA00016, c.scape ? 1.0 : 0.0}};
    set_hosts(p, settings);
    fresh(p, find_preset("Smoke pluck") >= 0 ? find_preset("Smoke pluck") : 0);
    bool as_set = true;
    constexpr std::uint32_t kBlockFrames = 512;
    constexpr double kSeconds = 180;
    const std::uint32_t blocks = std::uint32_t(kSeconds * 44100 / kBlockFrames);
    std::vector<double> cost(blocks);
    float l[kBlockFrames], r[kBlockFrames];
    for (std::uint32_t b = 0; b < blocks; ++b) {
      Events e;
      if (b == 0) e.note(true, 0, 1, 60, kVelocity);
      if (b == std::uint32_t(0.3 * 44100 / kBlockFrames)) e.note(false, 0, 1, 60, 0);
      timespec t0{}, t1{};
      clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t0);
      process(p.plugin, e, l, r, kBlockFrames);
      clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t1);
      cost[b] = double(t1.tv_sec - t0.tv_sec) + 1e-9 * double(t1.tv_nsec - t0.tv_nsec);
      if (callback_requested) { callback_requested = false; p.plugin->on_main_thread(p.plugin); }
      for (const auto& [id, v] : settings) {   // the note's block: every setting is what the slots hold while it plays
        double got = NAN;
        if (b == 0) as_set = as_set && p.params->get_value(p.plugin, id, &got) && got == v;
      }
    }
    close_instance(p);
    if (!as_set) {
      std::printf("     idle cost, %s: RED, the slots do not read as set while the note plays, so nothing here measures them\n", c.name);
      measured = false;
      continue;
    }
    const auto block_of = [&](double s) { return std::min<std::uint32_t>(blocks, std::uint32_t(s * 44100 / kBlockFrames)); };
    std::vector<double> tail(cost.begin() + block_of(kSeconds - 10), cost.end());
    std::sort(tail.begin(), tail.end());
    const double floor = tail[tail.size() / 2];
    double last = 0;
    for (std::uint32_t b = 0; b < blocks; ++b)
      if (cost[b] > 4 * floor) last = double(b + 1) * kBlockFrames / 44100;
    std::printf("     idle cost, %s on %s: CPU per second of audio", c.name, clap);
    for (const auto& [from, to] : {std::pair<double, double>{0, 2}, {2, 10}, {10, 30}, {30, 60}, {60, 120}, {120, 180}}) {
      double sum = 0;
      for (std::uint32_t b = block_of(from); b < block_of(to); ++b) sum += cost[b];
      std::printf(" | %g-%g s: %.2f ms", from, to, 1e3 * sum / (to - from));
    }
    std::printf(" | the slots ran until %.1f s (block median after: %.1f us)\n", last, 1e6 * floor);
  }
  return measured;
}

// A chunk made by a pre-B714 build (version 5's filter line, version 6's Scape lines), as a build of main reads it: the
// pre-B714 module lines, written out from filter_core.h and reverb_core.h as they were. The preset line is filled in.
struct Migration { const char* name; const char* body; bool one_module; };
const Migration kMigrations[] = {
    {"v5-filter-alone", "horde-engine-preview 5\npreset %d\nfilter 1 1 0.5 0.4 0.2 0.8\n", true},
    {"v6-scape-alone", "horde-engine-preview 6\npreset %d\nscape on 1\nscape 10 3\nscape 0 0.4\nscape 9 0.7\n", true},
    {"v6-both", "horde-engine-preview 6\npreset %d\nfilter 1 0 0.45 0.3 0 1\nscape on 1\nscape 0 0.4\n", false},
};
// The chunk loaded into a fresh instance, then a chord held for 1.5 s (never released: the engine never idles, so the
// render is the sounding path alone), interleaved.
std::vector<float> migrated_render(const char* clap, const std::string& chunk, bool* loaded, int keys = 4) {
  Loaded p;
  *loaded = p.open(clap) && load_from(p, chunk);
  std::vector<float> out;
  if (!*loaded) { close_instance(p); return out; }
  constexpr std::uint32_t kN = 44100 * 3 / 2;
  std::vector<float> l(kN), r(kN);
  for (std::uint32_t pos = 0; pos < kN; pos += 512) {
    Events e;
    if (pos == 0)
      for (int k = 0; k < keys; ++k) e.note(true, 0, k + 1, kChord[k], kVelocity);
    process(p.plugin, e, l.data() + pos, r.data() + pos, std::min<std::uint32_t>(512, kN - pos));
  }
  for (std::uint32_t i = 0; i < kN; ++i) out.push_back(l[i]), out.push_back(r[i]);
  close_instance(p);
  return out;
}
std::string sha256_of(const std::vector<float>& x) {
  unsigned char d[CC_SHA256_DIGEST_LENGTH];
  CC_SHA256(x.data(), CC_LONG(x.size() * sizeof(float)), d);
  std::string out;
  for (unsigned char c : d) { char b[3]; std::snprintf(b, sizeof b, "%02x", c); out += b; }
  return out;
}
std::string migration_chunk(const Migration& m) {
  char text[400];
  std::snprintf(text, sizeof text, m.body, chunk_of_preset(find_preset("Smoke lead")));
  return text;
}

// (6) and (5)'s "old chunk migrates", through the plug-in: each pre-B714 chunk loads, says so in its load member and the
// session log, and plays. With a REFERENCE build of main (before B714) given, a chunk with ONE module on must play
// bit-identically to it there (critic finding 1 (b)); with both on, the pre-B714 chain rounded to float between the two
// modules and the rack keeps double, so the difference is MEASURED and printed, never judged against a tolerance (1 (c)).
// Without one, the committed goldens (fixtures/migration-goldens.json) are held where they were made on this engine.
void migration_checks(const char* clap, const char* reference, const std::string& engine) {
  before_master = reference;
  for (const Migration& m : kMigrations) {
    const std::string chunk = migration_chunk(m);
    Loaded p;
    const bool open = p.open(clap);
    const preview_bridge_ext* bridge = bridge_of(p);
    const bool loaded = open && load_from(p, chunk);
    const std::string frame = bridge ? bridge->frame(p.plugin) : "";
    std::string saved;
    check(loaded && has(frame, "\"load\":{\"version\":" + std::string(m.body).substr(21, 1) + ",\"migrated\":true}") && save_to(p, saved) &&
              saved.rfind("horde-engine-preview 7", 0) == 0,
          std::string("migration ") + m.name + ": it loads, its load member says it migrated, and it saves again as version 7");
    close_instance(p);
    bool ok = false;
    const std::vector<float> ours = migrated_render(clap, chunk, &ok);
    const std::string hash = sha256_of(ours);
    std::printf("     migration %s: render sha256 %s (engine %s)\n", m.name, hash.c_str(), engine.c_str());
    if (reference) {
      bool ref_ok = false;
      const std::vector<float> theirs = migrated_render(reference, chunk, &ref_ok);
      if (!ref_ok || theirs.size() != ours.size()) { check(false, std::string("migration ") + m.name + ": the reference build did not load the chunk"); continue; }
      double max_abs = 0, sum = 0;
      for (std::size_t i = 0; i < ours.size(); ++i) {
        const double d = double(ours[i]) - double(theirs[i]);
        max_abs = std::max(max_abs, std::fabs(d));
        sum += d * d;
      }
      std::printf("     migration %s against the pre-B714 build: max |difference| %.9g, RMS %.9g, over %zu samples (peak %.6g)\n", m.name, max_abs,
                  std::sqrt(sum / double(ours.size())), ours.size(), peak(theirs));
      // Held on one note. The chord is only measured: since the shell's own glide its later voices start a phase away, with
      // no effect on too (DECISIONS.md, ADR-439 A4), so it says nothing of the rack.
      if (m.one_module)
        check(migrated_render(clap, chunk, &ok, 1) == migrated_render(reference, chunk, &ref_ok, 1), std::string("migration ") + m.name + ": one module on, a note is bit-identical to the pre-B714 build's");
      continue;
    }
    // The goldens: the hashes `smoke --migration <this clap> <reference clap>` printed against a build of main, held in
    // fixtures/migration-goldens.json (build.sh passes its path) for the engine commit they were made on.
    const char* golden_path = std::getenv("HORDE_PREVIEW_GOLDENS");
    std::ifstream f(golden_path ? golden_path : "");
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string goldens = ss.str();
    // Keyed on the engine's full commit; the build names it by a short hash, which must be its prefix.
    const std::size_t at = goldens.find("\"engine\": \"");
    const std::string golden_engine = at == std::string::npos ? "" : goldens.substr(at + 11, goldens.find('"', at + 11) - at - 11);
    const bool same_engine = !engine.empty() && !golden_engine.empty() && golden_engine.rfind(engine, 0) == 0;
    if (!same_engine) {
      if (m.one_module)
        note_not_run(std::string("migration ") + m.name + " against the pre-B714 build (engine " + engine + " != golden engine " +
                     (golden_engine.empty() ? std::string("(no goldens file)") : golden_engine.substr(0, 7)) + ")");
      continue;
    }
    if (m.one_module) check(has(goldens, "\"" + std::string(m.name) + "\": \"" + hash + "\""), std::string("migration ") + m.name + ": one module on, bit-identical to the pre-B714 build's committed golden");
  }
}

// (6) A chunk this build cannot read is refused LOUDLY: state_load returns false, the session log says why, and the next
// frame's load member carries the reason. `quiet` is the plant that refuses saying nothing: its checks must fail.
void refusal_checks(const char* clap, const char* quiet) {
  for (const auto& [path, is_plant] : {std::pair<const char*, bool>{clap, false}, std::pair<const char*, bool>{quiet, true}}) {
    if (!path) {
      check(false, "the silent-refusal plant was not given, so the loud refusal's control did not run");
      continue;
    }
    const std::string before = std::getenv("HOME") ? std::getenv("HOME") : "";
    const std::string home = scratch_home();
    setenv("HOME", home.c_str(), 1);
    Loaded p;
    const bool open = p.open(path);
    const preview_bridge_ext* bridge = bridge_of(p);
    const bool refused = open && !load_from(p, "horde-engine-preview 99\npreset 1\n");
    const std::string frame = bridge ? bridge->frame(p.plugin) : "";
    const bool said = has(frame, "\"load\":{\"version\":0,\"migrated\":false,\"refused\":{\"reason\":") && has(logs_under(home), "state load refused: chunk version");
    close_instance(p);
    setenv("HOME", before.c_str(), 1);
    if (!is_plant) check(refused && said, "an unknown chunk version is refused: the host hears false, the session log says why, and the frame's load member carries the reason");
    else check(refused && !said, "control: the build whose refusal says nothing refuses the chunk too, and is caught saying nothing");
  }
}

// (7) ADR-418 r10 (stage A review round 11): the host session lines the human's Live check reads to say which window an
// edit fell in. An instance never activated saves (its line says inactive, written at the save), takes a host value in
// an inactive flush, is activated, plays one block carrying two host values and one carrying none, saves, and is
// deactivated. The must-read-zero controls: before the activation the log holds no activate line, before the
// deactivation no deactivate line, and the block with no host value is not counted (one block, not two).
void host_session_log_checks(const char* clap) {
  const std::string before = std::getenv("HOME") ? std::getenv("HOME") : "";
  const std::string home = scratch_home();
  setenv("HOME", home.c_str(), 1);
  Loaded p;
  std::string chunk;
  const bool open = p.open(clap, false);
  const bool saved_inactive = open && save_to(p, chunk);
  const std::string at_first_save = logs_under(home);
  std::string at_second_save, at_close;
  bool saved_active = false;
  if (open) {
    std::size_t first = 0;   // the first host-visible engine row (scope.h)
    while (first + 1 < horde::manifest_size() && preview::scope::closed(horde::manifest_param(first))) ++first;
    const horde::ParamInfo& row = horde::manifest_param(first);
    double v = 0;
    p.params->get_value(p.plugin, row.id, &v);
    Events one;
    one.param(row.id, v);
    one.seal();
    clap_input_events_t in{&one, events_size, events_get};
    clap_output_events_t sink{nullptr, out_push};
    p.params->flush(p.plugin, &in, &sink);
    if (p.plugin->activate(p.plugin, 44100, 1, 512) && p.plugin->start_processing(p.plugin)) {
      float l[512], r[512];
      Events two;
      two.param(row.id, v);
      two.param(row.id, v);
      process(p.plugin, two, l, r, 512);
      blocks_of(p.plugin, 1);
      saved_active = save_to(p, chunk);
      at_second_save = logs_under(home);
    }
    close_instance(p);
    at_close = logs_under(home);
  }
  setenv("HOME", before.c_str(), 1);
  check(saved_inactive && has(at_first_save, "state save: inactive") && !has(at_first_save, "activate at"),
        "the session log says a save made before any activation was inactive, written at the save (control: no activate line yet)");
  check(saved_active && has(at_second_save, "params flush: 1 host value(s) while inactive") && has(at_second_save, "activate at 44100 Hz") &&
            has(at_second_save, "process: 1 block(s) carried 2 host value(s) while active") && has(at_second_save, "state save: active") &&
            !has(at_second_save, " deactivate\n"),
        "the session log says an inactive flush carried one host value, the activation, the one block that carried two (the empty block "
        "not counted) and an active save, written at the save (control: no deactivate line yet)");
  // " deactivate\n": the line itself, never the section header, which names the kinds it lists.
  check(has(at_close, " deactivate\n"), "the session log says the deactivation");
}

#ifdef HORDE_PREVIEW_SMOKE_RTSAN
// ---- B718: the preview shell under RealtimeSanitizer (tools/rack_check.py part D) -------------------------------------
// preview-rtsan-smoke, this file built by the sanitizer compiler with -fsanitize=realtime, drives a shell built the same
// way (with the clean-room engine at its pin and every hosted module) through one schedule. Every call CLAP makes on
// the audio thread runs inside a realtime scope: process, params.flush while active, start_processing and
// stop_processing, reset. Inside the scope there is NOTHING of this host's own: each block's events are sealed and its
// buffers set up before the scope opens, and every main-thread call (on_main_thread's build and stage, a state save
// and restore, activate and deactivate, the page's messages, the window's edit call) runs outside it, as a host runs
// them. The schedule: notes and their release; a Preset change that stages a slot on the main thread and SWAPS it on
// the audio thread, adopting FX, the dry patch and the wet one (the test-configuration entry this build carries,
// HORDE_PREVIEW_TEST_BANK_FX: every slot on); the window's Preset edit drained by the audio thread; a rack set after a
// change and before its swap, in the block and in a flush while not processing, replayed at the swap (the later event
// wins); a state restore while a preset waits, its adoption refused at the swap; a deactivation with a preset waiting,
// and activate again; reset; the idle path with the FX ringing; the page's preset load and reload, and (S2 round 12) a
// page load that arrived before a state restore, dropped at its drain. Each step's outcome is read back on the main thread
// (outside the scope) and counted; the run exits 1 unless every count is at least one, so a schedule that skips a path
// cannot read as a clean run of it. The violations themselves are RealtimeSanitizer's, counted by rack_check.
//   preview-rtsan-smoke --rtsan-plant      ONE malloc inside the scope: must be reported, or nothing here is believed
//   preview-rtsan-smoke --rtsan-control    an empty scope: must read zero
//   preview-rtsan-smoke --rtsan <clap>     the schedule above on that build
extern "C" {
void __rtsan_realtime_enter(void);
void __rtsan_realtime_exit(void);
}
namespace {
struct RtHost {
  Loaded& p;
  std::uint64_t blocks = 0, flushes = 0;
  std::vector<float> l = std::vector<float>(4096), r = std::vector<float>(4096);
  // One block, the scope around the plug-in's process call alone; the main thread's callback after it, outside.
  void block(Events& e, std::uint32_t frames) {
    e.seal();
    clap_input_events_t in{&e, events_size, events_get};
    clap_output_events_t out{nullptr, out_push};
    float* channels[2] = {l.data(), r.data()};
    clap_audio_buffer_t buffer{};
    buffer.data32 = channels;
    buffer.channel_count = 2;
    clap_process_t proc{};
    proc.frames_count = frames;
    proc.audio_outputs = &buffer;
    proc.audio_outputs_count = 1;
    proc.in_events = &in;
    proc.out_events = &out;
    __rtsan_realtime_enter();
    p.plugin->process(p.plugin, &proc);
    __rtsan_realtime_exit();
    ++blocks;
    main_thread();
  }
  void blocks_of(int n, std::uint32_t frames) {
    for (int i = 0; i < n; ++i) {
      Events none;
      block(none, frames);
    }
  }
  void flush(Events& e) {   // active: CLAP's flush is on the audio thread
    e.seal();
    clap_input_events_t in{&e, events_size, events_get};
    clap_output_events_t out{nullptr, out_push};
    __rtsan_realtime_enter();
    p.params->flush(p.plugin, &in, &out);
    __rtsan_realtime_exit();
    ++flushes;
  }
  void stop() {
    __rtsan_realtime_enter();
    p.plugin->stop_processing(p.plugin);
    __rtsan_realtime_exit();
  }
  bool start() {
    __rtsan_realtime_enter();
    const bool ok = p.plugin->start_processing(p.plugin);
    __rtsan_realtime_exit();
    return ok;
  }
  void reset() {
    __rtsan_realtime_enter();
    p.plugin->reset(p.plugin);
    __rtsan_realtime_exit();
  }
  void main_thread() {
    if (callback_requested) {
      callback_requested = false;
      p.plugin->on_main_thread(p.plugin);
    }
  }
  double reads(clap_id id) {
    double v = NAN;
    p.params->get_value(p.plugin, id, &v);
    return v;
  }
};
// A chord, played and released, in mixed block sizes (1 to 4096 frames).
void rt_notes(RtHost& h) {
  const std::uint32_t sizes[] = {64, 1, 512, 7, 4096, 128, 1024};
  for (int b = 0; b < 28; ++b) {
    Events e;
    if (b == 0)
      for (int k = 0; k < 4; ++k) e.note(true, 0, k + 1, kChord[k], kVelocity);
    if (b == 20)
      for (int k = 0; k < 4; ++k) e.note(false, 0, k + 1, kChord[k], 0);
    h.block(e, sizes[b % 7]);
  }
}
// A Preset change in a block (`late`: rack values after it in the same block), built on the main thread, swapped in by
// the next block.
void rt_change(RtHost& h, int preset, const std::vector<std::pair<clap_id, double>>& late = {}) {
  Events e;
  e.param(0xB00001, preset);
  for (const auto& [id, v] : late) e.param(id, v);
  for (std::size_t i = 1; i < e.params.size(); ++i) e.params[i].header.time = 16;
  h.block(e, 64);
  h.blocks_of(2, 256);
}
}  // namespace

int rtsan_drive(const char* path) {
  Loaded p;
  const preview_bridge_ext* bridge = p.open(path) ? bridge_of(p) : nullptr;
  if (!bridge) {
    std::printf("preview_rtsan: RED, the build did not load (%s)\n", path);
    return 1;
  }
  long long seq = 0;
  const RackHello hello = rack_hello(p, bridge, seq);   // main thread: the page's hello, before the schedule
  const int wet = find_preset("Smoke pad"), dry = find_preset("Smoke lead");
  if (hello.slots.size() < 2 || wet < 0 || dry < 0 || wet == dry) {
    std::printf("preview_rtsan: RED, the schedule cannot run (%zu slots, wet entry %d, dry entry %d)\n", hello.slots.size(), wet, dry);
    close_instance(p);
    return 1;
  }
  RtHost h{p};
  int wet_adopted = 0, dry_adopted = 0, late_replayed = 0, stale_refused = 0, reactivated = 0, window_loads = 0, waiting_deactivated = 0;
  // S2 round 9 (reviewer finding: the schedule never ran these audio-thread paths): the morph on and moving under host
  // automation of the pad, with the page's heard sets asked for; a pitch bend on a held note; the window's Save and
  // Corner edits, waypoints, their law and a lock, each drained by an audio block.
  int morph_heard = 0, bends_heard = 0, saves_drained = 0, corners_drained = 0, pins_heard = 0, locks_drained = 0, routes_drained = 0;
  int page_loads = 0, page_reloads = 0;   // S2 round 10: the page's own preset load and reload (page_load)
  int page_dropped = 0;   // S2 round 12: a page load that arrived before a state restore, dropped at its drain (ADR-417 r3)
  const clap_id pad_x = host_id(p, "morph.x"), pad_y = host_id(p, "morph.y");
  const horde::ParamInfo* detune = horde::find_param("osc1.detune");
  if (pad_x == CLAP_INVALID_ID || pad_y == CLAP_INVALID_ID || !detune) {
    std::printf("preview_rtsan: RED, the morph schedule cannot run (no morph.x, morph.y or osc1.detune)\n");
    close_instance(p);
    return 1;
  }
  const Corners corners = test_corners();
  const auto pad = [&](double x, double y) {
    Events e;
    e.param(pad_x, x);
    e.param(pad_y, y);
    h.block(e, 64);
  };
  const auto all_on = [&](bool on, std::size_t from) {
    bool all = true;
    for (std::size_t i = from; i < hello.slots.size(); ++i) all = all && h.reads(hello.slots[i].on.id) == (on ? 1 : 0);
    return all;
  };
  const clap_id first = hello.slots[0].on.id;
  for (int round = 0; round < 2; ++round) {
    rt_notes(h);
    // The wet patch, then the dry one: each a stage on the main thread and an adoption at the audio thread's swap.
    rt_change(h, wet);
    wet_adopted += all_on(true, 0);
    rt_notes(h);
    h.blocks_of(40, 512);   // the idle path: the engine silent, the wet FX ringing out
    rt_change(h, dry);
    dry_adopted += all_on(false, 0);
    // The later event wins: a rack set after the change, in the block, survives the swap.
    rt_change(h, wet, {{first, 0}});
    late_replayed += h.reads(first) == 0 && all_on(true, 1);
    // ... and in a flush while the host does not process, with the slot built and waiting.
    {
      Events e;
      e.param(0xB00001, dry);
      h.block(e, 64);
      h.stop();
      Events late;
      late.param(first, 1);
      h.flush(late);
      h.start();
      h.blocks_of(2, 256);
      late_replayed += h.reads(first) == 1 && all_on(false, 1);
    }
    // The window's Preset edit, drained by the audio thread's block.
    bridge->edit(p.plugin, 0xB00001, wet);
    h.blocks_of(3, 256);
    window_loads += all_on(true, 0);
    // A state restore while a preset waits: its staged FX are stale at the swap, and the rack keeps the restore.
    {
      std::string chunk;
      save_to(p, chunk);   // main thread: every slot on
      Events e;
      e.param(0xB00001, dry);
      h.block(e, 64);           // the change; the build follows on the main thread (block's callback)
      state_only(p, chunk);     // main thread: the restore, after the staging
      h.blocks_of(3, 256);      // the swap refuses the dry patch; then the restore's own engine
      stale_refused += all_on(true, 0);
    }
    h.reset();
    rt_notes(h);
    // A deactivation while a preset waits (its FX adopted there, on the main thread), then activate again.
    {
      Events e;
      e.param(0xB00001, dry);
      h.block(e, 64);
      h.stop();
      p.plugin->deactivate(p.plugin);
      waiting_deactivated += all_on(false, 0);
      reactivated += p.plugin->activate(p.plugin, 44100, 1, 512) && h.start();
      h.main_thread();
      rt_notes(h);
    }
    // The page's preset load and its reload of the preset playing (page_load: S2 round 10, reviewer finding: only the
    // window's edit loaded a preset here). Each message, and the page's frames, are main-thread calls outside the scope;
    // the audio block after the message drains it inside it, the frame (the page's 30 fps timer) builds a load still
    // due, as it does for the window (a reload changes no preset, so no block asks the main thread for it), and a block
    // swaps. Counted when the frame completes it (its ack) and the rack reads as that patch. The load: dry plays, the
    // page loads the wet patch. The reload: a host set switches the first slot off, then the page loads the wet preset
    // again, which replaces it.
    {
      const auto page_load_landed = [&](int index) {
        page_preset(p, bridge, seq, index);
        const long long mine = seq;
        std::string frame;
        for (int i = 0; i < 3; ++i) {
          h.blocks_of(1, 64);
          frame = bridge->frame(p.plugin);
          h.blocks_of(2, 256);
        }
        frame = bridge->frame(p.plugin);
        return ack_of(frame) >= mine && h.reads(0xB00001) == index;
      };
      page_loads += page_load_landed(wet) && all_on(true, 0);
      Events off;
      off.param(first, 0);
      h.block(off, 64);
      const bool set_off = h.reads(first) == 0;
      page_reloads += set_off && page_load_landed(wet) && all_on(true, 0);
      // ORDER OF ARRIVAL's drop (ADR-417 r3; S2 round 12, reviewer finding: the realtime scope never ran it). The wet
      // patch plays with every slot on, saved; the page's load of the dry patch arrives, then the host restores the
      // save, both on the main thread before any block; the next audio block drains the page's edit inside the scope
      // and page_load drops it at its check (the count of restores moved since it arrived). Counted when the restore
      // stands (wet named, every slot on: had the drop not happened the dry load, drained after, would have won) and
      // the page's frame still completes its load. page_load's LATER drop (a restore counted between its check and its
      // write) is not driven here: only a restore running on another thread during the drain reaches it, which the
      // plain smoke drives through the test-only page_load_seam (page_load_race_run), outside RealtimeSanitizer.
      std::string chunk;
      save_to(p, chunk);   // main thread: wet, every slot on
      page_preset(p, bridge, seq, dry);
      const long long mine = seq;
      state_only(p, chunk);
      std::string frame;
      for (int i = 0; i < 3; ++i) {
        h.blocks_of(1, 64);
        frame = bridge->frame(p.plugin);
        h.blocks_of(2, 256);
      }
      frame = bridge->frame(p.plugin);
      page_dropped += ack_of(frame) >= mine && h.reads(0xB00001) == wet && all_on(true, 0);
    }
    // The morph (S2 round 9). The page's messages are main-thread calls outside the scope; each is drained, and its edit
    // applied, by the audio block after it, inside it. The test corners under Blend with no glide, the pad at corner B
    // by host automation: the engine's osc1.detune is corner B's exactly (MO-9 at a corner).
    {
      post(p.plugin, bridge, seq, "\"type\":\"want\",\"osc\":[],\"members\":false,\"morph\":true");
      post_corners(p.plugin, bridge, seq, corners);
      post(p.plugin, bridge, seq, "\"type\":\"morph\",\"settings\":{\"morph.glide\":0,\"morph.law\":0,\"morph.on\":1}");
      pad(1, 0);
      h.blocks_of(2, 256);
      morph_heard += bridge->engine_v(p.plugin, detune->id) == corners.detune[1];
      // A note while the pad moves, block by block, in mixed sizes, and a bend up on it: its pitch input rises.
      const std::uint32_t sizes[] = {64, 1, 512, 7, 128};
      double unbent = NAN;
      for (int b = 0; b < 20; ++b) {
        Events e;
        if (b == 0) e.note(true, 0, 7101, 60, kVelocity);
        e.param(pad_x, 1 - b / 19.0);
        e.param(pad_y, b / 19.0);
        if (b == 10) e.midi(0, 0xE0, 0x7F, 0x7F);
        h.block(e, sizes[b % 5]);
        double played = NAN, sounding = NAN;
        if (b == 9 && bridge->note_pitch(p.plugin, 7101, &played, &sounding)) unbent = played;
        if (b == 10) bends_heard += bridge->note_pitch(p.plugin, 7101, &played, &sounding) && played > unbent;
      }
      Events off;
      off.note(false, 0, 7101, 60, 0);
      off.midi(0, 0xE0, 0x00, 0x40);
      h.block(off, 64);
      // Save current sound into corner D at corner B: corner D's osc1.detune becomes corner B's (MO-25), and a Corner
      // edit of corner C (the morph on: it lands in that corner for the resolver).
      pad(1, 0);
      h.blocks_of(2, 256);
      // A frame first: a frame carries a corner's value only where it changed since the last one, and the round before
      // left corner D's at the value the Save writes again.
      (void)bridge->frame(p.plugin);
      post(p.plugin, bridge, seq, "\"type\":\"save\",\"index\":3");
      h.blocks_of(1, 64);
      saves_drained += number_after(corner_in(morph_of(bridge->frame(p.plugin)), 3), "osc1.detune") == corners.detune[1];
      post(p.plugin, bridge, seq, "\"type\":\"corner\",\"index\":2,\"values\":{\"osc1.detune\":0.0625}");
      h.blocks_of(1, 64);
      corners_drained += number_after(corner_in(morph_of(bridge->frame(p.plugin)), 2), "osc1.detune") == 0.0625;
      // A waypoint at the pad's centre, its law, and a lock: with the pad there the blend moves toward the waypoint's
      // value (MO-21, as the smoke's own waypoint check holds it), and the frame acknowledges the lock.
      pad(0.5, 0.5);
      h.blocks_of(2, 256);
      const double plain = bridge->engine_v(p.plugin, detune->id);
      post(p.plugin, bridge, seq, "\"type\":\"waypoints\",\"key\":\"osc1.detune\",\"points\":[{\"x\":0.5,\"y\":0.5,\"v\":0.9375}]");
      post(p.plugin, bridge, seq, "\"type\":\"waypointLaw\",\"law\":\"tin\",\"clamp\":false");
      post(p.plugin, bridge, seq, "\"type\":\"lock\",\"key\":\"osc1.octave\",\"offsets\":[0.5,-0.25,0.125]");
      const long long lock_seq = seq;
      h.blocks_of(2, 256);
      const double bent = bridge->engine_v(p.plugin, detune->id);
      pins_heard += bent != plain && std::fabs(bent - 0.9375) < std::fabs(plain - 0.9375);
      locks_drained += ack_of(bridge->frame(p.plugin)) >= lock_seq;
      // A route made, one on an effect's key, and both taken out: each is an edit of the table on the audio thread.
      post(p.plugin, bridge, seq, "\"type\":\"route\",\"op\":\"set\",\"source\":\"lfo1\",\"target\":\"osc1.pan\",\"depth\":0.2");
      post(p.plugin, bridge, seq, "\"type\":\"route\",\"op\":\"set\",\"source\":\"macro1\",\"target\":\"fx/1/fxfilter.cutoff\",\"depth\":0.2");
      const long long route_seq = seq;
      h.blocks_of(2, 256);
      const std::string routed = bridge->frame(p.plugin);
      routes_drained += ack_of(routed) >= route_seq && routed.find("\"osc1.pan\"") != std::string::npos && routed.find("\"fx/1/fxfilter.cutoff\"") != std::string::npos;
      post(p.plugin, bridge, seq, "\"type\":\"route\",\"op\":\"remove\",\"source\":\"lfo1\",\"target\":\"osc1.pan\"");
      post(p.plugin, bridge, seq, "\"type\":\"route\",\"op\":\"remove\",\"source\":\"macro1\",\"target\":\"fx/1/fxfilter.cutoff\"");
      h.blocks_of(1, 64);
      morph_reset(p.plugin, bridge, seq);
      post(p.plugin, bridge, seq, "\"type\":\"want\",\"osc\":[1,2],\"members\":false");
      h.blocks_of(2, 256);
    }
  }
  std::printf("preview_rtsan: %llu blocks and %llu flushes in the realtime scope: %d wet and %d dry adopted at a swap, %d late sets replayed, %d window loads, "
              "%d stale loads refused, %d waiting loads taken at deactivation, %d reactivations, %llu late sets lost\n",
              (unsigned long long)h.blocks, (unsigned long long)h.flushes, wet_adopted, dry_adopted, late_replayed, window_loads, stale_refused,
              waiting_deactivated, reactivated, (unsigned long long)bridge->late_lost(p.plugin));
  std::printf("preview_rtsan: the morph on at a corner %d, a bend heard %d, saves drained %d, corner edits drained %d, waypoints heard %d, locks drained %d, routes drained %d\n",
              morph_heard, bends_heard, saves_drained, corners_drained, pins_heard, locks_drained, routes_drained);
  std::printf("preview_rtsan: the page's preset loads drained %d, its reloads drained %d, its loads dropped for a later restore %d\n", page_loads, page_reloads,
              page_dropped);
  const bool whole = wet_adopted == 2 && dry_adopted == 2 && late_replayed == 4 && window_loads == 2 && stale_refused == 2 && waiting_deactivated == 2 &&
                     reactivated == 2 && bridge->late_lost(p.plugin) == 0 && morph_heard == 2 && bends_heard == 2 && saves_drained == 2 && corners_drained == 2 &&
                     pins_heard == 2 && locks_drained == 2 && routes_drained == 2 && page_loads == 2 && page_reloads == 2 && page_dropped == 2;
  close_instance(p);
  std::printf("preview_rtsan: %s\n", whole ? "the schedule ran whole" : "RED, a step of the schedule did not do what it is there to exercise");
  return whole ? 0 : 1;
}
#endif

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("usage: smoke <clap> [<plant> <plant-map> <plant-morph> <plant-norack> <plant-rack-idle> <plant-silent-refusal> <plant-droptest>\n"
                "                    [<test-configuration clap> <plant-module-branch> [<plant-rack-noftz> <plant-rack-novalues> [<plant-preset-keeps-fx> [<plant-stale-fx>\n"
                "                    [<plant-shadow-wins> <plant-inactive-no-rescan> <plant-load-drops-device> <testfx> <plant-bank-fx-dropped>\n"
                "                    [<plant-deactivate-drops-fx> [<plant-inactive-flush-keeps> <plant-save-reads-rack> <plant-late-set-dropped>\n"
                "                    <plant-late-set-any> [<plant-replay-outside> <plant-resend-counts> <plant-reload-no-count>\n"
                "                    <plant-save-ignores-due> <plant-deactivate-leaves-due> [<plant-page-loads-twice>\n"
                "                    <plant-first-activation-loads> <plant-forget-own-count> [<plant-page-load-beats-restore>\n"
                "                    <testfx-default> <plant-first-flush-unloaded> <plant-late-unindexed> <plant-save-reads-twice>\n"
                "                    <plant-reload-at-arrival> <plant-reload-keeps-restore> <plant-page-load-no-wait>\n"
                "                    <plant-page-load-tells-host> <plant-first-flush-reloads> <plant-first-flush-empty-loads>\n"
                "                    <plant-reactivation-resets> <plant-inactive-load-no-morph> <plant-reactivation-resets-texts>\n"
                "                    <plant-restore-no-rescan>]]]]]]]]]]]\n"
                "       smoke --migration <clap> <reference clap of main, before B714>\n"
                "       smoke --rack <clap> [<plant-norack> [<plant-rack-idle>]]     the rack's generated checks alone\n"
                "       smoke --slots <clap> <plant-norack> <plant-rack-idle> <plant-rack-novalues> <plant-rack-noftz>\n"
                "       smoke --hello <clap> <out.json>                              the frame answering a hello, written whole\n");
    return 2;
  }
#ifdef HORDE_PREVIEW_SMOKE_RTSAN
  if (!std::strcmp(argv[1], "--rtsan-plant")) {
    __rtsan_realtime_enter();
    void* q = std::malloc(64);
    std::printf("preview_rtsan: planted malloc %p\n", q);
    std::free(q);
    __rtsan_realtime_exit();
    return 0;
  }
  if (!std::strcmp(argv[1], "--rtsan-control")) {
    __rtsan_realtime_enter();
    __rtsan_realtime_exit();
    std::printf("preview_rtsan: empty scope\n");
    return 0;
  }
  if (!std::strcmp(argv[1], "--rtsan")) {
    if (argc < 3) return 2;
    char home[] = "/tmp/engine-preview-rtsan-XXXXXX";
    if (!mkdtemp(home)) return 2;
    setenv("HOME", home, 1);
    mkdir((std::string(home) + "/Library").c_str(), 0755);
    return rtsan_drive(argv[2]);
  }
#endif
  if (!std::strcmp(argv[1], "--hello")) {   // B714: the frame that answers a page's hello, written whole (a GUI fixture)
    if (argc < 4) return 2;
    Loaded p;
    const preview_bridge_ext* bridge = p.open(argv[2]) ? bridge_of(p) : nullptr;
    long long seq = 0;
    const std::string frame = bridge ? send_until_acked(p.plugin, bridge, seq, "\"type\":\"hello\"") : "";
    std::ofstream(argv[3]) << frame;
    std::printf("hello frame: %zu bytes to %s\n", frame.size(), argv[3]);
    close_instance(p);
    return frame.empty() ? 1 : 0;
  }
  if (!std::strcmp(argv[1], "--idle-cost")) {   // B714 review item 9: what the idle path costs, and for how long, measured
    if (argc < 3) return 2;
    char home[] = "/tmp/engine-preview-idle-XXXXXX";
    if (!mkdtemp(home)) return 2;
    setenv("HOME", home, 1);
    mkdir((std::string(home) + "/Library").c_str(), 0755);
    return idle_cost(argv[2]) ? 0 : 1;
  }
  if (!std::strcmp(argv[1], "--rack")) {   // B714: the rack's generated checks alone, on one build (a quicker loop)
    if (argc < 3) return 2;
    char home[] = "/tmp/engine-preview-rack-XXXXXX";
    if (!mkdtemp(home)) return 2;
    setenv("HOME", home, 1);
    mkdir((std::string(home) + "/Library").c_str(), 0755);
    watch_trips = true;
    int engine_rows = 0;
    for (std::size_t i = 0; i < horde::manifest_size(); ++i) engine_rows += preview::scope::closed(horde::manifest_param(i)) ? 0 : 1;
    rack_checks(argv[2], argc > 3 ? argv[3] : nullptr, argc > 4 ? argv[4] : nullptr, nullptr, nullptr, "default", engine_rows);
    trip_verdict(argv[2]);
    return verdict("engine-preview rack");
  }
  if (!std::strcmp(argv[1], "--slots")) {   // what each hosted module does, and every slot at its corner, alone (a quicker loop)
    if (argc < 7) return 2;
    char home[] = "/tmp/engine-preview-slots-XXXXXX";
    if (!mkdtemp(home)) return 2;
    setenv("HOME", home, 1);
    mkdir((std::string(home) + "/Library").c_str(), 0755);
    watch_trips = true;
    module_behaviour_checks(argv[2], argv[3], argv[4], argv[5]);
    corner_checks(argv[2], argv[6]);
    trip_verdict(argv[2]);
    return verdict("engine-preview slots");
  }
  if (!std::strcmp(argv[1], "--master")) {   // B438: the master stage's checks alone, on one build
    if (argc < 3) return 2;
    char home[] = "/tmp/engine-preview-master-XXXXXX";
    if (!mkdtemp(home)) return 2;
    setenv("HOME", home, 1);
    mkdir((std::string(home) + "/Library").c_str(), 0755);
    watch_trips = true;
    master_checks(argv[2]);
    return verdict("engine-preview master stage");
  }
  if (!std::strcmp(argv[1], "--migration")) {   // B714: the old chunks against a build of main, measured (critic finding 1)
    if (argc < 4) return 2;
    char home[] = "/tmp/engine-preview-migration-XXXXXX";
    if (!mkdtemp(home)) return 2;
    setenv("HOME", home, 1);
    mkdir((std::string(home) + "/Library").c_str(), 0755);
    migration_checks(argv[2], argv[3], std::getenv("HORDE_PREVIEW_ENGINE") ? std::getenv("HORDE_PREVIEW_ENGINE") : "?");
    return verdict("engine-preview migration");
  }
  // The session log goes under $HOME, so point it at a scratch folder: a test mustn't write to the human's Logs.
  char home[] = "/tmp/engine-preview-smoke-XXXXXX";
  if (!mkdtemp(home)) return 2;
  setenv("HOME", home, 1);
  std::string logs = std::string(home) + "/Library";
  mkdir(logs.c_str(), 0755);
  watch_trips = true;

  Loaded p;
  check(p.open(argv[1]), "the plug-in loads and activates through its CLAP interface");
  if (failures) return 1;

  const std::uint32_t n_params = p.params->count(p.plugin);
  std::printf("     %u host parameters\n", n_params);
  int engine_rows = 0;
  for (std::size_t i = 0; i < horde::manifest_size(); ++i) engine_rows += preview::scope::closed(horde::manifest_param(i)) ? 0 : 1;
  // B632 (ADR-370): every engine row is a host parameter, past Live's 64, whose panel then fills from the window.
  // B639 (IF-11): and the morph's position, morph.x and morph.y, last.
  // B714: and the rack's keys after them, every slot's switch and keys (the rack checks hold them to hello.slots).
  const int rack_keys = int(n_params) - (1 + engine_rows + 2);
  // B711, B714: a frame that completes a load carries the rack's keys too, by MO-28's names and the pre-B714 aliases;
  // how many aliases is read from the hello reply below.
  int test_rows = rack_keys;
  check(rack_keys > 0, "every engine row the scope leaves open is a host parameter, plus Preset, morph.x and morph.y, then the rack's keys (" + std::to_string(rack_keys) + ")");
  {
    clap_param_info_t xi{}, yi{};
    check(p.params->get_info(p.plugin, std::uint32_t(1 + engine_rows), &xi) && p.params->get_info(p.plugin, std::uint32_t(2 + engine_rows), &yi) &&
              !std::strcmp(xi.name, "morph.x") && !std::strcmp(yi.name, "morph.y") && xi.min_value == 0 && xi.max_value == 1 && xi.default_value == 0 &&
              yi.default_value == 0 && !(xi.flags & CLAP_PARAM_IS_STEPPED),
          "morph.x and morph.y follow the engine rows, 0 to 1, default 0, continuous (D.2)");
  }
  {
    bool same = true;
    clap_param_info_t row_info{};
    std::uint32_t k = 1;
    for (std::size_t i = 0; i < horde::manifest_size(); ++i) {
      const horde::ParamInfo& row = horde::manifest_param(i);
      if (preview::scope::closed(row)) continue;
      same = same && p.params->get_info(p.plugin, k++, &row_info) && row_info.id == row.id && !std::strcmp(row_info.name, row.key);
    }
    check(same, "each host parameter carries its engine row's own id and key, so automation survives the manifest growing");
    // A stepped row reads as a player says it, never as the host's index: its option's name, or the number the engine
    // plays. Held to the manifest's own option text and range, and typed back.
    int stepped = 0, options = 0, wrong = 0;
    for (std::size_t i = 0; i < horde::manifest_size(); ++i) {
      const horde::ParamInfo& row = horde::manifest_param(i);
      if (preview::scope::closed(row) || row.law != horde::Law::Step || row.steps < 2 || std::strstr(row.key, ".table")) continue;   // a table row is wider than its set, so the last name repeats
      ++stepped;
      const char* names = horde::param_text(horde::param_index(row.id)).options;
      options += names != nullptr;
      std::istringstream in(names ? names : "");
      for (int k = 0; k < preview::scope::choices(row); k += names ? 1 : 1 + int(row.steps) / 100) {   // a filter's type stops at the last one there is
        std::string want;
        const bool named = names && std::getline(in, want, '|');
        char text[128] = "";
        double back = -1;
        const bool ok = p.params->value_to_text(p.plugin, row.id, k, text, sizeof text) && p.params->text_to_value(p.plugin, row.id, text, &back) && back == k &&
                        (named ? want == text : std::fabs(std::strtod(text, nullptr) - (row.lo + k * (row.hi - row.lo) / double(row.steps - 1))) < 1e-4);
        if (!ok && !wrong++) std::printf("     %s at index %d reads '%s'\n", row.key, k, text);
      }
    }
    check(stepped > 20 && options > 5 && stepped > options && wrong == 0, "every stepped row (" + std::to_string(stepped) + ", " + std::to_string(options) +
                                                                          " with option names) reads as its option's name or its real number, and reads back when typed");
  }
  clap_param_info_t info;
  check(p.params->get_info(p.plugin, 0, &info) && !std::strcmp(info.name, "Preset"), "the first parameter is Preset");

  // ---- GUI 3's bridge (B628), driven through the plug-in's own extension, the path the window takes ----
  const auto* bridge = static_cast<const preview_bridge_ext*>(p.plugin->get_extension(p.plugin, kPreviewBridgeExt));
  check(bridge != nullptr, "the plug-in offers the bridge extension");
  if (!bridge) return 1;
  // A row the page sets: the first continuous one. (Since B632 every row is also a host parameter.)
  const horde::ParamInfo* page_row = nullptr;
  for (std::size_t i = 0; i < horde::manifest_size() && !page_row; ++i) {
    const horde::ParamInfo& row = horde::manifest_param(i);
    if (!preview::scope::closed(row) && row.law == horde::Law::Lin) page_row = &row;
  }
  check(page_row != nullptr, "the engine has a continuous row to set from the page");
  {
    // GUI 3's page adopts the frame that acknowledges its hello and carries every engine row: a LOAD. Until the audio
    // path has applied the hello, no frame may claim it, or carry the full set the page would take for the answer.
    bridge->receive(p.plugin, "{\"type\":\"hello\",\"seq\":1}");
    const std::string early = bridge->frame(p.plugin);
    check(ack_of(early) < 1 && params_rows(early) == 0 && !has(early, "\"hello\""), "control: before the hello is applied, no frame answers it");
    one_block(p.plugin);
    std::string frame = bridge->frame(p.plugin);
    try {
      // The rows hello describes. An alias is a second key beside its host row's own; an LFO's rate or a macro has one key,
      // which the host's rows have counted already.
      const auto parsed = choc::json::parse(frame);
      for (const auto row : parsed["hello"]["preview"]["rows"]) {
        const auto key = row["key"].getWithDefault<std::string>("");
        double value;
        const bool mod = key.rfind("lfo", 0) == 0 || key.rfind("macro", 0) == 0;
        test_rows += !mod || !p.params->get_value(p.plugin, clap_id(row["id"].getWithDefault<std::int64_t>(0)), &value);
      }
    } catch (const std::exception&) {}
    check(ack_of(frame) == 1 && params_rows(frame) == frame_rows() + test_rows,
          "the frame that acknowledges hello carries every engine row (" + std::to_string(frame_rows()) + ") and every test row (" + std::to_string(test_rows) + ")");
    check(has(frame, "\"hello\":{\"build\":\"engine ") && has(frame, "\"presets\":{\"names\":[") && has(frame, "\"params\":{") &&
              has(frame, "\"plugin\":{\"build\":\"engine ") && !has(frame, "\"voices\":4"),
          "after hello the snapshot carries the build label, the presets and every engine row, and no Voices");
    const std::size_t at = frame.find("\"manifest_hash\":\"");
    const std::string engine_hash = at == std::string::npos ? "" : frame.substr(at + 17, 64);
    std::printf("     engine manifest hash %s\n", engine_hash.c_str());
    bridge->receive(p.plugin, ("{\"type\":\"hello\",\"seq\":2,\"manifest_hash\":\"" + engine_hash + "\"}").c_str());
    one_block(p.plugin);
    check(has(bridge->frame(p.plugin), "\"mismatch\":null"), "a page with the engine's manifest hash gets no banner");
    bridge->receive(p.plugin, "{\"type\":\"hello\",\"seq\":3,\"manifest_hash\":\"0000\"}");
    one_block(p.plugin);
    check(has(bridge->frame(p.plugin), "\"mismatch\":{\"expected\":\"" + engine_hash + "\",\"got\":\"0000\""),
          "control: a page with another hash gets the mismatch, and the plug-in keeps playing");
    frame = bridge->frame(p.plugin);
    check(!has(frame, "\"params\"") && !has(frame, "\"presets\""), "params and presets ride only when something changed");
  }
  if (page_row) {
    const double before = bridge->engine_v(p.plugin, page_row->id);
    const double wanted = before == 0.25 ? 0.75 : 0.25;
    char message[160];
    std::snprintf(message, sizeof message, "{\"type\":\"set\",\"seq\":501,\"values\":{\"%s\":%.17g}}", page_row->key, wanted);
    bridge->receive(p.plugin, message);
    // Must-fail by construction: until a block runs, the audio path hasn't applied it, and both checks read otherwise.
    check(bridge->engine_v(p.plugin, page_row->id) == before && ack_of(bridge->frame(p.plugin)) < 501,
          "control: before a block runs, the set has neither reached the engine nor been acknowledged");
    one_block(p.plugin);
    check(bridge->engine_v(p.plugin, page_row->id) == wanted, std::string("a set through the bridge reaches the engine: ") + page_row->key + " reads back its v");
    const std::string frame = bridge->frame(p.plugin);
    check(ack_of(frame) == 501, "and its seq comes back as ack");
    std::snprintf(message, sizeof message, "\"%s\":%.17g", page_row->key, wanted);
    check(has(frame, message), "and the snapshot's params carry the row the page set");
  }
  {
    // Every type the seam names is acknowledged, each in its turn: held ones included, never an error.
    const char* const kTypes[] = {"set", "gesture", "morph", "position", "modes", "rack", "midi", "clear", "want", "preset", "plugin", "hello"};
    long long seq = 600;
    bool all = true;
    std::string missed;
    for (const char* type : kTypes) {
      std::string message = "{\"type\":\"" + std::string(type) + "\",\"seq\":" + std::to_string(++seq);
      if (!std::strcmp(type, "preset")) message += ",\"index\":" + std::to_string(find_preset("Smoke lead"));
      if (!std::strcmp(type, "plugin")) message += ",\"voices\":4";
      if (!std::strcmp(type, "want")) message += ",\"osc\":[1,2],\"members\":false";
      bridge->receive(p.plugin, (message + "}").c_str());
      // A preset is a load: its ack waits for the new engine, which a frame builds and the next block takes.
      bool acked = false;
      for (int round = 0; round < 4 && !acked; ++round) {
        one_block(p.plugin);
        acked = ack_of(bridge->frame(p.plugin)) == seq;
      }
      if (!acked) { all = false; missed += std::string(" ") + type; }
    }
    check(all, "every message type is acknowledged with its own seq" + (missed.empty() ? "" : " (missed:" + missed + ")"));
    bridge->receive(p.plugin, "{\"type\":\"set\",\"values\":{}}");
    one_block(p.plugin);
    check(ack_of(bridge->frame(p.plugin)) == seq, "control: a message with no seq moves no ack");
    bridge->receive(p.plugin, "{\"type\":\"set\",\"seq\":700,\"values\":{\"no.such.key\":0.5}}");
    one_block(p.plugin);
    const std::string frame = bridge->frame(p.plugin);
    check(ack_of(frame) == 700 && has(frame, "\"refused\":{\"unknown\":[\"no.such.key\"]"), "a key the manifest lacks is acknowledged and reported back");
  }
  if (page_row) {
    // A preset LOAD: acknowledged only once its engine plays, in a frame carrying every row of that engine.
    double was = -1;
    p.params->get_value(p.plugin, 0xB00001, &was);
    const int other = (int(was) + 7) % kFirstDemo;
    bridge->receive(p.plugin, ("{\"type\":\"preset\",\"seq\":1000,\"index\":" + std::to_string(other) + "}").c_str());
    one_block(p.plugin);   // the audio thread applies the message: Preset moves, and the old path would ack here
    double now = -1;
    p.params->get_value(p.plugin, 0xB00001, &now);
    const std::string applied = bridge->frame(p.plugin);   // builds the new engine; the audio thread hasn't taken it yet
    check(int(now) == other && ack_of(applied) < 1000 && params_rows(applied) == 0,
          "control: the message applied but its engine not yet live, no frame acknowledges the load or carries rows");
    one_block(p.plugin);   // the swap
    const std::string loaded = bridge->frame(p.plugin);
    check(ack_of(loaded) == 1000 && params_rows(loaded) == frame_rows() + test_rows && has(loaded, "\"index\":" + std::to_string(other) + "}"),
          "once the new engine plays, one frame acknowledges the preset with every row and its index");
    check(param_in(loaded, page_row->key) == bridge->engine_v(p.plugin, page_row->id), "and its rows are the new engine's own values");
    check(params_rows(bridge->frame(p.plugin)) == 0, "the next frame carries no rows: nothing changed");

    // Loading the preset that is already playing still loads it: an edit is replaced by the preset's own value.
    const double preset_v = bridge->engine_v(p.plugin, page_row->id);
    const double edited = preset_v == 0.125 ? 0.625 : 0.125;
    char message[160];
    std::snprintf(message, sizeof message, "{\"type\":\"set\",\"seq\":1001,\"values\":{\"%s\":%.17g}}", page_row->key, edited);
    bridge->receive(p.plugin, message);
    one_block(p.plugin);
    check(bridge->engine_v(p.plugin, page_row->id) == edited, "control: the edit is in the engine before the reload");
    bridge->receive(p.plugin, ("{\"type\":\"preset\",\"seq\":1002,\"index\":" + std::to_string(other) + "}").c_str());
    std::string reload;
    for (int round = 0; round < 4 && ack_of(reload) != 1002; ++round) {
      one_block(p.plugin);
      reload = bridge->frame(p.plugin);
    }
    check(ack_of(reload) == 1002 && params_rows(reload) == frame_rows() + test_rows && param_in(reload, page_row->key) == preset_v &&
              bridge->engine_v(p.plugin, page_row->id) == preset_v,
          "reloading the playing preset brings back its own values, in the engine and in the frame");
  }

  {
    float l[128], r[128];
    Events none;
    process(p.plugin, none, l, r, 128);
    bool zero = true;
    for (int i = 0; i < 128; ++i) zero = zero && l[i] == 0 && r[i] == 0;
    check(zero, "no notes, exact silence (OU-4)");
  }

  const int routed = find_preset("Smoke mapped");
  check(routed >= 0 && *kBank[routed].mod, "the bank has a dry preset with a mapping");

  std::vector<int> presets = {find_preset("Smoke lead"), find_preset("Smoke pad"), find_preset("Smoke crunch"), find_preset("Smoke bass"), find_preset("Init")};
  for (int preset : presets) {
    if (preset < 0) { check(false, "a named preset is missing from the bank"); continue; }
    const auto reference = offline(preset);
    const auto heard = play(p, preset, {128});
    const std::size_t at = first_difference(heard, reference);
    check(at == heard.size(), std::string(kBank[preset].name) + ": bit-identical to the engine's offline render, blocks of 128" + (at == heard.size() ? "" : " (first difference at value " + std::to_string(at) + ")"));
    check(peak(heard) > 0, std::string(kBank[preset].name) + ": it makes sound (silence is exact zero, OU-4)");
    const auto uneven = play(p, preset, {64, 97, 1, 256, 33});
    check(first_difference(uneven, reference) == uneven.size(), std::string(kBank[preset].name) + ": the same under uneven blocks (DT-2)");
  }

  if (routed >= 0) check(first_difference(play(p, routed, {128}), offline(routed)) != 2 * kFrames, "a preset's mapping is heard: it isn't the engine's render without it");

  // Must-fail: the comparison can see a wrong sound.
  {
    const int a = presets[0], b = presets[1];
    const auto heard = play(p, a, {128});
    const auto other = offline(b);
    check(first_difference(heard, other) != heard.size(), "control: a different preset's render reads as different");
  }

  // State: a saved chunk brings back the preset and a moved value, and stays small.
  {
    Events set;
    float l[64], r[64];
    (void)play(p, presets[1], {128});
    // A row only the page can set rides in the saved state too ("current settings only", every engine row).
    const double page_value = 0.375;
    if (page_row) {
      char message[160];
      std::snprintf(message, sizeof message, "{\"type\":\"set\",\"seq\":800,\"values\":{\"%s\":%.17g}}", page_row->key, page_value);
      bridge->receive(p.plugin, message);
      process(p.plugin, set, l, r, 64);
    }
    struct Buffer { std::string text; std::size_t read = 0; } buffer;
    clap_ostream_t os{&buffer, [](const clap_ostream_t* s, const void* data, std::uint64_t size) -> std::int64_t {
      static_cast<Buffer*>(s->ctx)->text.append(static_cast<const char*>(data), size);
      return std::int64_t(size);
    }};
    check(p.state->save(p.plugin, &os), "state saves");
    dump_state(buffer.text, p.origin);   // B745: as save_to's (state_dump.h)
    std::printf("     state chunk %zu bytes\n", buffer.text.size());
    check(buffer.text.size() < 8192, "the state chunk stays small");
    (void)play(p, presets[0], {128});
    clap_istream_t is{&buffer, [](const clap_istream_t* s, void* data, std::uint64_t size) -> std::int64_t {
      auto* b = static_cast<Buffer*>(s->ctx);
      const std::size_t n = std::min<std::size_t>(size, b->text.size() - b->read);
      std::memcpy(data, b->text.data() + b->read, n);
      b->read += n;
      return std::int64_t(n);
    }};
    check(p.state->load(p.plugin, &is), "state loads");
    check(!has(buffer.text, "voices"), "the saved chunk has no Voices line");
    double preset = -1;
    p.params->get_value(p.plugin, 0xB00001, &preset);
    check(int(preset) == presets[1], "the preset comes back");
    if (page_row) {
      Events none;
      process(p.plugin, none, l, r, 64);   // asks for the main thread, which builds the loaded state's engine
      if (callback_requested) { callback_requested = false; p.plugin->on_main_thread(p.plugin); }
      process(p.plugin, none, l, r, 64);   // takes it
      check(bridge->engine_v(p.plugin, page_row->id) == page_value, "a row set only from the page comes back from the saved state");
    }
    check(has(bridge->frame(p.plugin), "\"state\":\"horde-engine-preview 2"), "the page hears of a load once, with the state");
    check(!has(bridge->frame(p.plugin), "\"state\""), "and not in the next frame");
  }

  // ---- Polyphony is the one voice control (the human, 2026-11-05) ----
  const horde::ParamInfo* polyphony = horde::find_param("voice.polyphony");
  check(polyphony != nullptr, "the engine has voice.polyphony");
  long long seq = 2000;
  if (polyphony && page_row) {
    // Each preset's own polyphony, read from a probe engine of the same build, not through the plug-in. Every bank
    // preset asks for 16 on 1ad270a, so the cap's other side (8 or fewer kept) is held in bridge_test, on the rule.
    int above = -1, counted = 0;
    for (int i = 0; i < kBankSize; ++i) {
      auto probe = horde::make_engine();
      if (!probe || !probe->prepare(44100, 64) || !probe->load_state(kBank[i].state).ok) continue;
      const double count = polyphony->lo + std::round(probe->param_v(polyphony->id) * double(polyphony->steps - 1));
      if (count > 8) {
        ++counted;
        if (above < 0) above = i;
      }
    }
    std::printf("     %d of %d bank presets ask for more than 8 voices\n", counted, kBankSize);
    const double eight = v_of_count(*polyphony, 8);
    check(above >= 0, "the bank has a preset above 8 voices");
    if (above >= 0) {
      const std::string frame = send_until_acked(p.plugin, bridge, seq, "\"type\":\"preset\",\"index\":" + std::to_string(above));
      check(bridge->engine_v(p.plugin, polyphony->id) == eight && param_in(frame, "voice.polyphony") == eight,
            std::string(kBank[above].name) + ": a preset above 8 voices loads at 8, in the engine and in the frame that completes the load");
    }
    {
      // A polyphony chosen by hand and saved stands through a load, below the cap and above it.
      for (int count : {6, 12}) {
        char chunk[160];
        std::snprintf(chunk, sizeof chunk, "horde-engine-preview 2\npreset %d\n%u %.17g\n", chunk_of_preset(above), polyphony->id, v_of_count(*polyphony, count));
        struct Buffer { std::string text; std::size_t read = 0; } buffer{chunk};
        clap_istream_t is{&buffer, [](const clap_istream_t* s, void* data, std::uint64_t size) -> std::int64_t {
          auto* b = static_cast<Buffer*>(s->ctx);
          const std::size_t n = std::min<std::size_t>(size, b->text.size() - b->read);
          std::memcpy(data, b->text.data() + b->read, n);
          b->read += n;
          return std::int64_t(n);
        }};
        p.state->load(p.plugin, &is);
        one_block(p.plugin);
        if (callback_requested) { callback_requested = false; p.plugin->on_main_thread(p.plugin); }
        one_block(p.plugin);
        check(bridge->engine_v(p.plugin, polyphony->id) == v_of_count(*polyphony, count),
              "a saved polyphony of " + std::to_string(count) + ", set by hand, stands through the load");
      }
    }
    const double twelve = v_of_count(*polyphony, 12);
    char body[160];
    std::snprintf(body, sizeof body, "\"type\":\"set\",\"values\":{\"voice.polyphony\":%.17g}", twelve);
    (void)send_until_acked(p.plugin, bridge, seq, body);
    check(bridge->engine_v(p.plugin, polyphony->id) == twelve, "polyphony set to 12 by hand stands in the engine");
    const int sounding = voices_for_chord(p.plugin, bridge, 12);
    std::printf("     a held 12-note chord at polyphony 12: %d voices sounding\n", sounding);
    check(sounding == 12, "and a held 12-note chord sounds 12 voices");
    (void)send_until_acked(p.plugin, bridge, seq, "\"type\":\"plugin\",\"voices\":4");
    check(bridge->engine_v(p.plugin, polyphony->id) == twelve, "an old page's Voices message is acknowledged and changes nothing");
  }

  // ---- The full-row mapping audit ----
  {
    int passed = 0;
    const std::vector<std::string> failed = audit_rows(p.plugin, bridge, seq, passed);
    std::string list;
    for (const auto& key : failed) list += " " + key;
    std::printf("     mapping audit: %d of %d rows read back exactly%s%s\n", passed, engine_rows, failed.empty() ? "" : "; failed:", list.c_str());
    check(failed.empty() && passed == engine_rows, "every engine row set through the bridge reads back its exact v in the engine and the next frame");
    (void)send_until_acked(p.plugin, bridge, seq, "\"type\":\"preset\",\"index\":" + std::to_string(presets[0]));   // a load puts every row back
  }

  // ---- Every row automatable through the host (B632) ----
  {
    int passed = 0;
    const std::vector<std::string> failed = audit_host(p.plugin, p.params, bridge, 0, passed);
    std::string list;
    for (const auto& key : failed) list += " " + key;
    std::printf("     host automation: %d of %d rows read back exactly%s%s\n", passed, engine_rows, failed.empty() ? "" : "; failed:", list.c_str());
    check(failed.empty() && passed == engine_rows, "every engine row set by a host param event reads back in the engine, the host and the frame");
    int shifted_passed = 0;
    const std::vector<std::string> shifted = audit_host(p.plugin, p.params, bridge, 1, shifted_passed);
    check(!shifted.empty(), "control: with each event sent to the next id, the host audit fails " + std::to_string(shifted.size()) + " rows");
    (void)send_until_acked(p.plugin, bridge, seq, "\"type\":\"preset\",\"index\":" + std::to_string(presets[0]));
  }

  // ---- Pitch bend and the bank's glide (B632) ----
  const int glider = find_preset("Smoke lead");
  const double glide_s = glider >= 0 ? kBank[glider].glide_s : 0;
  check(glider >= 0 && glide_s > 0, "Smoke lead carries a glide time from B.1 (" + std::to_string(glide_s) + " s)");
  {
    (void)send_until_acked(p.plugin, bridge, seq, "\"type\":\"preset\",\"index\":" + std::to_string(glider));   // a fresh engine: nothing to glide from
    double centred = NAN, sounding = NAN;
    const double bent = bent_pitch(p.plugin, bridge, &centred, &sounding);
    const double f60 = ref_twelve_tet(60);
    std::printf("     bend: pitch input %.6f Hz bent, %.6f Hz centred; sounding pitch %.6f Hz bent\n", bent, centred, sounding);
    check(bent == f60 * std::pow(2.0, 2.0 / 12.0), "a full MIDI pitch bend reaches the note's pitch input at +2 semitones exactly");
    check(centred == f60, "and the centre brings it back to its 12-TET pitch exactly");
  }
  if (glider >= 0) {
    (void)send_until_acked(p.plugin, bridge, seq, "\"type\":\"preset\",\"index\":" + std::to_string(glider));
    constexpr int kSamples = 3000;
    const std::vector<double> seen = glide_run(p.plugin, bridge, kSamples);
    const double rate = 44100;
    const RefNote a{0, ref_twelve_tet(60), 0};
    const RefNote b{500, ref_twelve_tet(64), ref_law(a, 500, rate, glide_s)};
    const RefNote c{1000, ref_twelve_tet(67), ref_law(b, 1000, rate, glide_s)};
    const RefNote wrong{1000, ref_twelve_tet(67), ref_law(a, 1000, rate, glide_s)};   // from the first note, not the latest
    std::vector<double> want, linear, from_wrong;
    for (int k = 0; k < kSamples; ++k) {
      want.push_back(ref_law(c, 1000 + k, rate, glide_s));
      from_wrong.push_back(ref_law(wrong, 1000 + k, rate, glide_s));
      const double x = std::min(1.0, (k / rate) / glide_s);
      linear.push_back(double(float(c.from + (c.f - c.from) * x)));
    }
    const long miss = first_miss(seen, want);
    std::printf("     glide: C (67) from B (64, gliding from 60) over %d samples: first difference %ld; %.6f Hz -> %.6f Hz\n", kSamples, miss, seen.front(), seen.back());
    check(miss < 0, "a note glides by 10.3's law, every sample within " + std::to_string(kGlideCents) + " cents, from the most recently started note");
    check(first_miss(seen, linear) >= 0, "control: a linear glide reads as different");
    check(first_miss(seen, from_wrong) >= 0, "control: a glide from the wrong note (the first, not the latest) reads as different");

    (void)send_until_acked(p.plugin, bridge, seq, "\"type\":\"preset\",\"index\":" + std::to_string(glider));
    std::vector<double> chord[3];
    chord_run(p.plugin, bridge, 2000, chord);
    const RefNote n1{0, ref_twelve_tet(60), 0};
    const RefNote n2{0, ref_twelve_tet(64), ref_law(n1, 0, rate, glide_s)};
    const RefNote n3{0, ref_twelve_tet(67), ref_law(n2, 0, rate, glide_s)};
    std::vector<double> want1, want2, want3;
    for (int k = 0; k < 2000; ++k) {
      want1.push_back(ref_law(n1, k, rate, glide_s));
      want2.push_back(ref_law(n2, k, rate, glide_s));
      want3.push_back(ref_law(n3, k, rate, glide_s));
    }
    check(first_miss(chord[0], want1) < 0 && first_miss(chord[1], want2) < 0 && first_miss(chord[2], want3) < 0,
          "a chord: its first note on pitch, each later note gliding from the one before it (round 49)");
  }

  // ---- The output tap (GN-4, B632) ----
  {
    bool loud = false;
    int points = 0;
    const long miss = scope_miss(p.plugin, bridge, seq, &loud, &points);
    std::printf("     scope: %d points; first difference from the output %ld\n", points, miss);
    check(points == 128 && miss < 0 && loud, "the scope's window is the plug-in's own output, sample for sample, while a chord sounds");
  }

  // Silence is skipped (OU-4): a released chord's tail ends, and the blocks after it must be counted as skipped.
  {
    (void)play(p, presets[0], {512});
    float l[512], r[512];
    bool zero = true;
    for (int b = 0; b < 2000; ++b) {
      Events none;
      process(p.plugin, none, l, r, 512);
      for (int i = 0; i < 512 && b > 1900; ++i) zero = zero && l[i] == 0 && r[i] == 0;
    }
    check(zero, "after the tail, the output is exact zero");
    check(has(bridge->frame(p.plugin), "\"observe\":{\"sounding\":false,\"voices\":[]"), "a frame during silence claims no sound");
  }
  // Control: the same frame reads sound while a chord plays, or the check above couldn't fail.
  {
    float l[512], r[512];
    Events chord;
    for (int k = 0; k < 4; ++k) chord.note(true, 0, 900 + k, kChord[k], kVelocity);
    process(p.plugin, chord, l, r, 512);
    for (int b = 0; b < 8; ++b) {
      Events none;
      process(p.plugin, none, l, r, 512);
    }
    bridge->receive(p.plugin, "{\"type\":\"want\",\"seq\":900,\"osc\":[1],\"members\":true}");
    Events none;
    process(p.plugin, none, l, r, 512);
    const std::string frame = bridge->frame(p.plugin);
    check(has(frame, "\"observe\":{\"sounding\":true,\"voices\":[{"), "control: a frame while a chord plays claims sound");
    check(has(frame, "\"notes\":{\"key\":60,\"vel\":0.85") && has(frame, "\"gate\":true"), "its voices carry their notes from the plug-in's own events");
    check(has(frame, "\"phases\":[") && has(frame, "null]}"), "members ride when `want` asks, and an oscillator it didn't name is null");
    Events off;
    for (int k = 0; k < 4; ++k) off.note(false, 0, 900 + k, kChord[k], 0);
    process(p.plugin, off, l, r, 512);
    for (int b = 0; b < 2000; ++b) {
      Events quiet;
      process(p.plugin, quiet, l, r, 512);
    }
    check(has(bridge->frame(p.plugin), "\"sounding\":false"), "and once its tail has ended, no sound again");
  }
  // ---- The morph (B636): GUI 3's Morph page drives the clean room's own resolver, whose events reach the engine ----
  if (horde::find_param("osc1.detune") && horde::find_param("osc1.octave") && horde::find_param("out.level")) {
    long long mseq = 30000;
    const Corners corners = test_corners();
    const int preset = presets[0];
    // The fade's offline side plays no routes and no glide (one note), so it takes a smoke preset without routes.
    int fade_preset = -1;
    for (int i : presets)
      if (fade_preset < 0 && i >= 0 && !*kBank[i].mod) fade_preset = i;

    // Morph off is the plug-in as it was: corners B to D and the position are silent and frozen (D.2, ADR-319).
    {
      morph_reset(p.plugin, bridge, mseq);
      fresh(p, preset);
      post_corners(p.plugin, bridge, mseq, corners);   // corner A is the sound while off: its edit is an edit of the sound
      post(p.plugin, bridge, mseq, "\"type\":\"position\",\"x\":1,\"y\":1");
      post(p.plugin, bridge, mseq, "\"type\":\"morph\",\"settings\":{\"morph.law\":0,\"morph.glide\":0}");
      // So the reference is corner A's test values set as plain edits.
      const auto off = settle_and_play(p.plugin);
      const auto plain = corner_reference(p, bridge, mseq, preset, corners, 0);
      check(first_difference(off, plain) == off.size() && peak(off) > 0,
            "morph off: with B to D edited and the pad at D, the sound is corner A's as plain edits, bit for bit");
      const auto on = corner_morphed(p, bridge, mseq, preset, corners, 3, 0.5);
      check(first_difference(on, plain) != on.size(), "control: the morph on at D reads as different");
    }

    // At each exact corner, the morphed output is that corner played with the morph off (SB-10), under Quantum and Blend.
    for (const double law : {0.5, 0.0}) {
      const char* name = law == 0 ? "Blend" : "Quantum";
      std::vector<float> reference[4];
      for (int k = 0; k < 4; ++k) reference[k] = corner_reference(p, bridge, mseq, preset, corners, k);
      bool exact = true;
      std::string misses;
      for (int k = 0; k < 4; ++k) {
        const auto morphed = corner_morphed(p, bridge, mseq, preset, corners, k, law);
        const std::size_t at = first_difference(morphed, reference[k]);
        if (at != morphed.size() || peak(morphed) == 0) { exact = false; misses += " " + std::string(1, char('A' + k)) + "@" + std::to_string(at); }
        if (k == 0) check(first_difference(morphed, reference[1]) != morphed.size(), std::string("control: under ") + name + ", corner A's render differs from corner B's");
      }
      check(exact, std::string("under ") + name + ", each exact corner sounds as that corner with the morph off, bit for bit" + misses);
    }

    // MO-9: under Blend the engine's value of a Morphable key is the blend of its corners at the pad's weights.
    {
      const double got = blend_at(p, bridge, mseq, preset, 0.25, 0.75), want = mo9(corners.detune, 0.25, 0.75);
      std::printf("     osc1.detune at (0.25, 0.75): engine %.17g, MO-9 %.17g\n", got, want);
      check(got == want, "moving the pad sets a Morphable key to MO-9's blend of its corners (osc1.detune at (0.25, 0.75))");
      check(got != mo9(corners.detune, 0.75, 0.25), "control: the blend at the transposed position reads as different");
      post(p.plugin, bridge, mseq, "\"type\":\"position\",\"x\":0.5,\"y\":0.25");
      blocks_of(p.plugin, 1, 256);
      const double moved = bridge->engine_v(p.plugin, horde::find_param("osc1.detune")->id);
      check(moved == mo9(corners.detune, 0.5, 0.25) && moved != got, "and moving it again follows the pad (0.5, 0.25)");
    }

    // MO-26 (B639): a source on in corner A only fades as the pad walks to B. The frame's heard level falls, and the
    // output is bit-identical to an engine and resolver driven offline by the same inputs (fade_offline).
    if (fade_preset >= 0) {
      const Fade heard = fade_plugin(p, bridge, mseq, fade_preset);
      const std::vector<float> offline_fade = fade_offline(fade_preset);
      const double start = heard.levels.front(), middle = heard.levels[kFadeBlocks / 2], end = heard.levels.back();
      std::printf("     osc 1's heard level as the pad walks A to B: %.6f, %.6f at the middle, %.6f at the end (%s)\n", start, middle, end, kBank[fade_preset].name);
      check(start > middle && middle > end, "a source on in corner A only fades as the pad moves away: the frame's heard level falls (IF-10, MO-26)");
      const std::size_t at = first_difference(heard.out, offline_fade);
      check(!offline_fade.empty() && at == heard.out.size() && peak(heard.out) > 0,
            "and the output is bit-identical to the engine and resolver driven offline by the same inputs" + (at == heard.out.size() ? std::string() : " (first difference at value " + std::to_string(at) + ")"));
      check(first_difference(heard.out, fade_plugin(p, bridge, mseq, presets[1] == fade_preset ? presets[0] : presets[1]).out) != heard.out.size(),
            "control: another preset's fade reads as different");
    } else {
      check(false, "none of the smoke presets is free of routes: the fade's offline reference has no preset to play");
    }

    // B639: morph.x and morph.y are host parameters (IF-11); host events move the resolution as the page's pad does.
    {
      const clap_id x = host_id(p, "morph.x"), y = host_id(p, "morph.y");
      const double got = host_xy(p, bridge, mseq, preset, 0.25, 0.75);
      double hx = NAN, hy = NAN;
      p.params->get_value(p.plugin, x, &hx);
      p.params->get_value(p.plugin, y, &hy);
      check(x != CLAP_INVALID_ID && y != CLAP_INVALID_ID && got == mo9(corners.detune, 0.25, 0.75) && hx == 0.25 && hy == 0.75,
            "morph.x and morph.y set as host parameters move the resolution to MO-9's blend there, and read back");
      check(got != corners.detune[0], "control: the resolution left corner A");
    }

    // MO-21 to MO-23 (B639): a waypoint bends the blend at its position.
    {
      const double plain = pinned(p, bridge, mseq, preset, "[]");
      const double bent = pinned(p, bridge, mseq, preset, "[{\"x\":0.5,\"y\":0.5,\"v\":" + num17(kPin) + "}]");
      std::printf("     osc1.detune at the centre: %.17g plain, %.17g with a waypoint of %.17g there\n", plain, bent, kPin);
      check(plain == mo9(corners.detune, 0.5, 0.5), "control: with no waypoints the centre is MO-9's blend");
      check(bent != plain && std::fabs(bent - kPin) < std::fabs(plain - kPin), "a waypoint changes the blend at its position, toward its value");
      std::string nine = "[";
      for (int i = 0; i < 9; ++i) nine += std::string(i ? "," : "") + "{\"x\":" + num17(0.1 + 0.08 * i) + ",\"y\":0.5,\"v\":0.5}";
      const double refused = pinned(p, bridge, mseq, preset, nine + "]");
      post(p.plugin, bridge, mseq, "\"type\":\"want\",\"osc\":[],\"members\":false,\"morph\":true");
      const std::string m = morph_of(send_until_acked(p.plugin, bridge, mseq, "\"type\":\"hello\""));
      check(refused == plain && number_after(m, "refusedWaypoints") >= 1, "a list of nine is refused whole (MO-21): the blend stays, and the frame counts it");
      post(p.plugin, bridge, mseq, "\"type\":\"want\",\"osc\":[1,2],\"members\":false");
    }

    // Reported, never gating: what the morph costs here. While it is on, spans are cut at every control interval (as
    // for a routed preset), so this is the price of that cut plus the resolver, on this machine under its load now.
    {
      const auto cost = [&](bool on) {
        morph_reset(p.plugin, bridge, mseq);
        fresh(p, preset);
        if (on) {
          post_corners(p.plugin, bridge, mseq, corners);
          post(p.plugin, bridge, mseq, "\"type\":\"morph\",\"settings\":{\"morph.law\":0.5,\"morph.on\":1}");
          post(p.plugin, bridge, mseq, "\"type\":\"position\",\"x\":0.4,\"y\":0.4");
        }
        blocks_of(p.plugin, 4);
        const auto t0 = std::chrono::steady_clock::now();
        (void)settle_and_play(p.plugin);
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      };
      const double off = cost(false), on = cost(true);
      std::printf("     cost of the chord and its tail, morph off %.3f s, on and still (Quantum) %.3f s: %+.0f %%\n", off, on, 100 * (on / off - 1));
    }

    // The page's morph messages reach the morph system, are acknowledged, and come back in the frame's `morph`.
    {
      (void)blend_at(p, bridge, mseq, preset, 0.25, 0.75);
      post(p.plugin, bridge, mseq, "\"type\":\"want\",\"osc\":[],\"members\":false,\"morph\":true");
      std::string frame = send_until_acked(p.plugin, bridge, mseq, "\"type\":\"hello\"");   // a LOAD: everything again
      std::string m = morph_of(frame);
      check(number_after(m, "x") == 0.25 && number_after(m, "y") == 0.75 && number_after(m, "morph.on") == 1 && number_after(m, "morph.law") == 0,
            "with want.morph the frame carries the position and D.2's settings as the morph system holds them");
      check(number_after(corner_in(m, 2), "osc1.detune") == corners.detune[2] && number_after(m, "osc1.detune", m.find("\"heard\":")) == bridge->engine_v(p.plugin, horde::find_param("osc1.detune")->id),
            "and the corners, and what the engine holds now (`heard`)");
      check(!has(morph_of(bridge->frame(p.plugin)), "\"settings\":{"), "the settings ride only when they changed");

      const long long modes_seq = mseq + 1;
      post(p.plugin, bridge, mseq, "\"type\":\"modes\",\"modes\":{\"osc1.octave\":\"quantum\"},\"counts\":{\"out.level\":2}");
      check(ack_of(bridge->frame(p.plugin)) < modes_seq, "control: before a block runs, the modes message isn't acknowledged");
      blocks_of(p.plugin, 1, 256);
      frame = bridge->frame(p.plugin);
      m = morph_of(frame);
      check(ack_of(frame) >= modes_seq && has(m, "\"modes\":{\"osc1.octave\":\"quantum\"}") && has(m, "\"counts\":{\"out.level\":2}"),
            "modes: acknowledged, and the frame carries each key's mode and count");

      const double before = bridge->engine_v(p.plugin, horde::find_param("osc1.detune")->id);
      post(p.plugin, bridge, mseq, "\"type\":\"corner\",\"index\":3,\"values\":{\"osc1.detune\":0.0625}");
      blocks_of(p.plugin, 1, 256);
      double edited[4] = {corners.detune[0], corners.detune[1], corners.detune[2], 0.0625};
      const double after = bridge->engine_v(p.plugin, horde::find_param("osc1.detune")->id);
      check(after != before && after == mo9(edited, 0.25, 0.75) && number_after(corner_in(morph_of(bridge->frame(p.plugin)), 3), "osc1.detune") == 0.0625,
            "corner: an edit of corner D reaches the resolver (the blend moves) and the frame");

      const std::uint64_t dropped_before = std::uint64_t(number_after(morph_of(bridge->frame(p.plugin)), "dropped"));
      post(p.plugin, bridge, mseq, "\"type\":\"set\",\"values\":{\"osc1.detune\":0.99}");
      blocks_of(p.plugin, 1, 256);
      check(bridge->engine_v(p.plugin, horde::find_param("osc1.detune")->id) == after &&
                std::uint64_t(number_after(morph_of(bridge->frame(p.plugin)), "dropped")) == dropped_before + 1,
            "while the morph is on, an edit of a key it resolves is refused and counted: the resolver is its only source (IF-12)");
      const horde::ParamInfo* poly = horde::find_param("voice.polyphony");
      post(p.plugin, bridge, mseq, "\"type\":\"set\",\"values\":{\"voice.polyphony\":" + num17(v_of_count(*poly, 6)) + "}");
      blocks_of(p.plugin, 1, 256);
      check(bridge->engine_v(p.plugin, poly->id) == v_of_count(*poly, 6), "control: a Device key (voice.polyphony) still takes the edit");

      post(p.plugin, bridge, mseq, "\"type\":\"save\",\"index\":1");
      check(!has(corner_in(morph_of(bridge->frame(p.plugin)), 1), "osc1.detune"), "control: before a block runs, corner B hasn't changed");
      blocks_of(p.plugin, 1, 256);
      check(number_after(corner_in(morph_of(bridge->frame(p.plugin)), 1), "osc1.detune") == after,
            "save: Save current sound writes what the engine holds into corner B (MO-25)");

      post(p.plugin, bridge, mseq, "\"type\":\"morph\",\"settings\":{\"morph.on\":0}");
      blocks_of(p.plugin, 1, 256);
      frame = bridge->frame(p.plugin);
      check(bridge->engine_v(p.plugin, horde::find_param("osc1.detune")->id) == corners.detune[0], "morph off hands over to the audible corner A (MO-20)");
      post(p.plugin, bridge, mseq, "\"type\":\"morph\",\"settings\":{\"morph.audible\":0.6666666666666666}");
      blocks_of(p.plugin, 1, 256);
      frame = bridge->frame(p.plugin);
      check(bridge->engine_v(p.plugin, horde::find_param("osc1.detune")->id) == corners.detune[2] && param_in(frame, "osc1.detune") == corners.detune[2],
            "and choosing corner C to hear while off plays C's, which the page hears as the sound's value");
      post(p.plugin, bridge, mseq, "\"type\":\"want\",\"osc\":[1,2],\"members\":false");
      blocks_of(p.plugin, 1, 256);
      check(!has(bridge->frame(p.plugin), ",\"morph\":"), "control: without want.morph the frame carries no morph member");
    }

    // State: the corners, the position, the settings and the modes save with the plug-in and load back.
    {
      double before = NAN;
      std::string chunk;
      const double after = through_state(p, bridge, mseq, preset, presets[1], &before, &chunk);
      std::printf("     a four-corner state chunk (3 keys apart per corner, the morph on, 2 modes): %zu bytes\n", chunk.size());
      check(has(chunk, "horde-engine-preview 4\n") && has(chunk, "morph position 0.25 0.75\n"), "the chunk carries the morph (version 4)");
      check(before == mo9(corners.detune, 0.25, 0.75), "control: before the save the engine holds the blend");
      check(after == before, "after another preset and a load, the engine holds the same blend: corners, settings and position came back");
      // A frame carries only what changed since the page last heard it; a hello is a LOAD and resends everything.
      post(p.plugin, bridge, mseq, "\"type\":\"want\",\"osc\":[],\"members\":false,\"morph\":true");
      const std::string m = morph_of(send_until_acked(p.plugin, bridge, mseq, "\"type\":\"hello\""));
      check(number_after(m, "x") == 0.25 && number_after(m, "y") == 0.75 && has(m, "\"modes\":{\"osc1.octave\":\"quantum\"}") &&
                number_after(corner_in(m, 2), "osc1.detune") == corners.detune[2],
            "and the frame shows the loaded corners, position and modes");
      check(chunk.size() < 8192, "the four-corner chunk stays small");
      std::string untouched;
      morph_reset(p.plugin, bridge, mseq);
      fresh(p, preset);
      blocks_of(p.plugin, 1, 256);
      check(save_to(p, untouched) && has(untouched, "horde-engine-preview 2\n") && !has(untouched, "morph"), "a patch that never touched the morph saves the version-2 chunk");

      // Version 4: waypoints, their law and a lock save and load back (B639).
      double pinned_before = NAN;
      std::string pinned_chunk;
      const double pinned_after = through_state(p, bridge, mseq, preset, presets[1], &pinned_before, &pinned_chunk, true);
      std::printf("     with a waypoint, the TIN law and a lock: %zu bytes\n", pinned_chunk.size());
      check(has(pinned_chunk, "horde-engine-preview 4\n") && has(pinned_chunk, "morph waypoints ") && has(pinned_chunk, "morph waypointlaw tin 0\n") &&
                has(pinned_chunk, "morph lock "),
            "the version-4 chunk carries the waypoints, the law and the lock");
      check(pinned_before != mo9(corners.detune, 0.25, 0.75), "control: before the save the waypoint bends the blend at the pad");
      check(pinned_after == pinned_before, "after another preset and a load the engine holds the same bent blend: the waypoints and law came back");
      post(p.plugin, bridge, mseq, "\"type\":\"want\",\"osc\":[],\"members\":false,\"morph\":true");
      const std::string pm = morph_of(send_until_acked(p.plugin, bridge, mseq, "\"type\":\"hello\""));
      check(has(pm, "\"waypoints\":{\"osc1.detune\":[[0.5,0.5,0.9375]]}") && has(pm, "\"waypointLaw\":{\"law\":\"tin\",\"clamp\":false}") &&
                has(pm, "\"locks\":{\"osc1.octave\":[0.5,-0.25,0.125]}"),
            "and the frame shows them");
      post(p.plugin, bridge, mseq, "\"type\":\"want\",\"osc\":[1,2],\"members\":false");
      post(p.plugin, bridge, mseq, "\"type\":\"want\",\"osc\":[1,2],\"members\":false");
      morph_reset(p.plugin, bridge, mseq);
      blocks_of(p.plugin, 1, 256);
    }
  } else {
    check(false, "the engine lacks osc1.detune, osc1.octave or out.level: the morph's checks did not run");
  }

  // The log the human's Live sessions leave for the lead.
  p.plugin->on_main_thread(p.plugin);
  p.plugin->stop_processing(p.plugin);
  p.plugin->deactivate(p.plugin);
  const std::string log_dir = std::string(home) + "/Library/Logs/" + preview::identity::kIdentity.logFolder;
  const std::string list = "ls " + log_dir + "/session-*.tsv > /dev/null 2>&1";
  check(std::system(list.c_str()) == 0, "the session log is written");
  // Must read above zero: the silent blocks above were skipped. The control is the plant, which never goes silent
  // in this test because it is only played, then destroyed.
  const std::string idle = "grep -q -E 'idle blocks skipped [1-9]' " + log_dir + "/session-*.tsv";
  check(std::system(idle.c_str()) == 0, "silent blocks are skipped, not rendered (OU-4), and the log counts them");
  const std::string show = "cat " + log_dir + "/session-*.tsv | head -8";
  std::fflush(stdout);
  (void)std::system(show.c_str());
  p.plugin->destroy(p.plugin);

  // B642: each overrun on its own line, with the per-preset totals kept as they were.
  {
    const OverrunLines o = overrun_lines(argv[1], presets[0]);
    check(o.summary > 0 && o.lines == o.summary,
          "every overrun the totals count has its own line in the session log (" + std::to_string(o.lines) + " of " + std::to_string(o.summary) + ")");
    check(o.ordered && o.frames_ok && o.unison_ok && o.moving > 0 && o.still > 0,
          "each line holds its time (in order), the preset, the block size, the morph's state (" + std::to_string(o.moving) + " moving, " +
              std::to_string(o.still) + " still) and both unison counts as the engine holds them");
  }

  demo_checks(argv[1], argc > 2 ? argv[2] : nullptr, argc > 3 ? argv[3] : nullptr, presets[1]);

  if (argc > 2) {
    const OverrunLines dropped = overrun_lines(argv[2], presets[0]);
    check(dropped.summary > 0 && dropped.lines != dropped.summary, "control: a build that counts overruns but never records them reads as missing lines");
    Loaded plant;
    check(plant.open(argv[2]), "the plant build loads");
    const auto heard = play(plant, routed, {128});
    const auto reference = offline(routed);
    check(first_difference(heard, reference) == heard.size(), "control: a build that plays no mapping is the engine's render on the mapped preset");
    const auto* plant_bridge = static_cast<const preview_bridge_ext*>(plant.plugin->get_extension(plant.plugin, kPreviewBridgeExt));
    if (plant_bridge && polyphony) {
      long long plant_seq = 0;
      char body[160];
      std::snprintf(body, sizeof body, "\"type\":\"set\",\"values\":{\"voice.polyphony\":%.17g}", v_of_count(*polyphony, 12));
      (void)send_until_acked(plant.plugin, plant_bridge, plant_seq, body);
      const int sounding = voices_for_chord(plant.plugin, plant_bridge, 12);
      check(sounding != 12, "control: with the old Voices limit of 4 put back, the 12-note chord sounds " + std::to_string(sounding) + ", not 12");
      double centred = NAN, heard = NAN;
      const double bent = bent_pitch(plant.plugin, plant_bridge, &centred, &heard);
      check(!(bent == ref_twelve_tet(60) * std::pow(2.0, 2.0 / 12.0)), "control: with bends dropped, the note's pitch never reaches +2 semitones");
      bool loud = false;
      int points = 0;
      check(scope_miss(plant.plugin, plant_bridge, plant_seq, &loud, &points) >= 0 && loud, "control: a frozen tap misses the output while a chord sounds");
      double before = NAN;
      std::string chunk;
      const double after = through_state(plant, plant_bridge, plant_seq, presets[0], presets[1], &before, &chunk);
      check(before == mo9(test_corners().detune, 0.25, 0.75) && after != before,
            "control: a chunk that forgets the morph loads without it (the plant's morph worked before the save)");
      int fade_preset = -1;
      for (int i : presets)
        if (fade_preset < 0 && i >= 0 && !*kBank[i].mod) fade_preset = i;
      if (fade_preset >= 0) {
        const Fade dropped = fade_plugin(plant, plant_bridge, plant_seq, fade_preset);
        const std::vector<float> offline_fade = fade_offline(fade_preset);
        check(!(dropped.levels.back() < dropped.levels.front()) && first_difference(dropped.out, offline_fade) != dropped.out.size(),
              "control: with the resolver's levels dropped, no level falls and the output misses the offline fade");
      }
    }
    plant.plugin->stop_processing(plant.plugin);
    plant.plugin->deactivate(plant.plugin);
    plant.plugin->destroy(plant.plugin);
  } else {
    check(false, "the plant build was not given, so its control did not run");
  }
  if (argc > 3) {
    Loaded shifted;
    check(shifted.open(argv[3]), "the shifted-key-map plant loads");
    const auto* shifted_bridge = static_cast<const preview_bridge_ext*>(shifted.plugin->get_extension(shifted.plugin, kPreviewBridgeExt));
    if (shifted_bridge) {
      long long shifted_seq = 0;
      bool loud = false;
      int points = 0;
      // Before the audit below, which leaves this plant's rows scrambled and may silence it.
      check(scope_miss(shifted.plugin, shifted_bridge, shifted_seq, &loud, &points) >= 0 && loud,
            "control: a tap that hears silence while a chord sounds misses the output");
      int passed = 0;
      const std::vector<std::string> failed = audit_rows(shifted.plugin, shifted_bridge, shifted_seq, passed);
      check(!failed.empty(), "control: with the key map one row off, the mapping audit fails " + std::to_string(failed.size()) + " rows");
    }
    shifted.plugin->stop_processing(shifted.plugin);
    shifted.plugin->deactivate(shifted.plugin);
    shifted.plugin->destroy(shifted.plugin);
  } else {
    check(false, "the shifted-key-map plant was not given, so the audit's control did not run");
  }
  if (argc > 4) {
    Loaded still;
    check(still.open(argv[4]), "the dropped-position plant loads");
    const auto* still_bridge = static_cast<const preview_bridge_ext*>(still.plugin->get_extension(still.plugin, kPreviewBridgeExt));
    if (still_bridge) {
      long long still_seq = 0;
      const double got = blend_at(still, still_bridge, still_seq, presets[0], 0.25, 0.75);
      check(got == test_corners().detune[0] && got != mo9(test_corners().detune, 0.25, 0.75),
            "control: with position messages dropped, the pad moves nothing and the key stays at corner A's value");
      const double hosted = host_xy(still, still_bridge, still_seq, presets[0], 0.25, 0.75);
      check(hosted == test_corners().detune[0], "control: and morph.x and morph.y set by the host move nothing either");
    }
    still.plugin->stop_processing(still.plugin);
    still.plugin->deactivate(still.plugin);
    still.plugin->destroy(still.plugin);
  } else {
    check(false, "the dropped-position plant was not given, so the pad's control did not run");
  }

  // B714: the rack, generated from each build's hello.slots: the default plug-in, then the test configuration, whose
  // third module arrived by data alone, and its must-fail twin with one `if (module == ...)` planted in state_save.
  const char* norack = argc > 5 ? argv[5] : nullptr;
  rack_checks(argv[1], norack, argc > 6 ? argv[6] : nullptr, argc > 3 ? argv[3] : nullptr, argc > 8 ? argv[8] : nullptr, "default", engine_rows);
  refusal_checks(argv[1], argc > 7 ? argv[7] : nullptr);
  host_session_log_checks(argv[1]);
  module_behaviour_checks(argv[1], norack, argc > 6 ? argv[6] : nullptr, argc > 12 ? argv[12] : nullptr);
  corner_checks(argv[1], argc > 11 ? argv[11] : nullptr);
  {
    const auto at = [&](int i) { return argc > i ? argv[i] : nullptr; };
    preset_load_checks(argv[1], norack, S2Plants{at(13), at(14), at(15), at(16), at(17), at(18), at(19), at(20), at(21), at(22), at(23), at(24), at(25), at(26), at(27), at(28), at(29),
                                                at(30), at(31), at(32), at(33), at(34), at(35), at(36), at(37), at(38), at(39), at(40), at(41), at(42), at(43),
                                                at(44), at(45), at(46), at(47), at(48), at(49), at(50), at(51), at(52)});
  }
  migration_checks(argv[1], nullptr, std::getenv("HORDE_PREVIEW_ENGINE") ? std::getenv("HORDE_PREVIEW_ENGINE") : "?");
  std::vector<std::string> clean_failed;
  const int held_default = held_compared;   // the default build's comparisons; the rest are the test configuration's
  if (argc > 9) {
    const std::size_t from = failed_checks.size();
    rack_checks(argv[9], norack, argc > 6 ? argv[6] : nullptr, nullptr, nullptr, "test configuration", engine_rows);
    clean_failed.assign(failed_checks.begin() + std::ptrdiff_t(from), failed_checks.end());
  } else {
    check(false, "the test configuration (a third module by data alone) was not given, so its generated checks did not run");
  }
  // S2 round 6 (critic finding): every check above that holds its FX across a preset change (Loaded::hold_fx) plays the
  // rack it set up, not only one that reads the same host values: the save after the re-send block writes the fx lines
  // the save before the change wrote, units at %.17g, every time. Its control is the same save made just before that
  // block, after the load made the rack dry: it must differ, or the comparison could not see a difference at all.
  // Round 7 (reviewer finding): judged here, after the test configuration's clean run, which counted its comparisons
  // after this verdict when it stood before it; the planted-branch run below is `controlling` and counts none.
  check(held_compared > 0 && held_differed == 0,
        "S2: each check that holds its FX across a preset change plays the rack it set up: after the re-send a save's fx lines, units included, are those before the change (" +
            std::to_string(held_compared - held_differed) + " of " + std::to_string(held_compared) + ")");
  check(held_default > 0 && held_compared > held_default,
        "S2: ... and those comparisons cover the default build (" + std::to_string(held_default) + ") and the test configuration (" + std::to_string(held_compared - held_default) + ")");
  if (held_differed) std::printf("     first difference:\n%s", held_first_difference.c_str());
  check(held_wiped > 0, "control: ... and the same save just before the re-send differs (" + std::to_string(held_wiped) + " of " + std::to_string(held_compared) +
                            "), so the comparison can see a rack that is not the one set up");
  if (argc > 10) {
    // The planted branch drops one module's record from every save. Run with the clean test configuration's very
    // arguments; the control fires on the failures it ADDS to the clean run's (named in the line), never on a failure
    // both share, and its failures are judged here, not added to this run's count.
    const int before = failures;
    const std::size_t from = failed_checks.size();
    controlling = true;
    rack_checks(argv[10], norack, argc > 6 ? argv[6] : nullptr, nullptr, nullptr, "test configuration", engine_rows);
    controlling = false;
    std::vector<std::string> added;
    for (std::size_t i = from; i < failed_checks.size(); ++i)
      if (std::find(clean_failed.begin(), clean_failed.end(), failed_checks[i]) == clean_failed.end()) added.push_back(failed_checks[i]);
    failed_checks.resize(from);
    failures = before;
    std::string named;
    for (const auto& a : added) named += "; " + a.substr(a.find(": ") + 2);
    check(!added.empty(), "control: the test configuration with one `if (module == ...)` planted fails generated checks the clean one passes (" +
                              std::to_string(added.size()) + named + ")");
  } else {
    check(false, "the planted-branch build was not given, so acceptance (1)'s must-fail control did not run");
  }

  master_checks(argv[1]);
  trip_verdict(argv[1]);
  return verdict("engine-preview smoke");
}
