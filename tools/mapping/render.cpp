// The mapping core driving the real engine: an LFO and an envelope on osc1.tablePos, others on a level and a filter's
// cutoff. Writes float WAVs, reads them with the engine's own click detector (QS-4), and compares samples. A tool, run by
// hand: it needs an engine tree E (tools/engine-preview/build.sh exports one), its built library L, and Node.
//
//   c++ -std=c++20 -O2 -I tools -I E/tests/harness -I E/core -DHORDE_NODE='"<node>"' -DHORDE_ENGINE2_TOOLS_DIR='"E/tools"'
//     -DHORDE_ENGINE2_HARNESS_DIR='"E/tests/harness"' -DHORDE_ENGINE2_DATA_DIR='"E/data"'
//     -DHORDE_ENGINE2_FIXTURE_DIR='"E/tests/fixtures"' -DHORDE_ENGINE2_WORK_DIR='"<an existing folder for the WAVs>"'
//     tools/mapping/render.cpp tools/mapping/mapping.cpp L/libhorde_engine2.a -o mapping-render
//
// mapping-render [table] writes and judges; mapping-render --cost prints instructions per sample, engine and all.
// It drives the engine as mapping.h's wiring plan has preview_plugin.cpp do it: spans end at control ticks, a note's
// offsets follow its note-on, a tick's come before the span's later events.
#include <libproc.h>
#include <sys/resource.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "clicks.h"
#include "mapping/mapping.h"
#include "wavetable/shared_tables.h"

using namespace mapping;
using horde_test::Rendered;
constexpr double kFs = 48000;

struct Note { double t; int id, key; double velocity, length; };
struct Edit { double t; std::function<void(Mapping&)> act; };
struct Case {
  std::string name;
  Routes routes;
  std::function<void(Mapping&)> patch;
  std::vector<std::pair<const char*, double>> rows;   // in the row's unit
  std::vector<Note> notes;
  std::vector<Edit> edits;
  bool split = false;      // spans end at the ticks even with nothing routed
  int step = 0;            // the detector's controls: at 1 s the level falls by half its range, 1: in one tick, 2: by the engine's own glide
  double seconds = 4;
};

static Target target(const char* key) { return engine_target(horde_test::id_of(key), key); }
static std::uint32_t wire(Routes& r, int source, const Target& t, double depth, Polarity p = Polarity::Unipolar) {
  std::uint32_t uid = 0;
  if (r.add(source, t, 15, &uid) != Refusal::None) std::printf("refused\n"), std::exit(1);
  r.set(uid, -1, {true, p, Curve::Linear, depth, 0, 1});
  return uid;
}

static Rendered render(const Case& c, int block = 256) {
  Rendered out;
  auto engine = horde::make_engine();
  engine->prepare(kFs, 4096);
  std::vector<horde::Event> ev;
  for (auto [key, x] : c.rows) ev.push_back(horde_test::param_event(horde_test::id_of(key), horde_test::v_for(key, x)));
  engine->flush(ev.data(), ev.size());
  engine->reset();
  Mapping map;
  map.prepare(kFs);
  if (c.patch) c.patch(map);
  map.set_routes(c.routes);
  map.reset();
  const std::uint64_t total = std::uint64_t(c.seconds * kFs), ci = std::uint64_t(map.interval());
  out.l.assign(total, 0), out.r.assign(total, 0);
  struct Due { std::uint64_t at; int kind; const Note* n; const Edit* e; };
  std::vector<Due> due;
  for (const Note& n : c.notes) due.push_back({std::uint64_t(std::llround(n.t * kFs)), 0, &n, nullptr}), due.push_back({std::uint64_t(std::llround((n.t + n.length) * kFs)), 1, &n, nullptr});
  for (const Edit& e : c.edits) due.push_back({std::uint64_t(std::llround(e.t * kFs)), 2, nullptr, &e});
  std::stable_sort(due.begin(), due.end(), [](const Due& a, const Due& b) { return a.at < b.at; });
  std::size_t next = 0;
  auto send = [&](const Offsets& offsets, std::uint32_t at) {
    for (const Offset& o : offsets) {
      horde::Event e;
      e.sample = at, e.type = horde::EventType::VoiceOffset, e.note_id = o.note_id, e.param_id = o.target;
      e.value = o.add - (1 - o.keep) * engine->param_v(o.target);   // ENGINE NEEDS 2's stand-in
      ev.push_back(e);
    }
  };
  auto play = [&](const Due& d, std::uint64_t clock) {
    const std::uint32_t at = std::uint32_t(d.at - clock);
    if (d.kind == 2) return d.e->act(map);
    horde::Event e = d.kind ? horde_test::note_off(0, d.n->id, d.n->key).ev : horde_test::note_on(0, d.n->id, d.n->key, d.n->velocity).ev;
    e.sample = at;
#ifdef HORDE_FIRST_SAMPLE   // an engine that keeps offsets for a note to come (ENGINE NEEDS 1): they go before it
    if (d.kind == 0) send(map.note_on(d.at, d.n->id, 0, d.n->key, d.n->velocity), at);
    ev.push_back(e);
#else
    ev.push_back(e);
    if (d.kind == 0) send(map.note_on(d.at, d.n->id, 0, d.n->key, d.n->velocity), at);
#endif
    if (d.kind == 1) map.note_off(d.at, d.n->id, 0, d.n->key, 0.5);
  };
  std::vector<VoiceIn> voices(64);
  horde::VoiceView v;
  for (std::uint64_t pos = 0; pos < total;) {
    std::uint64_t span = std::min<std::uint64_t>(total - pos, std::uint64_t(block) - pos % std::uint64_t(block));
    const bool routed = map.active();
    if (routed || c.split || c.step) span = std::min(span, ci - pos % ci);
    ev.clear();
    for (; next < due.size() && due[next].at == pos; ++next) play(due[next], pos);
    if (map.active() && pos % ci == 0) {
      int n = 0;
      for (int i = 0; i < engine->voice_count(); ++i) {
        if (!engine->observe_voice(i, v) || !v.sounding) continue;
        voices[std::size_t(n++)] = {i, v.note_id, v.channel, v.key, v.velocity, v.note_counter, v.held || v.sustained, {v.env_levels[0], v.env_levels[1], v.env_levels[2], v.env_levels[3]}};
      }
      send(map.tick(pos, voices.data(), n), 0);
    }
    if (c.step && pos % 48000 == 0 && pos) {   // down, then up
      horde::Event e;
      const bool down = pos / 48000 % 2 == 1;
      e.type = c.step == 1 ? horde::EventType::VoiceOffset : horde::EventType::Param, e.param_id = horde_test::id_of("mix.osc1");
      e.value = c.step == 1 ? (down ? -0.5 : 0) : horde_test::v_for("mix.osc1", 0) - (down ? 0.5 : 0);
      ev.push_back(e);
    }
    for (; next < due.size() && due[next].at < pos + span; ++next) play(due[next], pos);
    engine->process(ev.data(), ev.size(), nullptr, 0, out.l.data() + pos, out.r.data() + pos, int(span));
    pos += span;
  }
  if (map.counts().dropped_offsets || map.counts().dropped_notes) std::printf("dropped: %llu offsets, %llu notes\n", (unsigned long long)map.counts().dropped_offsets, (unsigned long long)map.counts().dropped_notes);
  return out;
}

static double peak(const Rendered& x) { double p = 0; for (float s : x.l) p = std::max(p, double(std::abs(s))); return p; }
// The largest difference between two renders inside a stretch, against the first's peak, in dB
static double apart(const Rendered& a, const Rendered& b, double from = 0, double to = 1e9) {
  double d = 0;
  for (std::size_t i = std::size_t(from * kFs); i < a.l.size() && double(i) < to * kFs; ++i) d = std::max({d, double(std::abs(a.l[i] - b.l[i])), double(std::abs(a.r[i] - b.r[i]))});
  return d == 0 ? -INFINITY : 20 * std::log10(d / peak(a));
}

static std::uint64_t instructions() {
  rusage_info_v4 u{};
  proc_pid_rusage(getpid(), RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t*>(&u));
  return u.ri_instructions;
}
// Held chords on one table oscillator of 6 members. Each route has a target of its own up to 40, half of them per note
static void cost() {
  std::printf("instructions per sample at 48 kHz, spans of one tick; engine and mapping, then the mapping alone\n");
  std::vector<const char*> keys{"osc1.tablePos", "mix.osc1"};
  for (std::size_t i = 0; i < horde::manifest_size() && keys.size() < 40; ++i) {
    const auto& p = horde::manifest_param(i);
    if (p.per_voice && p.rate == horde::Rate::Control && (!std::strncmp(p.key, "osc1.", 5) || !std::strncmp(p.key, "env", 3)) && !std::strstr(p.key, "blade") && std::strcmp(p.key, "osc1.tablePos")) keys.push_back(p.key);
  }
  for (int voices : {8, 16})
    for (int routes : {0, -1, 1, 16, 64}) {   // -1: no route; the table position itself moved every tick, for scale
      Routes r;
      const int from[] = {kLfo1, kEnv2, kLfo3, kEnv3, kVelocity, kMacro1, kLfo2, kWheel};
      for (int i = 0, step = 0; i < routes; ++step)
        if (r.add(from[step % 8], target(keys[std::size_t(step / 2) % keys.size()])) == Refusal::None) r.set(r[i].uid, -1, {true, Polarity::Bipolar, Curve::Linear, 0.02, 0, 1}), ++i;
      auto engine = horde::make_engine();
      engine->prepare(kFs, 4096);
      std::vector<horde::Event> ev{horde_test::param_event(horde_test::id_of("osc1.table"), horde_test::v_for("osc1.table", 1)), horde_test::param_event(horde_test::id_of("voice.polyphony"), horde_test::v_for("voice.polyphony", voices, true))};
      engine->flush(ev.data(), ev.size());
      engine->reset();
      Mapping map;
      map.prepare(kFs);
      map.set_lfo(2, kVoice, 1);
      map.set_routes(r);
      map.reset();
      ev.clear();
      for (int i = 0; i < voices; ++i) ev.push_back(horde_test::note_on(0, i, 36 + 3 * i, 0.7).ev), map.note_on(0, i, 0, 36 + 3 * i, 0.7);
      float left[32], right[32];
      std::vector<VoiceIn> in(64);
      horde::VoiceView v;
      std::uint64_t start = 0, own = 0, before = 0;
      const std::uint64_t ticks = 6000;
      for (std::uint64_t k = 0; k < ticks + 600; ++k) {
        if (k == 600) start = instructions(), own = 0;
        if (map.active()) {
          int n = 0;
          before = k % 16 ? 0 : instructions();   // the reading costs too: one tick in 16
          for (int i = 0; i < engine->voice_count(); ++i)
            if (engine->observe_voice(i, v) && v.sounding) in[std::size_t(n++)] = {i, v.note_id, v.channel, v.key, v.velocity, v.note_counter, v.held, {v.env_levels[0], v.env_levels[1], v.env_levels[2], v.env_levels[3]}};
          for (const Offset& o : map.tick(k * 32, in.data(), n)) {
            horde::Event e;
            e.type = horde::EventType::VoiceOffset, e.note_id = o.note_id, e.param_id = o.target, e.value = o.add;
            ev.push_back(e);
          }
          if (before) own += instructions() - before;
        }
        if (routes < 0) ev.push_back(horde_test::param_event(horde_test::id_of("osc1.tablePos"), 0.02 + 0.02 * std::sin(double(k) / 240)));
        engine->process(ev.data(), ev.size(), nullptr, 0, left, right, 32);
        ev.clear();
      }
      std::printf("  %2d voices %2d routes  %8.0f  %6.0f\n", engine->voice_count(), routes, double(instructions() - start) / double(ticks * 32), double(own) * 16 / double(ticks * 32));
    }
}

int main(int argc, char** argv) {
  if (argc > 1 && !std::strcmp(argv[1], "--cost")) return cost(), 0;
  const char* wanted = argc > 1 ? argv[1] : "FM";   // the table whose plain tone the detector reads as clean
  int table = 1;
  for (int i = 0; wt::SharedTables::name_of(i); ++i) if (!std::strcmp(wt::SharedTables::name_of(i), wanted)) table = i + 1;
  std::printf("table: %s\n", wt::SharedTables::name_of(table - 1));
  // One table oscillator, one member, no drift: a plain tone, where a click has nothing to hide behind
  const std::vector<std::pair<const char*, double>> plain{{"osc1.table", double(table)}, {"osc1.tablePos", 0.4}, {"osc1.unison", 0}, {"env2.attack", 0.3}, {"env2.decay", 0.8}, {"env2.sustain", 0.2}};
  auto with = [&](std::vector<std::pair<const char*, double>> more) { auto r = plain; r.insert(r.end(), more.begin(), more.end()); return r; };
  const std::vector<Note> chord{{0.1001, 1, 48, 0.8, 2.6}, {0.4237, 2, 55, 0.5, 2.3}, {0.9013, 3, 64, 0.9, 1.9}};
  const std::vector<Note> one{{0.1001, 1, 48, 0.8, 3.0}};

  std::vector<Case> cases;
  auto add = [&](Case c) { cases.push_back(std::move(c)); };
  add({"plain", {}, {}, plain, chord});
  { Case c{"plain-split", {}, {}, plain, chord}; c.split = true; add(c); }
  { Routes r; wire(r, kLfo1, target("osc1.tablePos"), 0), wire(r, kEnv2, target("mix.osc1"), 0); Case c{"depth-0", r, {}, plain, chord}; c.split = true; add(c); }
  { Routes r; wire(r, kLfo1, target("osc1.tablePos"), 0.2, Polarity::Bipolar), wire(r, kEnv2, target("osc1.tablePos"), 0.35), wire(r, kLfo2, target("mix.osc1"), 0.12, Polarity::Bipolar);
    add({"lfo-env-table-level", r, [](Mapping& m) { m.set_lfo(0, kRate, 3), m.set_lfo(0, kVoice, 1), m.set_lfo(1, kRate, 5.3); }, plain, chord}); }
  // The fastest LFO, on each alone: a level, and the table position over a tenth and over most of its range
  { Routes r; wire(r, kLfo1, target("mix.osc1"), 0.2, Polarity::Bipolar); add({"lfo-40hz-level", r, [](Mapping& m) { m.set_lfo(0, kRate, 40); }, with({{"mix.osc1", -15}}), one}); }
  { Shape fine; fine.n = 32;   // a true sine, as near as 32 points draw it: the default's five have corners at its peaks
    for (int i = 0; i < 32; ++i) { fine.p[i].id = std::uint32_t(i); for (int k = 0; k < 4; ++k) fine.p[i].t[k] = i / 31., fine.p[i].y[k] = std::sin(2 * M_PI * i / 31.); }
    Routes r; wire(r, kLfo1, target("mix.osc1"), 0.2, Polarity::Bipolar);
    add({"lfo-40hz-level-sine32", r, [fine](Mapping& m) { m.set_shape(0, fine), m.set_lfo(0, kRate, 40); }, with({{"mix.osc1", -15}}), one});
    Routes w; wire(w, kLfo1, target("osc1.tablePos"), 0.4, Polarity::Bipolar);
    add({"lfo-40hz-wide-sine32", w, [fine](Mapping& m) { m.set_shape(0, fine), m.set_lfo(0, kRate, 40); }, plain, one}); }
  for (double depth : {0.05, 0.4}) {
    Routes r; wire(r, kLfo1, target("osc1.tablePos"), depth, Polarity::Bipolar);
    add({depth < 0.1 ? "lfo-40hz-table-little" : "lfo-40hz-table-wide", r, [](Mapping& m) { m.set_lfo(0, kRate, 40); }, plain, one}); }
  { Routes r; wire(r, kEnv2, target("noise.cutoff"), 0.5), wire(r, kLfo1, target("noise.cutoff"), 0.15, Polarity::Bipolar);
    add({"env-lfo-cutoff", r, [](Mapping& m) { m.set_lfo(0, kRate, 6), m.set_lfo(0, kVoice, 1); },
         with({{"osc1.on", 0}, {"noise.on", 1}, {"noise.filter", 1}, {"noise.cutoff", 300}, {"noise.resonance", 0.6}, {"mix.noise", 0}}), chord}); }
  { Routes r; wire(r, kLfo1, target("osc1.tablePos"), 0.3, Polarity::Bipolar), wire(r, kLfo2, target("mix.osc1"), 0.08, Polarity::Bipolar);
    add({"sample-hold-travel", r, [](Mapping& m) { for (int n : {0, 1}) m.set_lfo(n, kShape, 1), m.set_lfo(n, kRate, 7 + n); }, plain, one}); }
  { Shape sq; sq.n = 4; const double at[4][2] = {{0, 1}, {.5, 1}, {.5, -1}, {1, -1}};
    for (int i = 0; i < 4; ++i) { sq.p[i].id = std::uint32_t(i); for (int k = 0; k < 4; ++k) sq.p[i].t[k] = at[i][0], sq.p[i].y[k] = at[i][1]; }
    Routes r; wire(r, kLfo1, target("mix.osc1"), 0.25, Polarity::Bipolar);
    // 15 dB down, so the swing stays off the level's top: a target that runs into its wall at speed has a corner there
    add({"square-level", r, [sq](Mapping& m) { m.set_shape(0, sq), m.set_lfo(0, kRate, 4); }, with({{"mix.osc1", -15}}), one});
    Routes t; wire(t, kLfo1, target("osc1.tablePos"), 0.4, Polarity::Bipolar);
    add({"square-table", t, [sq](Mapping& m) { m.set_shape(0, sq), m.set_lfo(0, kRate, 4); }, plain, one}); }
  // Rises played as drawn: a plucked envelope's 2 ms attack, and a looping one that isn't quite a square's vertical edge
  for (bool level : {false, true}) {
    Shape up; up.n = 3; const double at[3][2] = {{0, -1}, {level ? .0005 : .002 / .3, 1}, {1, -1}};
    for (int i = 0; i < 3; ++i) { up.p[i].id = std::uint32_t(i); for (int k = 0; k < 4; ++k) up.p[i].t[k] = at[i][0], up.p[i].y[k] = at[i][1]; }
    Routes r; wire(r, kLfo1, target(level ? "mix.osc1" : "osc1.tablePos"), 0.4);
    if (level) add({"loop-0.1ms-rise-level", r, [up](Mapping& m) { m.set_shape(0, up), m.set_lfo(0, kRate, 4); }, with({{"mix.osc1", -30}}), one});
    else add({"pluck-2ms-table", r, [up](Mapping& m) { m.set_shape(0, up), m.set_lfo(0, kVoice, 1), m.set_lfo(0, kEnvMode, 1), m.set_lfo(0, kRate, 1 / 0.3); }, plain, chord}); }
  { Routes a; const std::uint32_t up = wire(a, kMacro1, target("osc1.tablePos"), 0.5), lv = wire(a, kMacro1 + 1, target("mix.osc1"), 0.5, Polarity::Inverse);
    Routes b = a, d; b.remove(lv);
    wire(b, kLfo1, target("osc1.tablePos"), 0.2, Polarity::Bipolar);
    (void)up;
    Case c{"edits-while-held", a, [](Mapping& m) { m.set_macro(0, 0.2), m.set_macro(1, 1); }, plain, one};
    c.edits = {{0.8, [](Mapping& m) { m.set_macro(0, 1); }}, {1.2, [b](Mapping& m) { m.set_routes(b); }}, {1.6, [](Mapping& m) { m.set_lfo(0, kRate, 9); }}, {2.0, [](Mapping& m) { m.set_lfo(0, kShape, 1); }}, {2.4, [d](Mapping& m) { m.set_routes(d); }}};
    add(c); }
  { Case c{"control-one-tick", {}, {}, plain, one}; c.step = 1; add(c); }
  { Case c{"control-engine-glide", {}, {}, plain, one}; c.step = 2; add(c); }
  // A note's velocity on the table position, against the position set to that value by hand: the start gap (ENGINE NEEDS 1)
  { Routes r; wire(r, kVelocity, target("osc1.tablePos"), 0.5); add({"velocity-routed", r, {}, plain, one}); }
  add({"velocity-by-hand", {}, {}, with({{"osc1.tablePos", 0.8}}), one});

  std::vector<Rendered> made;
  for (const Case& c : cases) made.push_back(render(c));
  // The same 40 Hz tremolo with no ticks in it: the steady tone times the exact curve, sample by sample. What the detector
  // reads here is the tremolo itself. One curve is the mapping's sine, one a true sine.
  Case still{"", {}, {}, with({{"mix.osc1", -15}}), one};
  for (bool lab : {true, false}) {
    Rendered x = render(still);
    for (std::size_t i = 0; i < x.l.size(); ++i) {
      const double p = 40 * double(i) / kFs - std::floor(40 * double(i) / kFs), q = p * 4 - std::floor(p * 4), u = int(p * 4) % 2 ? -2 : 2;
      const double b = std::expm1(-u * q) / std::expm1(-u), y = p < .25 ? b : p < .5 ? 1 - b : p < .75 ? -b : b - 1;
      const float g = float(std::pow(10, 66 * 0.2 * (lab ? y : std::sin(2 * M_PI * p)) / 20));
      x.l[i] *= g, x.r[i] *= g;
    }
    cases.push_back({lab ? "exact-40hz-level" : "exact-40hz-true-sine", {}, {}, plain, one});
    made.push_back(std::move(x));
  }
  auto of = [&](const char* name) -> const Rendered& { for (std::size_t i = 0; i < cases.size(); ++i) if (cases[i].name == name) return made[i]; std::abort(); };
  std::vector<std::pair<std::string, const Rendered*>> list;
  for (std::size_t i = 0; i < cases.size(); ++i) list.push_back({cases[i].name, &made[i]});
  std::map<std::string, std::vector<horde_clicks::Event>> clicks;
  std::string why;
  if (!horde_clicks::detect(list, int(kFs), clicks, why)) return std::printf("the detector: %s\n", why.c_str()), 1;
  for (std::size_t i = 0; i < cases.size(); ++i) {
    std::printf("%-24s peak %.3f  against plain %7.1f dB  clicks %zu", cases[i].name.c_str(), peak(made[i]), apart(of("plain"), made[i]), clicks[cases[i].name].size());
    for (std::size_t k = 0; k < clicks[cases[i].name].size() && k < 8; ++k) std::printf("  %.4f s (%.0f)", double(clicks[cases[i].name][k].sample) / kFs, clicks[cases[i].name][k].score);
    std::printf("\n");
  }
  bool same = true;
  for (const char* name : {"lfo-env-table-level", "edits-while-held", "env-lfo-cutoff"})
    for (std::size_t i = 0; i < cases.size(); ++i)
      if (cases[i].name == name)
        for (int block : {1, 64, 441, 4096}) { const Rendered b = render(cases[i], block); same &= b.l == made[i].l && b.r == made[i].r; }
  std::printf("blocks of 1, 64, 441 and 4096 against 256: %s\n", same ? "every sample the same" : "DIFFERENT");
  std::printf("depth 0 against no routes: %s\n", of("depth-0").l == of("plain").l && of("depth-0").r == of("plain").r ? "every sample the same" : "DIFFERENT");
  std::printf("velocity routed against the position set by hand: first 5 ms %.1f dB, after it %.1f dB\n", apart(of("velocity-by-hand"), of("velocity-routed"), 0.1, 0.105), apart(of("velocity-by-hand"), of("velocity-routed"), 0.105));
}
