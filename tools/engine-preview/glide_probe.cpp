// The glide through the built plug-in, as a host plays it: what glide_voice_check can't see, because it has no engine to
// say when a voice dies. Built on demand (preview-glide-probe) and run by hand after a change to the glide or to the
// shell's note path.
//   glide_probe <clap> [<preview-plant-capped> <preview-plant-refused-rings>]
// Without the two builds the last group, the notes an engine refuses, is not run, and the probe says so.
// Every phrase is rendered at blocks of 512, 64 and 37 and must be the same samples; the pitches are read from the
// engine's own voices. Each group ends with a control that must read as different.
#define main short_probe_main
#include "short_probe.cpp"
#undef main

#include <functional>

namespace {
struct Act {
  std::uint32_t at = 0;
  enum Kind { On, Off, Midi, Param } kind = On;
  int key = 60, id = -1;           // id: the host's note id
  int d0 = 0, d1 = 0, d2 = 0;      // Midi
  clap_id param = 0;
  double value = 0;
};
Act on(std::uint32_t at, int key, int id = -1) { return {at, Act::On, key, id}; }
Act off(std::uint32_t at, int key, int id = -1) { return {at, Act::Off, key, id}; }
Act midi(std::uint32_t at, int d0, int d1, int d2) { Act a; a.at = at; a.kind = Act::Midi; a.d0 = d0; a.d1 = d1; a.d2 = d2; return a; }
Act param(std::uint32_t at, clap_id id, double value) { Act a; a.at = at; a.kind = Act::Param; a.param = id; a.value = value; return a; }
using Score = std::vector<Act>;

struct Any { clap_event_note_t note; clap_event_midi_t midi; clap_event_param_value_t param; };
const clap_event_header_t* make(const Act& a, std::uint32_t time, Any& e) {
  if (a.kind == Act::Midi) {
    e.midi = {};
    e.midi.header = {sizeof e.midi, time, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI, 0};
    e.midi.data[0] = std::uint8_t(a.d0), e.midi.data[1] = std::uint8_t(a.d1), e.midi.data[2] = std::uint8_t(a.d2);
    return &e.midi.header;
  }
  if (a.kind == Act::Param) {
    e.param = {};
    e.param.header = {sizeof e.param, time, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0};
    e.param.param_id = a.param, e.param.note_id = -1, e.param.port_index = -1, e.param.channel = -1, e.param.key = -1, e.param.value = a.value;
    return &e.param.header;
  }
  e.note = {};
  e.note.header = {sizeof e.note, time, CLAP_CORE_EVENT_SPACE_ID, std::uint16_t(a.kind == Act::On ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0};
  e.note.note_id = a.id, e.note.key = std::int16_t(a.key), e.note.velocity = 0.8;
  return &e.note.header;
}

struct Setup { int preset; std::vector<std::pair<const char*, const char*>> text; std::vector<std::pair<const char*, double>> values; };
bool prepare(Host& h, const Setup& how) {
  Patch p;
  p.preset = how.preset;
  if (!put(h, p)) return false;
  h.limiter_out();   // it would hide a render past the trip guard's limit
  Events e;
  for (const auto& [name, text] : how.text) {
    double v = -1;
    if (!h.params->text_to_value(h.plugin, h.id(name), text, &v)) { std::printf("no text %s = %s\n", name, text); return false; }
    e.param(h.id(name), v);
  }
  for (const auto& [name, v] : how.values) e.param(h.id(name), v);
  h.activate();
  std::vector<float> l(64), r(64);
  h.process(e, l.data(), r.data(), 64);
  return true;
}
using Look = std::function<void(Host&, std::uint32_t)>;   // after each block, `at` its end
Audio render(Host& h, Score score, std::uint32_t frames, std::uint32_t block, const Look& look = {}) {
  std::stable_sort(score.begin(), score.end(), [](const Act& a, const Act& b) { return a.at < b.at; });
  Audio a;
  a.l.resize(frames);
  a.r.resize(frames);
  allocations = 0;
  std::size_t next = 0;
  std::vector<Any> held(score.size());
  for (std::uint32_t at = 0; at < frames; at += block) {
    const std::uint32_t n = std::min(block, frames - at);
    std::vector<const clap_event_header_t*> list;
    for (; next < score.size() && score[next].at < at + n; ++next) list.push_back(make(score[next], score[next].at - at, held[next]));
    const clap_input_events_t in{&list, [](const clap_input_events_t* q) { return std::uint32_t(static_cast<decltype(list)*>(q->ctx)->size()); },
                                 [](const clap_input_events_t* q, std::uint32_t i) { return (*static_cast<decltype(list)*>(q->ctx))[i]; }};
    const clap_output_events_t out{nullptr, [](const clap_output_events_t*, const clap_event_header_t*) { return true; }};
    float* channels[2] = {&a.l[at], &a.r[at]};
    clap_audio_buffer_t buffer{};
    buffer.data32 = channels;
    buffer.channel_count = 2;
    clap_process_t proc{};
    proc.frames_count = n;
    proc.audio_outputs = &buffer;
    proc.audio_outputs_count = 1;
    proc.in_events = &in;
    proc.out_events = &out;
    in_audio = true;
    h.plugin->process(h.plugin, &proc);
    in_audio = false;
    h.main_thread();
    if (look) look(h, at + n);
  }
  a.allocations = allocations;
  a.nonfinite = h.bridge->nonfinite(h.plugin);
  a.trip = h.bridge->trip(h.plugin);
  return a;
}
double pitch(Host& h, int id) {   // semitones, NaN when no voice plays it
  double played = 0, heard = 0;
  return h.bridge->note_pitch(h.plugin, id, &played, &heard) && played > 0 ? 69 + 12 * std::log2(played / 440) : NAN;
}
// The same phrase at three block sizes: the same samples, no allocation, nothing bad.
Audio blocks(const Setup& how, const char* what, const Score& score, std::uint32_t frames) {
  Audio first;
  for (std::uint32_t block : {512u, 64u, 37u}) {
    Host h;
    if (!prepare(h, how)) { say("blocks", false, what, "the patch didn't load"); return first; }
    Audio a = render(h, score, frames, block);
    if (a.allocations || a.nonfinite || !a.trip.empty()) say("clean", false, what, fmt("at %u: %ld allocations, %llu not finite, ", block, a.allocations, (unsigned long long)a.nonfinite) + a.trip);
    if (block == 512) { first = std::move(a); continue; }
    const long d = first_difference(first, a);
    say("blocks", d < 0 && peak_of(first) > 0.001, what, d < 0 ? fmt("512 and %u agree over %u samples, peak %.3f", block, frames, peak_of(first)) : fmt("512 and %u differ from sample %ld", block, d));
  }
  return first;
}
// One key struck more often than there are voices, all its tails still sounding, then a long rest and another key: how
// many strikes a voice played, and where the other key starts, which with nothing left ringing is its own pitch.
struct Repeat { int heard = 0, sounding = 0; double next = NAN; };
Repeat repeat_key(int strikes) {
  Host h;
  Repeat out;
  if (!prepare(h, {0, {{"glide.law", "time"}, {"glide.time", "400"}, {"glide.from", "ringing"}}, {}})) return out;
  constexpr std::uint32_t kStep = 4736;   // a sixteenth at 140 bpm, in whole blocks
  const std::uint32_t last = std::uint32_t(kRate) * 20 / 64 * 64;
  Score score{on(last, 72, 100)};
  for (int i = 0; i < strikes; ++i) score.push_back(on(std::uint32_t(i) * kStep, 60, i + 1)), score.push_back(off(std::uint32_t(i) * kStep + kStep / 2, 60, i + 1));
  render(h, score, last + 64, 64, [&](Host& host, std::uint32_t t) {
    const int i = int(t / kStep);
    if (i < strikes && t % kStep == 512) out.heard += !std::isnan(pitch(host, i + 1));   // past VO-3's 5 ms wait
    if (t == last) for (int k = 1; k <= strikes; ++k) out.sounding += !std::isnan(pitch(host, k));
    if (t == last + 64) out.next = pitch(host, 100);
  });
  return out;
}
std::string told(const Repeat& r, int strikes) { return fmt("%d of %d strikes sound, %d tails after 20 s, and key 72 then starts at %.2f", r.heard, strikes, r.sounding, r.next); }
}  // namespace

int main(int argc, char** argv) {
  if ((argc != 2 && argc != 4) || !open_factory(argv[1])) { std::fprintf(stderr, "usage: glide_probe <clap> [<capped> <refused rings>]\n"); return 2; }
  audio_thread = pthread_self();
  malloc_logger = count_malloc;
  if (!hook_works()) { std::fprintf(stderr, "the allocation hook sees nothing\n"); return 2; }
  const auto rate = std::uint32_t(kRate);
  // Without a modulation route: a routed patch is cut every 29 samples anyway, which hides a span that runs too far.
  double plain_patch = 0;
  { Host h; if (!h.params->text_to_value(h.plugin, h.id("Preset"), "Quarter sync", &plain_patch)) return 2; }
  const Setup ringing{int(plain_patch), {{"glide.law", "time"}, {"glide.time", "200"}, {"glide.from", "ringing"}}, {{"env1.release", 0.0}}};

  // A note that dies just before the next one: whether the next glides is From's answer at that very sample.
  {
    // So that the death and a note 60 samples later fall in one block of 512 and in two of 64.
    constexpr std::uint32_t kOff = 9060;
    std::uint32_t dies = 0;
    {
      Host h;
      prepare(h, ringing);
      render(h, {on(0, 50, 1), off(kOff, 50, 1)}, 30000, 1, [&](Host& host, std::uint32_t at) { if (at > kOff && !dies && std::isnan(pitch(host, 1))) dies = at; });
    }
    say("dies", dies > kOff, "a short release", fmt("its voice is freed %u samples after its note-off", dies - kOff));
    int glided = 0, on_pitch = 0;
    for (int by : {-400, -40, -2, 0, 1, 3, 60, 500}) {
      const std::uint32_t at = std::uint32_t(int(dies) + by);
      const Score score{on(0, 50, 1), off(kOff, 50, 1), on(at, 62, 2), off(at + 12000, 62, 2)};
      blocks(ringing, fmt("the next note %+d samples from that death", by).c_str(), score, at + 20000);
      Host h;
      prepare(h, ringing);
      double start = NAN;
      render(h, score, at + 16, 1, [&](Host& host, std::uint32_t t) { if (t == at + 1) start = pitch(host, 2); });
      (start < 61 ? glided : on_pitch)++;
    }
    say("dies", glided > 0 && on_pitch > 0, "both answers were tried", fmt("%d starts glided from the dying note, %d started on pitch", glided, on_pitch));
  }

  // The played voices and the wheel, pedal and panic.
  for (const char* mode : {"poly", "mono", "legato"})
    for (const char* law : {"time", "spring"}) {
      Setup how{1, {{"glide.law", law}, {"glide.time", "250"}, {"glide.from", "held"}}, {}};
      how.values.push_back({"voice.mode", mode[0] == 'p' ? 0.0 : mode[0] == 'm' ? 1.0 : 2.0});
      const Score score{on(0, 48, 1), on(9000, 60, 2), midi(12000, 0xE0, 0, 96), on(15001, 55, 3), off(21000, 55, 3), midi(23000, 0xB0, 64, 127), off(26000, 60, 2),
                        midi(33000, 0xB0, 64, 0), midi(36000, 0xE0, 0, 64), on(40007, 67, 4), midi(47000, 0xB0, 123, 0), on(52000, 50, 5), midi(58000, 0xB0, 120, 0), on(61000, 62, 6), off(70000, 62, 6)};
      blocks(how, (std::string(mode) + ", " + law + ": wheel, pedal, both panics").c_str(), score, 80000);
      Host h;
      prepare(h, how);
      double mid = NAN, end = NAN, back = NAN;
      render(h, {on(0, 48, 1), on(9000, 60, 2), off(60000, 60, 2)}, 110000, 64, [&](Host& host, std::uint32_t t) {
        if (t == 64 * 160) mid = pitch(host, 2);
        if (t == 59968) end = pitch(host, 2);
        if (t == 109952) back = pitch(host, 1);
      });
      say("pitch", mid > 48.01 && mid < 59.99 && std::fabs(end - 60) < 0.02 && std::fabs(back - 48) < 0.02, std::string(mode) + ", " + law,
          fmt("key 48 to 60: %.2f after 28 ms, %.4f at the end, %.4f once the first key is the only one held", mid, end, back));
    }

  // A host that gives a new note an id whose last note still rings, or no ids at all, plays what unique ids play.
  {
    const Setup how{1, {{"glide.law", "time"}, {"glide.time", "300"}, {"glide.from", "always"}, {"glide.chord", "from the chord before"}}, {}};
    const auto phrase = [](int a, int b, int c) { return Score{on(0, 48, a), off(8000, 48, a), on(9000, 60, b), off(20000, 60, b), on(20500, 53, c), off(40000, 53, c)}; };
    const auto play = [&](const Score& s, double* last = nullptr, int id = 0) {
      Host h;
      prepare(h, how);
      return render(h, s, 80000, 64, [&](Host& host, std::uint32_t t) { if (last && t == 39936) *last = pitch(host, id); });
    };
    double end = NAN;
    const Audio unique = play(phrase(1, 2, 3)), reused = play(phrase(7, 7, 7), &end, 7), none = play(phrase(-1, -1, -1));
    say("ids", same(unique, reused), "one id for every note", fmt("first difference %ld", first_difference(unique, reused)));
    say("ids", same(unique, none), "no ids", fmt("first difference %ld", first_difference(unique, none)));
    say("ids", std::fabs(end - 53) < 1e-6, "one id for every note", fmt("the last note's glide ended on %.6f", end));
    say("ids", !same(unique, play({on(0, 48, 1), off(8000, 48, 1), on(9000, 60, 2), off(20000, 60, 2), on(20501, 53, 3), off(40000, 53, 3)})), "control", "a note-on one sample later reads as different");
  }

  // The two test patches made for it, and a preset change under a moving glide.
  for (int preset : {8, 9}) {
    std::string name;
    { Host h; name = patch_of(h, std::to_string(preset)).name; }
    const Setup how{preset, {}, {}}, plain{preset, {{"glide.law", "off"}}, {}};
    const Score score{on(0, 48, 1), off(30000, 48, 1), on(31000, 63, 2), off(60000, 63, 2), on(62000, 55, 3), on(62000, 58, 4), off(90000, 55, 3), off(90000, 58, 4)};
    const Audio a = blocks(how, name.c_str(), score, 2 * rate + 20000);
    Host h;
    prepare(h, plain);
    say("heard", !same(a, render(h, score, 2 * rate + 20000, 512)), name, "its glide is in the sound");
    std::string path;
    Host w;
    prepare(w, how);
    std::vector<double> seen;
    render(w, {on(0, 48, 1), off(20000, 48, 1), on(20480, 63, 2)}, 60000, 64, [&](Host& host, std::uint32_t t) { if (t > 20480 && seen.size() < 600) seen.push_back(pitch(host, 2)); });
    double top = 0;
    for (double x : seen) top = std::max(top, x);
    int rests = 0;
    for (std::size_t i = 4; i < seen.size(); ++i) rests += seen[i] == seen[i - 1] && seen[i - 1] == seen[i - 2] && seen[i - 2] != seen[i - 3];
    say("shape", preset == 8 ? top > 64 : rests >= 4, name, fmt("48 to 63: highest %.2f, %d places it stands still, ends at %.3f", top, rests, seen.back()));
  }
  {
    Host h;
    prepare(h, {8, {}, {}});
    double after = NAN;
    const Audio a = render(h, {on(0, 40, 1), on(9000, 70, 2), param(9600, h.id("Preset"), 1), on(14000, 60, 3), off(30000, 60, 3)}, 50000, 64,
                           [&](Host& host, std::uint32_t t) { if (t == 14080) after = pitch(host, 3); });
    double law = -1;
    h.params->get_value(h.plugin, h.id("glide.law"), &law);
    say("preset", a.allocations == 0 && a.nonfinite == 0 && a.trip.empty() && after == 60 && law == 0, "a change in the middle of a glide",
        fmt("the next note starts at %.3f, the glide reads %g, %ld allocations", after, law, a.allocations));
  }
  // Last, for it opens other builds. A key repeated over a long release: every strike is heard, and a note the engine
  // refuses, as only the capped build's does, doesn't ring in the glide for good.
  {
    constexpr int kStrikes = 12;
    const Repeat all = repeat_key(kStrikes);
    Score run;
    for (int i = 0; i < kStrikes; ++i) run.push_back(on(std::uint32_t(i) * 4725, 60, i + 1)), run.push_back(off(std::uint32_t(i) * 4725 + 2300, 60, i + 1));
    blocks({0, {{"glide.law", "time"}, {"glide.from", "ringing"}}, {}}, "one key, 12 times", run, 12 * 4725 + rate);
    say("repeat", all.heard == kStrikes && all.sounding == 0 && std::fabs(all.next - 72) < 0.01, "one key, 12 times", told(all, kStrikes));
    if (argc == 2) std::printf("NOT RUN: the notes an engine refuses (no capped builds given)\n");
    if (argc == 4 && open_factory(argv[2])) {
      const Repeat few = repeat_key(kStrikes);
      say("refused", few.heard < kStrikes && few.sounding == 0 && std::fabs(few.next - 72) < 0.01, "at a cap of 4", told(few, kStrikes));
    } else if (argc == 4) say("refused", false, argv[2], "didn't open");
    if (argc == 4 && open_factory(argv[3])) {
      const Repeat stuck = repeat_key(kStrikes);
      say("refused", stuck.heard < kStrikes && stuck.sounding == 0 && stuck.next < 71, "control: never told to the glide", told(stuck, kStrikes));
    } else if (argc == 4) say("refused", false, argv[3], "didn't open");
  }
  std::printf(failures ? "glide probe: RED, %d failed\n" : "glide probe: GREEN\n", failures);
  return failures ? 1 : 0;
}
