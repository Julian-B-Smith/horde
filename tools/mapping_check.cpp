/*
 * mapping_check: horde's mapping core (tools/mapping/mapping.h, ADR-425 R1), driven with no host, engine or sound.
 * WIRED: ./verify full, with tools/mapping_plants.py, which breaks the core one line at a time and wants the group named
 * for that line to go red.
 *
 * It plays scores through Mapping as the wiring plan has the plug-in do it (blocks, control ticks, sample offsets, the
 * transport repeated at every block, silence skipped), keeps what each voice would hear, and judges that against
 * arithmetic written here: its own seed hash, generator, curve and shapes, never the class's.
 *
 * mapping_check <group> runs one group. mapping_check --bench prints the instruction cost and judges nothing.
 */
#ifdef __APPLE__
#include <libproc.h>
#include <sys/resource.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <new>
#include <string>
#include <vector>

#include "mapping/mapping.h"

static long g_allocations = 0;
#ifndef MAPPING_CHECK_NO_COUNT   // AddressSanitizer brings its own
void* operator new(std::size_t n) { ++g_allocations; if (void* p = std::malloc(n ? n : 1)) return p; std::abort(); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
#endif

using namespace mapping;

constexpr double kPi = 3.14159265358979323846;
static int g_fails = 0;
static const char* g_group = "";
static void check(bool ok, const char* what, const char* fmt = "", ...) {
  std::printf("%s  %s: %s", ok ? "ok  " : "FAIL", g_group, what);
  if (*fmt) { std::printf("  ["); va_list a; va_start(a, fmt); std::vprintf(fmt, a); va_end(a); std::printf("]"); }
  std::printf("\n");
  if (!ok) ++g_fails;
}

// ---- the arithmetic the core is held to ------------------------------------------------------------------------------------
namespace ref {
struct Stream {   // a purpose's draws, taken in order (MS-5)
  std::uint32_t a = 0x811C9DC5u;
  Stream(const std::string& purpose, std::vector<std::uint32_t> words) {
    for (char c : purpose) a = (a ^ std::uint8_t(c)) * 16777619u;
    for (std::uint32_t w : words)
      for (int i = 0; i < 4; ++i) a = (a ^ ((w >> (8 * i)) & 0xFF)) * 16777619u;
  }
  double next() {
    a += 0x6D2B79F5u;
    std::uint32_t t = (a ^ (a >> 15)) * (a | 1u);
    t ^= t + (t ^ (t >> 7)) * (t | 61u);
    return double(t ^ (t >> 14)) / 4294967296.0;
  }
  std::vector<double> levels(int n) { std::vector<double> y; while (n--) y.push_back(2 * next() - 1); return y; }
};
double bend(double t, double u) { const double c = 4 * u; return c == 0 ? t : (1 - std::exp(-c * t)) / (1 - std::exp(-c)); }
double sine5(double p) {   // the lab's five points
  const double x = p - std::floor(p), q = x * 4;
  const double b = std::fmod(q, 1.0);
  switch (int(q)) {
    case 0: return bend(b, .5);
    case 1: return 1 - bend(b, -.5);
    case 2: return -bend(b, .5);
    default: return -1 + bend(b, -.5);
  }
}
// A source's jumps, each let go from the first tick after it as (1 + x) e^-x over 6 ms, added up. The jumps are named by
// the test, never guessed from how far the source moved.
struct Jumps {
  struct One { double from, late, by; };
  std::vector<One> at;
  void add(double sample, double before, double after, double late) { at.push_back({std::ceil(sample / 32 - 1e-9) * 32, late, (before - after) / 2}); }   // in y; kept in the source's 0 to 1
  void own(double sample, double before, double after) { add(sample, before, after, 0); }       // the wave's: found by the tick
  void event(double sample, double before, double after) { add(sample, before, after, 32); }   // a note's or the host's: a tick old at its first
  double left(double n) const {
    double sum = 0;
    for (const One& j : at)
      if (n >= j.from) { const double x = (n - j.from + j.late) / 288; sum += j.by * (1 + x) * std::exp(-x); }
    return sum;
  }
};
double curve(Curve c, double s) { return c == Curve::Linear ? s : c == Curve::Exponential ? s * s : 1 - (1 - s) * (1 - s); }
}  // namespace ref

// ---- the driver ---------------------------------------------------------------------------------------------------------------
enum What { On, Off, Wheel, Bend, Press, Tune, Pres, Slide, Macro, Jump, Tempo, Stop, Play, Do };
struct Ev { double t; What what; int id = 0, key = 60; double v = 1; int ch = 0; std::function<void(Mapping&)> act = {}; };
struct Point { std::uint64_t at; double add, keep; };
struct Trace {
  std::map<int, std::map<std::uint32_t, std::vector<Point>>> note;   // what a note hears, from its first sample; -1 the shared
  std::map<int, std::uint64_t> on;
  std::vector<std::string> log;       // every offset, as sent
  std::map<int, std::vector<std::pair<std::uint64_t, std::vector<double>>>> source;   // a note's sources at each tick
  std::vector<std::pair<std::uint64_t, std::vector<double>>> shared;
  long allocations = 0;
  long offsets = 0;
  Mapping::Counts counts;
  double at(int id, std::uint32_t target, std::uint64_t sample) const {   // the add in force
    double v = 0;
    auto n = note.find(id);
    if (n == note.end()) return 0;
    auto k = n->second.find(target);
    if (k == n->second.end()) return 0;
    for (const Point& p : k->second)
      if (p.at <= sample) v = p.add;
    return v;
  }
};
struct Setup {
  double rate = 48000, seconds = 1, tempo = 120;
  std::vector<int> blocks{256};
  bool playing = true, mono = false, keep_sources = false, keep_log = false;
  int num = 4, den = 4;
  double attack = 0.05, release = 0.1;   // the stand-in engine's four envelopes: linear, 1, 2, 3, 4 times as slow
};
struct FakeVoice { bool sounding = false, held = false; int id = -1, ch = 0, key = 60; double vel = 0, env[4] = {}; std::uint64_t counter = 0; };

static Trace play(Mapping& m, const Setup& s, std::vector<Ev> score) {
  Trace tr;
  std::vector<FakeVoice> voices(64);
  std::map<int, std::map<std::uint32_t, std::pair<double, double>>> now;
  std::vector<VoiceIn> in(64);
  std::uint64_t counter = 0, pos = 0, next = 0, turn = 0;
  double tempo = s.tempo, song = 0;   // the host's song, from its last change
  std::uint64_t song_at = 0;
  bool playing = s.playing;
  const std::uint64_t total = std::uint64_t(std::llround(s.seconds * s.rate)), ci = std::uint64_t(m.interval());
  std::stable_sort(score.begin(), score.end(), [](const Ev& a, const Ev& b) { return a.t < b.t; });
  auto sample = [&](const Ev& e) { return std::uint64_t(std::llround(e.t * s.rate)); };
  auto take = [&](const Offsets& out, std::uint64_t at) {
    tr.offsets += long(out.size());
    for (const Offset& o : out) {
      if (s.keep_log) {
        char line[96];
        std::snprintf(line, sizeof line, "%llu %d %d %u %.17g %.17g", (unsigned long long)at, int(o.kind), int(o.note_id), unsigned(o.target), o.add, o.keep);
        tr.log.push_back(line);
      }
      if (o.kind == Kind::Fx || o.note_id < 0) tr.note[-1][o.target].push_back({at, o.add, o.keep});
      if (o.kind != Kind::Engine) continue;
      for (const FakeVoice& v : voices)
        if (v.sounding && (o.note_id < 0 || v.id == o.note_id)) tr.note[v.id][o.target].push_back({at, o.add, o.keep});
    }
  };
  while (pos < total) {
    const std::uint64_t block_end = std::min(total, pos + std::uint64_t(s.blocks[turn++ % s.blocks.size()]));
    auto quarters = [&](std::uint64_t at) { return playing ? song + double(at - song_at) * tempo / (60 * s.rate) : song; };
    m.transport(pos, {tempo, s.num, s.den, quarters(pos) + 1e-9 * (double(turn % 3) - 1), playing});   // with a host's rounding
    while (pos < block_end) {
      while (next < score.size() && sample(score[next]) == pos) {
        const Ev& e = score[next++];
        const std::uint64_t at = pos;
        const long before = g_allocations;
        const Offsets* out = nullptr;
        switch (e.what) {
          case On: {
            FakeVoice* v = nullptr;
            bool sounding = false;
            for (FakeVoice& o : voices) sounding |= o.sounding;
            if (s.mono) v = &voices[0];
            else for (FakeVoice& o : voices) if (!o.sounding && !v) v = &o;
            if (!v) v = &voices[0];
            const bool goes_on = s.mono && sounding;
            out = &m.note_on(at, e.id, e.ch, e.key, e.v, goes_on ? Start::Continue : Start::Fresh);
            v->id = e.id, v->ch = e.ch, v->key = e.key, v->held = true;
            if (!goes_on) v->vel = e.v;   // a voice that carries on keeps its strike's, as the engine's does (VO-6)
            if (!goes_on) { v->sounding = true, v->counter = ++counter; std::fill(v->env, v->env + 4, 0.0); }
            break;
          }
          case Off:
            m.note_off(at, e.id, -1, -1, e.v);
            for (FakeVoice& v : voices) if (v.id == e.id) v.held = false;
            break;
          case Wheel: m.wheel(e.v); break;
          case Bend: m.bend(e.v); break;
          case Press: m.pressure(e.ch, e.v); break;
          case Tune: out = &m.expression(at, e.id, -1, -1, Expression::Tuning, e.v); break;
          case Pres: out = &m.expression(at, e.id, -1, -1, Expression::Pressure, e.v); break;
          case Slide: out = &m.expression(at, e.id, -1, -1, Expression::Slide, e.v); break;
          case Macro: m.set_macro(e.id, e.v); break;
          case Do: e.act(m); break;
          case Jump: case Tempo: case Stop: case Play:
            song = e.what == Jump ? e.v : quarters(at);
            song_at = at;
            if (e.what == Tempo) tempo = e.v;
            if (e.what == Stop) playing = false;
            if (e.what == Play) playing = true;
            m.transport(at, {tempo, s.num, s.den, song, playing});
            break;
        }
        tr.allocations += g_allocations - before;
        if (e.what == On) tr.on[e.id] = at;
        if (out) take(*out, at);
      }
      std::uint64_t end = std::min(block_end, (pos / ci + 1) * ci);
      if (next < score.size()) end = std::min(end, sample(score[next]));
      if (pos % ci == 0) {
        int n = 0;
        for (int i = 0; i < 64; ++i) {
          const FakeVoice& v = voices[std::size_t(i)];
          if (!v.sounding) continue;
          VoiceIn& o = in[std::size_t(n++)];
          o = {i, v.id, v.ch, v.key, v.vel, v.counter, v.held, {v.env[0], v.env[1], v.env[2], v.env[3]}};
        }
        if (m.active()) {
          const long before = g_allocations;
          const Offsets& out = m.tick(pos, in.data(), n);
          tr.allocations += g_allocations - before;
          take(out, pos);
        }
        if (s.keep_sources) {
          for (int i = 0; i < 64; ++i) {
            double one;
            if (!voices[std::size_t(i)].sounding || !m.voice_value(i, 0, one)) continue;
            std::vector<double> all(kSources);
            for (int k = 0; k < kSources; ++k) m.voice_value(i, k, all[std::size_t(k)]);
            tr.source[voices[std::size_t(i)].id].push_back({pos, all});
          }
          std::vector<double> all(kSources);
          for (int k = 0; k < kSources; ++k) all[std::size_t(k)] = m.shared_value(k);
          tr.shared.push_back({pos, all});
        }
      }
      for (std::uint64_t i = pos; i < end; ++i)
        for (FakeVoice& v : voices) {
          if (!v.sounding) continue;
          bool any = false;
          for (int e = 0; e < 4; ++e) {
            v.env[e] = v.held ? std::min(1.0, v.env[e] + 1 / (s.attack * (e + 1) * s.rate)) : std::max(0.0, v.env[e] - 1 / (s.release * (e + 1) * s.rate));
            any |= v.env[e] > 0;
          }
          if (!v.held && !any) v.sounding = false;
        }
      pos = end;
    }
  }
  tr.counts = m.counts();
  return tr;
}

// One route at a depth, in every corner
static std::uint32_t wire(Routes& r, int source, const Target& t, double depth, Polarity p = Polarity::Unipolar, Curve c = Curve::Linear, double lo = 0, double hi = 1) {
  std::uint32_t uid = 0;
  if (r.add(source, t, 15, &uid) != Refusal::None) std::printf("FAIL  the check's own route was refused\n"), ++g_fails;
  r.set(uid, -1, {true, p, c, depth, lo, hi});
  return uid;
}
static const Target kPos = engine_target(11, "osc1.tablePos"), kLevel = engine_target(12, "mix.osc1"), kTwo = engine_target(13, "osc2.tablePos");
static const Target kFx = fx_target(900, "slot1.cutoff", 0);
static Mapping* fresh(double rate, const Routes& r, const std::function<void(Mapping&)>& patch = {}, const Setup* s = nullptr) {
  Mapping* m = new Mapping;
  m->prepare(rate);
  if (patch) patch(*m);
  m->set_routes(r);
  if (s) m->transport(0, {s->tempo, s->num, s->den, 0, s->playing});
  m->reset();
  return m;
}
static Trace run(const Setup& s, const Routes& r, const std::vector<Ev>& score, const std::function<void(Mapping&)>& patch = {}) {
  Mapping* m = fresh(s.rate, r, patch, &s);
  Trace t = play(*m, s, score);
  delete m;
  return t;
}
// The largest gap between a note's source and a closed form, over its ticks from `from` on (samples after its start)
static double worst(const Trace& t, int id, int source, const std::function<double(std::uint64_t)>& want, std::uint64_t from = 0, std::uint64_t to = ~0ull) {
  double w = 0;
  int n = 0;
  auto read = [&](const auto& rows, std::uint64_t zero) {
    for (const auto& [at, all] : rows)
      if (at >= zero + from && at - zero <= to) w = std::max(w, std::abs(all[std::size_t(source)] - want(at - zero))), ++n;
  };
  if (id < 0) read(t.shared, 0);
  else if (t.source.count(id)) read(t.source.at(id), t.on.at(id));
  return n ? w : 1e9;
}

static std::uint64_t instructions() {
#ifdef __APPLE__
  rusage_info_v4 u{};
  proc_pid_rusage(getpid(), RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t*>(&u));
  return u.ri_instructions;
#else
  return 0;   // counted on this project's Macs only
#endif
}

// Four per-note random LFOs, each on one target of 16 voices: what a sample of them costs. smooth 3: sample and hold
static double random_cost(int travel, int smooth) {
  Routes r;
  for (int n = 0; n < 4; ++n) wire(r, kLfo1 + n, engine_target(std::uint32_t(20 + n), "osc1.x"), 0.3, Polarity::Bipolar);
  Mapping* m = fresh(48000, r, [&](Mapping& x) { for (int n = 0; n < 4; ++n) x.set_lfo(n, kVoice, 1), x.set_lfo(n, kShape, smooth == 3 ? 1 : 2), x.set_lfo(n, kSmooth, smooth % 3), x.set_lfo(n, kTravel, travel); });
  std::vector<VoiceIn> v;
  for (int i = 0; i < 16; ++i) m->note_on(0, i, 0, 60, 1), v.push_back({i, i, 0, 60, 1, std::uint64_t(i + 1), true, {}});
  const std::uint64_t before = instructions();
  for (std::uint64_t k = 0; k < 1500; ++k) m->tick(k * 32, v.data(), 16);
  delete m;
  return double(instructions() - before) / 48000;
}

// ---- the groups --------------------------------------------------------------------------------------------------------------
static void table() {
  g_group = "table";
  Routes r;
  std::uint32_t first = 0;
  check(r.add(kLfo1, engine_target(1, "morph.x")) == Refusal::MorphPosition, "a route onto the morph position is refused", "%s", refusal_text(Refusal::MorphPosition));
  check(r.add(kLfo1, engine_target(1, "morph.y")) == Refusal::MorphPosition && r.size() == 0, "both axes, and nothing was kept");
  check(r.add(kLfo1, kPos, 1, &first) == Refusal::None && r.add(kLfo1, kPos, 1) == Refusal::Exists, "one route per source and target");
  check(r.add(kLfo1, kPos, 6) == Refusal::None && r.size() == 1 && r[0].corner[2].on && !r[0].corner[3].on, "another corner joins the same route");
  check(r[0].corner[0].depth == 0.25 && r[0].corner[0].polarity == Polarity::Bipolar, "a new route: depth 25, an LFO's own polarity");
  check(r.add(kLfo1, lfo_target(1, kShape)) == Refusal::BadTarget && r.add(kLfo1, lfo_target(1, kRate)) == Refusal::None, "an LFO's rate is a target, its kind is not");
  std::uint32_t wire1 = 0;
  check(r.add(kWheel, depth_target(first), 15, &wire1) == Refusal::None && r.add(kMacro1, depth_target(wire1)) == Refusal::NestedDepth, "a depth can be moved, one level deep");
  check(r.add(kSources, kPos) == Refusal::BadSource && r.add(-1, kPos) == Refusal::BadSource, "no such source");
  r.add(kVelocity, kPos);
  check(r.set(r[3].uid, -1, {true, Polarity::Control, Curve::Linear, 1, 0, 1}) == Refusal::None &&
            r.set(first, 0, {true, Polarity::Control, Curve::Linear, 1, 0, 1}) == Refusal::SecondControl, "one Control per target and corner");
  check(r.set(first, 0, {true, Polarity::Bipolar, Curve::Linear, NAN, 0, 1}) == Refusal::BadValue, "not a number");
  const int before = r.size();
  check(r.remove(first) == Refusal::None && r.size() == before - 2 && !r.find(wire1), "a removed route takes its depth wires with it");
  Routes full;
  int kept = 0;
  for (int i = 0; i < 70; ++i) kept += full.add(kLfo1 + i % 4, engine_target(std::uint32_t(100 + i), "osc1.x")) == Refusal::None;
  check(kept == 64 && full.size() == 64 && full.add(kWheel, kPos) == Refusal::Full, "the 65th route is refused", "%s", refusal_text(Refusal::Full));
}

static void sources() {
  g_group = "sources";
  // Every source alone onto one target at full depth: what the target hears is the source, or 2s - 1
  Setup s;
  s.keep_sources = true;
  Routes r;
  wire(r, kVelocity, kPos, 1);
  const Trace t = run(s, r, {{0.1, On, 1, 84, 0.7}, {0.15, On, 2, 36, 0.2}, {0.2, On, 3, 5, 1.0}, {0.3, Pres, 1, 0, 0.6}, {0.3, Slide, 1, 0, 0.3}, {0.3, Tune, 1, 0, 12.0},
                             {0.3, Press, 0, 0, 0.9}, {0.3, Wheel, 0, 0, 0.4}, {0.3, Bend, 0, 0, -0.5}, {0.3, Macro, 4, 0, 0.8}, {0.5, Off, 1, 0, 0.35}});
  auto is = [&](int id, int source, double want, const char* what) {
    const double w = worst(t, id, source, [&](std::uint64_t) { return want; }, id < 0 ? 19200 : 14400, 1u << 30);
    check(w < 1e-6, what, "%.2e", w);
  };
  is(1, kVelocity, 0.7, "velocity");
  is(1, kKey, 0.75, "key: C6 is 0.75");
  is(2, kKey, 0.25, "key: C2 is 0.25");
  is(3, kKey, 0, "key: 0 from C0 down");
  is(1, kMpePressure, 0.6, "MPE pressure is its own note's");
  is(2, kMpePressure, 0, "and no other's");
  is(1, kMpeSlide, 0.3, "MPE slide");
  is(1, kMpeBend, 0.5 + 12 / 96.0, "MPE bend: an octave in 48 semitones");
  is(1, kPressure, 0.9, "channel pressure");
  is(-1, kWheel, 0.4, "mod wheel");
  is(-1, kBend, 0.25, "pitch bend");
  is(-1, kMacro1 + 4, 0.8, "a macro");
  check(worst(t, 1, kMpeLift, [](std::uint64_t) { return 0.35; }, 24000) < 1e-6, "lift: the note-off's velocity");
  // PA-1's glide, against its closed form: two 6 ms poles in series after a step
  double w = 0;
  for (const auto& [at, all] : t.shared)
    if (at >= 14400) { const double x = double(at + 32 - 14400) / (0.006 * 48000); w = std::max(w, std::abs(all[kWheel] - 0.4 * (1 - (1 + x) * std::exp(-x)))); }
  check(w < 2e-6, "a wheel's step glides as two 6 ms poles", "%.2e", w);
  w = 0;
  for (int e = 0; e < 4; ++e) w = std::max(w, worst(t, 1, kEnv1 + e, [&](std::uint64_t n) { return std::min(1.0, double(n) / (0.05 * (e + 1) * 48000)); }, 0, 19000));
  check(w < 1e-9, "the four envelopes, each its own", "%.2e", w);
  bool random = true;
  double lo = 1, hi = 0;
  Setup many = s;
  many.seconds = 0.5;
  std::vector<Ev> score;
  for (int i = 0; i < 40; ++i) score.push_back({0.01 * i, On, 100 + i, 60, 1});
  const Trace d = run(many, r, score, [](Mapping& m) { m.set_seed(kLfos, 77); });
  for (int i = 0; i < 40; ++i) {
    const double want = ref::Stream("mod/random/note", {std::uint32_t(i + 1), 77}).next();
    random &= worst(d, 100 + i, kRandom, [&](std::uint64_t) { return want; }) == 0;
    lo = std::min(lo, want), hi = std::max(hi, want);
  }
  check(random && lo < 0.1 && hi > 0.9, "the random is its seed's, one draw per note", "%.3f to %.3f over 40", lo, hi);
}

static void laws() {
  g_group = "laws";
  double w = 0;
  for (Polarity p : {Polarity::Unipolar, Polarity::Bipolar, Polarity::Inverse, Polarity::Control})
    for (Curve c : {Curve::Linear, Curve::Exponential, Curve::Logarithmic})
      for (double v : {0.0, 0.2, 0.5, 0.8, 1.0}) {
        Routes r;
        wire(r, kVelocity, kPos, 0.6, p, c, 0.9, 0.3);
        Setup s;
        s.seconds = 0.05;
        const Trace t = run(s, r, {{0.01, On, 1, 60, v}});
        const double y = 2 * v - 1;
        const double want = p == Polarity::Unipolar ? 0.6 * ref::curve(c, v) : p == Polarity::Inverse ? -0.6 * ref::curve(c, v)
                            : p == Polarity::Bipolar ? 0.6 * (y < 0 ? -1 : 1) * ref::curve(c, std::abs(y)) : 0.9 - 0.6 * ref::curve(c, v);
        w = std::max(w, std::abs(t.at(1, 11, 2000) - want));
        double keep = 1;
        if (t.note.count(1) && t.note.at(1).count(11)) keep = t.note.at(1).at(11).back().keep;
        w = std::max(w, std::abs(keep - (p == Polarity::Control ? 0 : 1)));
      }
  check(w < 1e-12, "4 polarities x 3 curves x 5 values, and Control replaces the knob", "%.2e", w);
  Routes r;
  wire(r, kVelocity, kPos, 0.5);
  wire(r, kKey, kPos, 0.25, Polarity::Inverse);
  Setup s;
  s.seconds = 0.05;
  const Trace t = run(s, r, {{0.01, On, 1, 60, 0.8}});
  check(std::abs(t.at(1, 11, 2000) - (0.4 - 0.125)) < 1e-12, "routes on one target add");
  // Today's bank routes: scale x envelope x (1 - a + a x velocity), as a route and a depth wire (the wiring plan, step 3)
  Routes b;
  const double scale = 0.5, a = 0.7;
  wire(b, kVelocity, depth_target(wire(b, kEnv2, kPos, scale * (1 - a))), scale * a);
  Setup k;
  k.seconds = 0.4, k.keep_sources = true;
  const Trace o = run(k, b, {{0.01, On, 1, 60, 0.35}, {0.05, On, 2, 60, 0.9}, {0.2, Off, 1}});
  w = 0;
  for (int id : {1, 2})
    for (const auto& [at, all] : o.source.at(id)) w = std::max(w, std::abs(o.at(id, 11, at) - scale * all[kEnv2] * (1 - a + a * (id == 1 ? 0.35 : 0.9))));
  check(w < 1e-12, "a bank route with its velocity row is the same offset as today's", "%.2e", w);
  Routes wall;
  wire(wall, kVelocity, depth_target(wire(wall, kKey, kPos, 0.25)), 1, Polarity::Inverse);
  check(run(s, wall, {{0.01, On, 1, 60, 1.0}}).at(1, 11, 2000) == 0, "a depth moved below 0 stops there: it never turns a route over");
}

static void lfos() {
  g_group = "lfo";
  Setup s;
  s.seconds = 2, s.keep_sources = true;
  Routes r;
  wire(r, kLfo1, kPos, 1, Polarity::Bipolar);
  auto set = [](std::initializer_list<std::pair<int, double>> v) { std::vector<std::pair<int, double>> c(v); return [c](Mapping& m) { for (auto [p, x] : c) m.set_lfo(0, p, x); }; };
  const std::vector<Ev> note{{0.1, On, 1, 60, 1}, {0.4371, On, 2, 64, 1}};
  auto form = [&](const char* what, double tolerance, const Trace& t, int id, const std::function<double(double)>& y, const ref::Jumps& jumps = {}) {   // y of seconds
    const double on = id < 0 ? 0 : double(t.on.at(id));
    const double w = worst(t, id, kLfo1, [&](std::uint64_t n) { return (y(double(n) / s.rate) + 1) / 2 + jumps.left(on + double(n)); });
    check(w <= tolerance, what, "%.2e", w);
  };
  form("a shared 3 Hz sine from the load", 1e-9, run(s, r, note, set({{kRate, 3}})), -1, [](double t) { return ref::sine5(3 * t); });
  form("start phase 90", 1e-9, run(s, r, note, set({{kRate, 3}, {kPhase, 90}})), -1, [](double t) { return ref::sine5(3 * t + 0.25); });
  form("0.02 Hz and 40 Hz: slow", 1e-9, run(s, r, note, set({{kRate, 0.02}})), -1, [](double t) { return ref::sine5(0.02 * t); });
  form("fast", 1e-9, run(s, r, note, set({{kRate, 40}})), -1, [](double t) { return ref::sine5(40 * t); });
  form("per note, free running: it is where the shared one is", 1e-9, run(s, r, note, set({{kRate, 3}, {kVoice, 1}})), 2, [](double t) { return ref::sine5(3 * (t + 20981 / 48000.)); });
  form("per note, retriggered: from the note's own start", 1e-9, run(s, r, note, set({{kRate, 3}, {kVoice, 1}, {kRetrig, 1}, {kPhase, 36}})), 2, [](double t) { return ref::sine5(3 * t + 0.1); });
  Trace t = run(s, r, note, set({{kRate, 2.3}, {kRetrig, 1}}));
  double w = 0;
  ref::Jumps over;   // the first note finds silence, where nothing hears the jump
  over.event(20981, ref::sine5(2.3 * (20981 - 4800) / 48000), 0);
  for (const auto& [at, all] : t.shared) {
    const double n = double(at) / 48000, from = n >= 0.4371 ? double(std::llround(0.4371 * 48000)) / 48000 : n >= 0.1 ? 0.1 : 0;
    w = std::max(w, std::abs(all[kLfo1] - (ref::sine5(2.3 * (n - from)) + 1) / 2 - over.left(double(at))));
  }
  check(w < 1e-7, "shared and retriggered: every note starts it over", "%.2e", w);
  auto drawn = [&](std::initializer_list<std::array<double, 3>> pts) {
    Shape sh;
    for (auto& p : pts) { for (int c = 0; c < 4; ++c) sh.p[sh.n].t[c] = p[0], sh.p[sh.n].y[c] = p[1], sh.p[sh.n].u[c] = p[2]; sh.p[sh.n].id = std::uint32_t(sh.n); ++sh.n; }
    return [sh](Mapping& m) { m.set_shape(0, sh); m.set_lfo(0, kRate, 2); };
  };
  form("triangle", 1e-9, run(s, r, note, drawn({{0, 0, 0}, {.25, 1, 0}, {.5, 0, 0}, {.75, -1, 0}, {1, 0, 0}})), -1,
       [](double x) { const double p = 2 * x - std::floor(2 * x); return p < .25 ? 4 * p : p < .75 ? 2 - 4 * p : 4 * p - 4; });
  auto repeat = [](double hz, double from, int n, double before, double after) {   // the same jump once a cycle
    ref::Jumps j;
    for (int k = 0; k < n; ++k) j.own((from + k) / hz * 48000, before, after);
    return j;
  };
  form("ramp up", 1e-7, run(s, r, note, drawn({{0, -1, 0}, {1, 1, 0}})), -1, [](double x) { return 2 * (2 * x - std::floor(2 * x)) - 1; }, repeat(2, 1, 4, 1, -1));
  ref::Jumps square = repeat(2, 1, 4, -1, 1);
  for (auto j : repeat(2, 0.5, 4, 1, -1).at) square.at.push_back(j);
  form("a square: two points at one time", 1e-7, run(s, r, note, drawn({{0, 1, 0}, {.5, 1, 0}, {.5, -1, 0}, {1, -1, 0}})), -1, [](double x) { return 2 * x - std::floor(2 * x) < .5 ? 1.0 : -1.0; }, square);
  form("the last point's level holds to the cycle's end", 1e-7, run(s, r, note, drawn({{0, 0, 1.25}, {.5, 1, 0}})), -1,
       [](double x) { const double p = 2 * x - std::floor(2 * x); return p < .5 ? ref::bend(2 * p, 1.25) : 1.0; }, repeat(2, 1, 4, 1, 0));
  ref::Jumps nearly = repeat(2, 1, 4, 1, -1);
  for (auto j : repeat(2, 0.5001, 4, -1, 1).at) nearly.at.push_back(j);
  form("a rise over within a tick glides as a step does", 1e-7, run(s, r, note, drawn({{0, -1, 0}, {.5, -1, 0}, {.5001, 1, 0}, {1, 1, 0}})), -1, [](double x) { const double p = 2 * x - std::floor(2 * x); return p <= .5 ? -1.0 : 1.0; }, nearly);
  std::vector<std::array<double, 3>> many;   // 32 points crowded into the first third: each quicker than a tick, none of them a step
  for (int i = 0; i < 31; ++i) many.push_back({i / 93., std::sin(2 * kPi * i / 93.), 0});
  many.push_back({1, 0, 0});
  Shape crowd;
  for (const auto& q : many) { for (int k = 0; k < 4; ++k) crowd.p[crowd.n].t[k] = q[0], crowd.p[crowd.n].y[k] = q[1]; crowd.p[crowd.n].id = std::uint32_t(crowd.n); ++crowd.n; }
  form("a curve drawn in many short segments is no row of steps", 1e-9, run(s, r, note, [&](Mapping& m) { m.set_shape(0, crowd), m.set_lfo(0, kRate, 40); }), -1, [&](double x) {
    const double p = 40 * x + 1e-13 - std::floor(40 * x + 1e-13);
    std::size_t i = 0;
    while (i + 2 < many.size() && many[i + 1][0] <= p) ++i;
    return many[i][1] + (many[i + 1][1] - many[i][1]) * (p - many[i][0]) / (many[i + 1][0] - many[i][0]);
  });
  // A rise is not a jump however fast it is drawn: 8 % of a cycle, in 4 ms and in 2.7 ms
  for (double hz : {20.0, 30.0})
    form(hz == 20 ? "a rise drawn over 4 ms is played as drawn" : "and one over 2.7 ms", 1e-9, run(s, r, note, [&](Mapping& m) { drawn({{0, -1, 0}, {.08, 1, 0}, {1, -1, 0}})(m); m.set_lfo(0, kRate, hz); }), -1,
         [hz](double x) { const double p = hz * x + 1e-13 - std::floor(hz * x + 1e-13); return p < .08 ? 2 * p / .08 - 1 : 1 - 2 * (p - .08) / .92; });

  // 6.9 Hz: no cycle starts exactly on a sample, where the last bit would decide the tick
  // Sample and hold, the random kind and the travels, against draws taken in order
  std::vector<double> d = ref::Stream("mod/lfo1/global", {5}).levels(100), d2 = ref::Stream("mod/lfo1/note", {2, 5}).levels(100);
  const double before = [] { ref::Stream z("mod/lfo1/global", {5}); z.a -= 0x6D2B79F5u; return 2 * z.next() - 1; }();
  auto hold = [](const std::vector<double>& v, double p) { return v[std::size_t(p + 1e-12)]; };
  auto draws = [](const std::vector<double>& v, double on) {   // S&H's jumps, from one draw to the next
    ref::Jumps j;
    for (int k = 1; k < 14; ++k) j.own(on + k / 6.9 * 48000, v[std::size_t(k - 1)], v[std::size_t(k)]);
    return j;
  };
  auto seeded = [&](std::initializer_list<std::pair<int, double>> v) { auto f = set(v); return [f](Mapping& m) { m.set_seed(0, 5); f(m); }; };
  form("S&H: a level a cycle, the seed's draws in order", 1e-7, run(s, r, note, seeded({{kRate, 6.9}, {kShape, 1}, {kTravel, 0}})), -1, [&](double x) { return hold(d, 6.9 * x); }, draws(d, 0));
  form("S&H per note: the second note has its own", 1e-7, run(s, r, note, seeded({{kRate, 6.9}, {kShape, 1}, {kTravel, 0}, {kVoice, 1}, {kRetrig, 1}})), 2, [&](double x) { return hold(d2, 6.9 * x); }, draws(d2, 20981));
  form("per note, Rewind: every note plays the first draws", 1e-7, run(s, r, note, seeded({{kRate, 6.9}, {kShape, 1}, {kTravel, 0}, {kVoice, 1}, {kRetrig, 1}, {kStrike, 2}})), 2, [&](double x) { return hold(d, 6.9 * x); }, draws(d, 20981));
  for (int smooth = 0; smooth < 3; ++smooth) {
    const char* names[] = {"random, linear", "random, cosine", "random, cubic"};
    form(names[smooth], 1e-9, run(s, r, note, seeded({{kRate, 6.9}, {kShape, 2}, {kTravel, 0}, {kSmooth, double(smooth)}})), -1, [&](double x) {
      const double p = 6.9 * x + 1e-13, f = p - std::floor(p);
      const std::size_t k = std::size_t(p);
      const double a = d[k], b = d[k + 1], z = k ? d[k - 1] : before, c = d[k + 2];
      if (smooth == 0) return a * (1 - f) + b * f;
      if (smooth == 1) return a + (b - a) * (0.5 - 0.5 * std::cos(kPi * f));
      const double m0 = (b - z) / 2, m1 = (c - a) / 2, f2 = f * f, f3 = f2 * f;   // the Hermite form of Catmull-Rom
      return std::clamp((2 * f3 - 3 * f2 + 1) * a + (f3 - 2 * f2 + f) * m0 + (3 * f2 - 2 * f3) * b + (f3 - f2) * m1, -1.0, 1.0);
    });
  }
  auto start_of = [](std::size_t k, double hz) { return std::ceil(double(k) / hz * 48000 - 1e-6) / 48000; };
  form("travel, Time: at the new level 80 ms after the cycle starts", 1e-6, run(s, r, note, seeded({{kRate, 6.9}, {kShape, 1}})), -1, [&](double x) {
    const std::size_t k = std::size_t(6.9 * x + 1e-9);
    if (k == 0) return d[0];
    const double tau = (x - start_of(k, 6.9)) / 0.08;
    return tau >= 1 ? d[k] : d[k - 1] + (d[k] - d[k - 1]) * (1 - std::pow(0.01, tau)) / 0.99;
  });
  {   // Rate and Spring, sample by sample here; the core only at ticks
    Trace a = run(s, r, note, seeded({{kRate, 6.9}, {kShape, 1}, {kTravel, 2}, {kTravelRate, 6}}));
    Trace b = run(s, r, note, seeded({{kRate, 6.9}, {kShape, 1}, {kTravel, 3}, {kSpringHz, 5}, {kSpringZeta, 0.2}}));
    double y = d[0], z = d[0], v = 0, wa = 0, wb = 0, top = 0;
    std::size_t row = 0;
    for (int n = 0; n < 96000 && row < a.shared.size(); ++n) {
      if (n) {
        const double goal = hold(d, 6.9 * n / 48000.0);
        y += std::clamp(goal - y, -12 / 48000.0, 12 / 48000.0);
        const double om = 2 * kPi * 5;
        v += (om * om * (goal - z) - 2 * 0.2 * om * v) / 48000, z += v / 48000;
        if (z > 1 || z < -1) z = z > 1 ? 1 : -1, v = 0;
        top = std::max(top, std::abs(z - goal));
      }
      if (n % 32 == 0) wa = std::max(wa, std::abs(a.shared[row].second[kLfo1] - (y + 1) / 2)), wb = std::max(wb, std::abs(b.shared[row].second[kLfo1] - (z + 1) / 2)), ++row;
    }
    check(wa < 1e-9, "travel, Rate: a straight line at its rate", "%.2e", wa);
    check(wb < 1e-9 && top > 0.5, "travel, Spring: the damped spring, step for step", "%.2e", wb);
  }
  {   // The same over a wave that moves inside its cycle, at each smoothing and both travels
    double w2 = 0;
    for (int smooth = 0; smooth < 3; ++smooth)
      for (int travel : {2, 3}) {
        const Trace a = run(s, r, note, seeded({{kRate, 6.9}, {kShape, 2}, {kSmooth, double(smooth)}, {kTravel, double(travel)}, {kTravelRate, 4}, {kSpringHz, 5}, {kSpringZeta, 0.2}}));
        auto wave = [&](int n) {
          const double p = 6.9 * n / 48000.0 + 1e-13, f = p - std::floor(p);
          const std::size_t k = std::size_t(p);
          const double y0 = d[k], y1 = d[k + 1], z = k ? d[k - 1] : before, c = d[k + 2];
          if (smooth == 0) return y0 + (y1 - y0) * f;
          if (smooth == 1) return y0 + (y1 - y0) * (0.5 - 0.5 * std::cos(kPi * f));
          const double m0 = (y1 - z) / 2, m1 = (c - y0) / 2, f2 = f * f, f3 = f2 * f;
          return std::clamp((2 * f3 - 3 * f2 + 1) * y0 + (f3 - 2 * f2 + f) * m0 + (3 * f2 - 2 * f3) * y1 + (f3 - f2) * m1, -1.0, 1.0);
        };
        double y = wave(0), v = 0;
        for (int n = 0; n < 96000; ++n) {
          if (n) {
            const double goal = wave(n), om = 2 * kPi * 5;
            if (travel == 2) y += std::clamp(goal - y, -8 / 48000.0, 8 / 48000.0);
            else { v += (om * om * (goal - y) - 2 * 0.2 * om * v) / 48000, y += v / 48000; if (y > 1 || y < -1) y = y > 1 ? 1 : -1, v = 0; }
          }
          if (n % 32 == 0) w2 = std::max(w2, std::abs(a.shared[std::size_t(n / 32)].second[kLfo1] - (y + 1) / 2));
        }
      }
    check(w2 < 1e-9, "Rate and Spring after each smoothing, sample by sample", "%.2e", w2);
  }
  // LF-13: one cycle, then its last level; at the note-off it falls to 0 as osc 1's envelope releases
  auto env = [&](Mapping& m) { drawn({{0, -1, 0}, {.5, 1, 0}, {1, 0.2, 0}})(m); m.set_lfo(0, kVoice, 1); m.set_lfo(0, kEnvMode, 1); m.set_release(0.2, 0); };
  Setup e = s;
  e.release = 0.3;
  t = run(e, r, {{0.1, On, 1, 60, 1}, {1.1, Off, 1}}, env);
  w = worst(t, 1, kLfo1, [&](std::uint64_t n) { const double p = std::min(1.0, 2 * double(n) / 48000); return p < .5 ? 2 * p : 1 - 0.8 * (p - .5); }, 0, 47999);
  check(w < 1e-9, "envelope mode: one cycle, then it stays", "%.2e", w);
  w = worst(t, 1, kLfo1, [&](std::uint64_t n) { return 0.6 * std::max(0.0, 1 - double(n - 48000) / 9600); }, 48032);
  check(w < 4e-3, "and its release, seen from the tick after the note-off", "%.2e, a tick is %.2e", w, 0.6 * 32 / 9600);
  t = run(e, r, {{0.10005, On, 1, 60, 1}, {0.1003, Off, 1}}, [&](Mapping& m) { env(m), m.set_lfo(0, kVoice, 0); });
  check(t.shared[300].second[kLfo1] > 0 && t.shared.back().second[kLfo1] == 0, "a shared envelope lets go of a note shorter than a tick", "%.4f, then %.4f", t.shared[300].second[kLfo1], t.shared.back().second[kLfo1]);
  // A plucked envelope keeps its attack: 2, 3 and 5 ms up, then down to 300 ms
  w = 0;
  for (double ms : {2.0, 3.0, 5.0}) {
    t = run(s, r, {{0.1, On, 1, 60, 1}}, [&](Mapping& m) { drawn({{0, -1, 0}, {ms / 300, 1, 0}, {1, -1, 0}})(m); m.set_lfo(0, kRate, 1 / 0.3), m.set_lfo(0, kVoice, 1), m.set_lfo(0, kEnvMode, 1); });
    w = std::max(w, worst(t, 1, kLfo1, [&](std::uint64_t n) { const double x = double(n) / 48; return x < ms ? x / ms : std::max(0.0, 1 - (x - ms) / (300 - ms)); }));
  }
  check(w < 1e-9, "envelope mode: a 2 ms attack is a 2 ms attack", "%.2e", w);
  {   // A route that comes back after a long gap: its per-note LFO starts over, and what it missed is not played through
    Mapping* m = fresh(48000, r, [&](Mapping& x) { x.set_seed(0, 5), x.set_lfo(0, kVoice, 1), x.set_lfo(0, kShape, 1), x.set_lfo(0, kTravel, 3), x.set_lfo(0, kRate, 6.9); });
    Routes away;
    wire(away, kVelocity, kPos, 0.5);
    std::vector<VoiceIn> v;
    for (int i = 0; i < 8; ++i) m->note_on(0, i, 0, 60, 1), v.push_back({i, i, 0, 60, 1, std::uint64_t(i + 1), true, {}});
    std::uint64_t at = 0;
    for (int k = 0; k < 100; ++k, at += 32) m->tick(at, v.data(), 8);
    m->set_routes(away);
    for (int k = 0; k < 60000; ++k, at += 32) m->tick(at, v.data(), 8);
    m->set_routes(r);
    double off = 0, one = 0;
    std::uint64_t most = 0;
    for (int k = 0; k < 8; ++k, at += 32) {
      const std::uint64_t was = instructions();
      m->tick(at, v.data(), 8);
      most = std::max(most, instructions() - was);
      for (int i = 0; i < 8; ++i) m->voice_value(i, kLfo1, one), off = std::max(off, std::abs(one - (ref::Stream("mod/lfo1/note", {std::uint32_t(i + 1), 5}).levels(1)[0] + 1) / 2));
    }
    check(off < 1e-12 && most < 400000, "a route back after 40 s: its LFO starts over, in a tick's work", "%.2e, %llu instructions at most", off, (unsigned long long)most);
    delete m;
  }
  Routes two = r;
  wire(two, kLfo2, kLevel, 0.5, Polarity::Bipolar);
  Trace pair = run(s, two, note, [&](Mapping& m) { seeded({{kRate, 6.9}, {kShape, 1}, {kTravel, 0}})(m); m.set_lfo(1, kShape, 1); m.set_lfo(1, kRate, 7); m.set_lfo(1, kTravel, 0); m.set_seed(1, 5); });
  int same = 0;
  for (const auto& [at, all] : pair.shared) same += all[kLfo1] == all[kLfo2];
  check(same == 0, "two LFOs at one seed still draw apart");
}

static void song() {
  g_group = "tempo";
  Setup s;
  s.seconds = 4, s.keep_sources = true;
  Routes r;
  wire(r, kLfo1, kPos, 1, Polarity::Bipolar);
  auto patch = [](double division, bool voice, bool retrig, int kind) {
    return [=](Mapping& m) { m.set_lfo(0, kSync, 1); m.set_lfo(0, kDivision, division); m.set_lfo(0, kVoice, voice); m.set_lfo(0, kRetrig, retrig); m.set_lfo(0, kShape, kind); m.set_lfo(0, kTravel, 0); };
  };
  // 120 bpm; 90 from 1 s; to bar 9 at 2 s; stopped at 3 s, playing again from there at 3.5 s
  const std::vector<Ev> score{{0.05, On, 1, 60, 1}, {1, Tempo, 0, 0, 90}, {2, Jump, 0, 0, 32}, {3, Stop}, {3.5, Play}};
  auto quarters = [](double t) { return t < 1 ? 2 * t : t < 2 ? 2 + 1.5 * (t - 1) : 32 + 1.5 * (t - 2); };   // it runs on at tempo while stopped
  auto back = [&](double t) { return t < 3.5 ? quarters(t) : 33.5 + 1.5 * (t - 3.5); };
  const Trace t = run(s, r, score, patch(9, false, false, 0));
  auto leaps = [&](double length) {   // the locate at 2 s, and at 3.5 s the host's own place after half a second stopped
    ref::Jumps j;
    j.event(96000, ref::sine5(3.5 / length + 1e-13), ref::sine5(32 / length + 1e-13)), j.event(168000, ref::sine5(34.25 / length + 1e-13), ref::sine5(33.5 / length + 1e-13));
    return j;
  };
  const ref::Jumps g0 = leaps(1);
  double w = worst(t, -1, kLfo1, [&](std::uint64_t n) { return (ref::sine5(back(double(n) / 48000)) + 1) / 2 + g0.left(double(n)); });
  check(w < 1e-7, "a quarter-note sine sits on the song through a tempo change, a jump, a stop and a start", "%.2e", w);
  struct Len { int i; double quarters; const char* name; };
  for (Len l : {Len{0, 1 / 8., "1/32"}, {4, 1 / 3., "1/8T"}, {8, 0.75, "1/8D"}, {15, 3.5, "1 bar of 7/8"}, {13, 7 / 3., "1 bar T of 7/8"}, {21, 14, "4 bars of 7/8"}}) {
    Setup m = s;
    m.num = 7, m.den = 8;
    const Trace q = run(m, r, score, patch(l.i, false, false, 0));
    const ref::Jumps g = leaps(l.quarters);
    w = worst(q, -1, kLfo1, [&](std::uint64_t n) { return (ref::sine5(back(double(n) / 48000) / l.quarters + 1e-13) + 1) / 2 + g.left(double(n)); });
    check(w < 1e-7, l.name, "%.2e", w);
  }
  const Trace n = run(s, r, score, patch(9, true, true, 0));
  w = worst(n, 1, kLfo1, [&](std::uint64_t k) { const double x = double(k) / 48000 + 0.05; return (ref::sine5(x < 1 ? 2 * (x - 0.05) : 1.9 + 1.5 * (x - 1)) + 1) / 2; });
  check(w < 1e-9, "synced and retriggered: a cycle from the note at the tempo, which a jump leaves alone", "%.2e", w);
  const Trace f = run(s, r, score, patch(9, true, false, 0));
  w = worst(f, 1, kLfo1, [&](std::uint64_t k) { return (ref::sine5(back(double(k) / 48000 + 0.05)) + 1) / 2 + g0.left(double(k) + 2400); });
  check(w < 1e-7, "per note and synced: on the song", "%.2e", w);
  // The same bar meets the same draw, whatever was played before it
  Setup longer = s;
  longer.seconds = 6;
  const Trace a = run(longer, r, {{0.05, On, 1, 60, 1}, {4, Jump, 0, 0, 0}}, patch(9, false, false, 1));
  bool again = true, moves = false;
  for (std::size_t i = 300; i < 96000 / 32; ++i) {   // past the glide over the jump
    again &= a.shared[i].second[kLfo1] == a.shared[i + 192000 / 32].second[kLfo1];
    moves |= a.shared[i].second[kLfo1] != a.shared[300].second[kLfo1];
  }
  check(again && moves, "sample and hold on the song: the same bar, the same draws");
  // Free LFOs ignore the transport
  const Trace g = run(s, r, score, [](Mapping& m) { m.set_lfo(0, kRate, 3); });
  w = worst(g, -1, kLfo1, [&](std::uint64_t k) { return (ref::sine5(3 * double(k) / 48000) + 1) / 2; });
  check(w < 1e-9, "a free LFO ignores the tempo and the jump", "%.2e", w);
}

static void starts() {
  g_group = "start";
  Setup s;
  s.seconds = 0.6;
  Routes r;
  wire(r, kVelocity, kPos, 0.5);
  wire(r, kLfo1, kLevel, 0.4, Polarity::Bipolar);
  wire(r, kLfo2, kTwo, 0.3, Polarity::Bipolar);
  wire(r, kMpePressure, kTwo, 0.3);
  const auto patch = [](Mapping& m) {
    m.set_lfo(0, kRate, 5), m.set_lfo(0, kVoice, 1), m.set_lfo(0, kRetrig, 1), m.set_lfo(0, kPhase, 60);
    m.set_lfo(1, kRate, 4);
  };
  // Samples that are no control tick, with the MPE value of each note just before its note-on
  const double at[] = {4801 / 48000., 9629 / 48000., 14431 / 48000.};
  std::vector<Ev> score;
  for (int i = 0; i < 3; ++i) score.push_back({at[i], Pres, i + 1, 0, 0.2 * (i + 1)}), score.push_back({at[i], On, i + 1, 50 + i, 0.3 + 0.2 * i}), score.push_back({at[i], Pres, i + 1, 0, 0.25 * (i + 1)});
  score.push_back({24007 / 48000., On, 4, 70, 0.9});   // and one with nothing after its note-on
  const Trace t = run(s, r, score, patch);
  double w = std::max(std::abs(t.at(4, 11, 24007) - 0.45), std::abs(t.at(4, 13, 24007) - 0.3 * ref::sine5(4 * 24007 / 48000.)));
  for (int i = 0; i < 3; ++i) {
    const std::uint64_t n = std::uint64_t(std::llround(at[i] * 48000));
    w = std::max(w, std::abs(t.at(i + 1, 11, n) - 0.5 * (0.3 + 0.2 * i)));
    w = std::max(w, std::abs(t.at(i + 1, 12, n) - 0.4 * ref::sine5(1 / 6.)));
    w = std::max(w, std::abs(t.at(i + 1, 13, n) - (0.3 * ref::sine5(4 * at[i]) + 0.3 * 0.25 * (i + 1))));
  }
  check(w < 1e-9, "a note between ticks has its velocity, its LFOs and its MPE at its own first sample", "%.2e", w);
  // What a note brings sets where its own wave starts: velocity, random, a macro, MPE after the note-on, another LFO
  w = 0;
  for (bool voice : {true, false})
    for (int source : {int(kVelocity), int(kRandom), int(kMacro1), int(kMpePressure), int(kLfo2)}) {
      Routes p;
      wire(p, kLfo1, kPos, 1, Polarity::Bipolar), wire(p, source, lfo_target(0, kPhase), 0.5);
      Setup k = s;
      k.keep_sources = true;
      const Trace q = run(k, p, {{9629 / 48000., On, 1, 60, 0.7}, {9629 / 48000., Pres, 1, 0, 0.7}}, [&](Mapping& m) {
        m.set_macro(0, 0.7), m.set_lfo(0, kRate, 3), m.set_lfo(0, kRetrig, 1), m.set_lfo(0, kVoice, voice);
        m.set_lfo(1, kVoice, 1), m.set_lfo(1, kRetrig, 1), m.set_lfo(1, kPhase, 126);
      });
      const double v = source == kRandom ? ref::Stream("mod/random/note", {1, 1}).next() : source == kLfo2 ? (ref::sine5(0.35) + 1) / 2 : 0.7;
      w = std::max({w, std::abs(q.at(1, 11, 9629) - ref::sine5(0.5 * v)), worst(q, 1, kLfo1, [&](std::uint64_t n) { return (ref::sine5(3 * double(n) / 48000 + 0.5 * v) + 1) / 2; })});
    }
  check(w < 1e-9, "a route onto a start phase is read from the note it starts", "%.2e", w);
  Setup mono = s;
  mono.mono = true, mono.keep_sources = true;
  const Trace g = run(mono, r, {{0.1, On, 1, 60, 1.0}, {0.33, On, 2, 60, 0.2}}, patch);
  double step = 0, last = 0.5;
  for (const Point& p : g.note.at(2).at(11)) { step = std::max(step, std::abs(p.add - last)); last = p.add; }
  check(std::abs(last - 0.1) < 1e-6 && step < 0.05, "a legato note glides to its velocity, it never steps", "largest step %.3f of 0.4", step);
  const double phase = worst(g, 2, kLfo1, [&](std::uint64_t n) { return (ref::sine5(5 * (double(n) / 48000 + 0.23) + 1 / 6.) + 1) / 2; });
  check(phase < 1e-9, "and its voice's LFO runs on", "%.2e", phase);
  Routes env;
  wire(env, kVelocity, depth_target(wire(env, kEnv2, kPos, 0.1)), 0.4);
  const Trace e = run(mono, env, {{0.1, On, 1, 60, 1.0}, {0.33, On, 2, 60, 0.2}});
  const double held = e.note.count(2) ? e.note.at(2).at(11).back().add : e.note.at(1).at(11).back().add;   // nothing moved: the voice was told nothing more
  check(std::abs(held - 0.5) < 1e-9, "but an envelope's route keeps the strike's, as the envelope does", "%.4f of 0.5", held);
}

static std::vector<Ev> busy(double rate) {
  std::vector<Ev> s;
  for (int i = 0; i < 24; ++i) {
    const double t = 0.013 + i * 0.0731;
    s.push_back({t, On, i, 40 + (i * 7) % 40, 0.2 + 0.03 * i, i % 3});
    s.push_back({t + 0.21, Off, i, 0, 0.5});
    s.push_back({t + 0.05, Pres, i, 0, 0.04 * i});
    s.push_back({t + 0.07, Tune, i, 0, i - 12.0});
  }
  for (int i = 0; i < 60; ++i) s.push_back({0.02 + i * 0.03, Wheel, 0, 0, std::fmod(i * 0.37, 1.0)}), s.push_back({0.025 + i * 0.03, Bend, 0, 0, std::sin(i * 0.5)});
  s.push_back({0.5 + 3 / rate, Tempo, 0, 0, 97}), s.push_back({0.9, Jump, 0, 0, 7.3}), s.push_back({1.1, Stop}), s.push_back({1.3, Play});
  s.push_back({0.4, Do, 0, 0, 0, 0, [](Mapping& m) { m.set_lfo(2, kSpringZeta, 0.1); }});
  s.push_back({0.7, Do, 0, 0, 0, 0, [](Mapping& m) { Morph q; q.on = true; corner_weights(0.8, 0.3, q.w); m.set_morph(q); }});
  return s;
}
static void busy_patch(Mapping& m) {
  for (int c = 0; c < 4; ++c) m.set_lfo(0, kRate, 2 + 3 * c, c);
  m.set_lfo(0, kVoice, 1);
  m.set_lfo(1, kShape, 1), m.set_lfo(1, kRate, 11), m.set_lfo(1, kRetrig, 1), m.set_lfo(1, kSync, 1), m.set_lfo(1, kDivision, 3);
  m.set_lfo(2, kShape, 2), m.set_lfo(2, kSmooth, 2), m.set_lfo(2, kTravel, 3), m.set_lfo(2, kVoice, 1), m.set_lfo(2, kRetrig, 1), m.set_lfo(2, kRate, 9);
  m.set_lfo(3, kSync, 1), m.set_lfo(3, kVoice, 1), m.set_lfo(3, kDivision, 4);
  Morph q;
  q.on = true, q.law = MorphLaw::Quantum;
  corner_weights(0.3, 0.4, q.w);
  m.set_morph(q);
}
static Routes busy_routes() {
  Routes r;
  const std::uint32_t a = wire(r, kLfo1, kPos, 0.5, Polarity::Bipolar);
  wire(r, kEnv2, kPos, 0.4), wire(r, kLfo2, kLevel, 0.3), wire(r, kLfo3, kTwo, 0.6, Polarity::Bipolar, Curve::Exponential), wire(r, kLfo4, kLevel, 0.4, Polarity::Inverse);
  wire(r, kWheel, depth_target(a), 0.5), wire(r, kRandom, kTwo, 0.2, Polarity::Bipolar), wire(r, kMpePressure, kFx, 0.5), wire(r, kBend, kFx, 0.3, Polarity::Bipolar);
  wire(r, kMpeBend, lfo_target(0, kRate), 0.4, Polarity::Bipolar), wire(r, kLfo2, lfo_target(3, kPhase), 0.5), wire(r, kEnv3, lfo_target(2, kSpringHz), 0.5);
  wire(r, kLfo4, lfo_target(1, kPhase), 0.2);   // a loop: 2 moves 4, 4 moves 2
  return r;
}
static void blocks() {
  g_group = "blocks";
  for (double rate : {44100.0, 48000.0, 96000.0}) {
    Setup s;
    s.rate = rate, s.seconds = 2.2, s.keep_log = true;
    std::vector<std::string> first;
    bool same = true;
    for (const std::vector<int>& b : std::vector<std::vector<int>>{{256}, {1}, {7}, {32}, {64}, {441}, {1024}, {4096}, {13, 500, 1, 90}}) {
      s.blocks = b;
      const Trace t = run(s, busy_routes(), busy(rate), busy_patch);
      if (first.empty()) first = t.log;
      same &= t.log == first;
    }
    check(same && first.size() > 5000, "every offset the same, bit for bit, at 9 block patterns", "%.0f Hz, %zu offsets", rate, first.size());
  }
}

static void morphs() {
  g_group = "morph";
  // The spec's own table of picks (acceptance 34.3), at (0.35, 0.6), T 1, h 0.3
  const char* keys[] = {"osc1.blade1.mode", "osc1.baseWave", "osc1.unison", "osc2.blade2.wave", "sub.wave", "noise.type", "env1.attack", "osc1.coupling"};
  const std::pair<std::uint32_t, const char*> rows[] = {{1, "CCDBACDD"}, {1024, "CCCBACCC"}, {9999, "CBCACDDC"}};
  int right = 0;
  for (auto [seed, want] : rows)
    for (int i = 0; i < 8; ++i) {
      Morph m;
      corner_weights(0.35, 0.6, m.w);
      m.seed = seed;
      right += quantum_pick(keys[i], m) == want[i] - 'A';
    }
  check(right == 24, "the quantum pick is the engine's own", "%d of 24", right);
  // Each corner its own depth
  Routes r;
  const std::uint32_t uid = wire(r, kMacro1, kPos, 0.1);
  const double depth[4] = {0.1, 0.5, 0.9, 0.3};
  for (int c = 0; c < 4; ++c) r.set(uid, c, {c != 3, Polarity::Unipolar, Curve::Linear, depth[c], 0, 1});
  Setup s;
  s.seconds = 0.4;
  auto law = [&](MorphLaw l, double x, double y, unsigned on = 15) {
    return [=](Mapping& m) { m.set_macro(0, 1); Morph q; q.on = true, q.law = l; corner_weights(x, y, q.w); m.set_morph(q); m.set_on_corners(0, on); };
  };
  const std::vector<Ev> note{{0.1, On, 1, 60, 1}};
  double w = 0;
  for (double x : {0.0, 0.35, 1.0})
    for (double y : {0.0, 0.6, 1.0}) {
      const double want = (1 - x) * (1 - y) * 0.1 + x * (1 - y) * 0.5 + (1 - x) * y * 0.9;   // corner D has no instance
      w = std::max(w, std::abs(run(s, r, note, law(MorphLaw::Blend, x, y)).at(1, 11, 9600) - want));
    }
  check(w < 1e-12, "Blend: a route's depth is its corners' weighed, an absent one weighing 0", "%.2e", w);
  Morph q;
  corner_weights(0.35, 0.6, q.w);
  const int pick = quantum_pick("osc1.tablePos", q);
  check(std::abs(run(s, r, note, law(MorphLaw::Quantum, 0.35, 0.6)).at(1, 11, 9600) - (pick == 3 ? 0 : depth[pick])) < 1e-12, "Quantum: the target's own pick, whole", "corner %c", 'A' + pick);
  check(std::abs(run(s, r, note, law(MorphLaw::Blend, 0.5, 0.0, 2)).at(1, 11, 9600) - 0.5) < 1e-12, "a corner where the source is off does not count (MO-26)");
  // Each source its own switch: with only corner B's on, its targets hear B's depth and every other source's hear both
  const std::pair<const char*, int> owned[] = {{"osc1.x", kOsc1}, {"mix.osc1", kOsc1}, {"osc2.x", kOsc2}, {"mix.osc2", kOsc2}, {"osc3.tablePos", kOsc3}, {"mix.osc3", kOsc3}, {"sub.x", kSub}, {"mix.sub", kSub}, {"noise.x", kNoise}, {"mix.noise", kNoise}, {"env1.x", kNoGroup}};
  Routes many;
  for (std::uint32_t i = 0; i < std::size(owned); ++i) {
    const std::uint32_t one = wire(many, kMacro1, engine_target(200 + i, owned[i].first), 0.1);
    many.set(one, 1, {true, Polarity::Unipolar, Curve::Linear, 0.5, 0, 1});
  }
  wire(many, kMacro1, fx_target(300, "slot1.x", 0), 0.1), many.set(many[many.size() - 1].uid, 1, {true, Polarity::Unipolar, Curve::Linear, 0.5, 0, 1});
  int own = 0;
  for (int group = 0; group <= kSlot1; ++group) {
    const Trace o = run(s, many, note, [&](Mapping& m) { law(MorphLaw::Blend, 0.5, 0)(m); m.set_on_corners(group, 2); });
    for (std::uint32_t i = 0; i < std::size(owned); ++i) own += std::abs(o.at(1, 200 + i, 9600) - (owned[i].second == group ? 0.5 : 0.3)) < 1e-12;
    own += std::abs(o.at(-1, 300, 9600) - (group == kSlot1 ? 0.5 : 0.3)) < 1e-12;
  }
  check(own == (kSlot1 + 1) * int(std::size(owned) + 1), "five sources and the first FX slot, each on its own switch", "%d of %d", own, (kSlot1 + 1) * int(std::size(owned) + 1));
  const Trace g = run(s, r, {{0.05, On, 1, 60, 1}, {0.2, Do, 0, 0, 0, 0, law(MorphLaw::Blend, 1, 0)}}, law(MorphLaw::Blend, 0, 0));
  w = 0;
  for (const Point& p : g.note.at(1).at(11))
    if (p.at >= 9600) w = std::max(w, std::abs(p.add - (0.5 - 0.4 * std::exp(-double(p.at + 32 - 9600) / (0.008 * 48000)))));
  check(w < 1e-6, "a jump of the pad glides by the morph's glide", "%.2e", w);
  check(run(s, r, note, [&](Mapping& m) { m.set_macro(0, 1); Morph off; off.audible = 2; m.set_morph(off); }).at(1, 11, 9600) == 0.9, "morph off: the audible corner's");
  // An LFO's rows have four values too
  Routes l;
  wire(l, kLfo1, kPos, 1, Polarity::Bipolar);
  Setup k = s;
  k.keep_sources = true;
  const Trace t = run(k, l, note, [&](Mapping& m) { for (int c = 0; c < 4; ++c) m.set_lfo(0, kRate, c & 1 ? 8 : 2, c); law(MorphLaw::Blend, 0.5, 0.2)(m); });
  w = worst(t, -1, kLfo1, [&](std::uint64_t n) { return (ref::sine5(4 * double(n) / 48000) + 1) / 2; });
  check(w < 1e-9, "an LFO's rate blends between corners: halfway from 2 to 8 Hz is 4", "%.2e", w);
}

static void settings() {
  g_group = "settings";
  // A macro on an LFO's rate: 1 Hz moved a third of the way up to 40
  Routes r;
  wire(r, kLfo1, kPos, 1, Polarity::Bipolar);
  wire(r, kMacro1, lfo_target(0, kRate), 0.5);
  Setup s;
  s.keep_sources = true, s.seconds = 1;
  const double top = std::pow(2000, std::log(50) / std::log(2000) + 0.2) * 0.02;   // v + 0.5 x 0.4, in the row's log law
  Trace t = run(s, r, {{0.1, On, 1, 60, 1}}, [](Mapping& m) { m.set_macro(0, 0.4); });
  double w = worst(t, -1, kLfo1, [&](std::uint64_t n) { return (ref::sine5(double(std::min<std::uint64_t>(n, 32)) / 48000 + (n > 32 ? top * double(n - 32) / 48000 : 0)) + 1) / 2; });
  double now = worst(t, -1, kLfo1, [&](std::uint64_t n) { return (ref::sine5(top * double(n) / 48000) + 1) / 2; });
  check(std::min(w, now) < 1e-9, "a macro moves a rate, in the row's own law", "%.2e", std::min(w, now));
  // Per voice: each note's own velocity sets its own LFO's rate
  Routes v;
  wire(v, kLfo1, kPos, 1, Polarity::Bipolar);
  wire(v, kVelocity, lfo_target(0, kRate), 0.5);
  t = run(s, v, {{0.1, On, 1, 60, 0.2}, {0.1, On, 2, 60, 0.8}}, [](Mapping& m) { m.set_lfo(0, kVoice, 1), m.set_lfo(0, kRetrig, 1); });
  w = 0;
  for (int id : {1, 2}) {
    const double f = std::pow(2000, std::log(50) / std::log(2000) + 0.5 * (id == 1 ? 0.2 : 0.8)) * 0.02;
    // One interval late: the first tick after the start still runs at 1 Hz (MS-34)
    double best = 1e9;
    for (int late : {0, 32}) best = std::min(best, worst(t, id, kLfo1, [&](std::uint64_t n) { return (ref::sine5(double(std::min<std::uint64_t>(n, std::uint64_t(late))) / 48000 + f * std::max(0.0, double(n) - late) / 48000) + 1) / 2; }));
    w = std::max(w, best);
  }
  check(w < 1e-9, "a per-note LFO takes its own note's velocity", "%.2e", w);
  // A loop settles within the walls instead of running away
  Routes loop;
  wire(loop, kLfo1, lfo_target(1, kRate), 1, Polarity::Bipolar), wire(loop, kLfo2, lfo_target(0, kRate), 1, Polarity::Bipolar), wire(loop, kLfo1, lfo_target(0, kPhase), 1), wire(loop, kLfo1, kPos, 1);
  t = run(s, loop, {{0.1, On, 1, 60, 1}});
  bool ok = true;
  for (const auto& [at, all] : t.shared) ok &= all[kLfo1] >= 0 && all[kLfo1] <= 1 && all[kLfo2] >= 0 && all[kLfo2] <= 1;
  check(ok && t.shared.size() == 1500, "two LFOs moving each other stay in range");
  // An LFO heard only through another still runs, and one that moves nothing heard does not
  Mapping* m = fresh(48000, r, [](Mapping& x) { x.set_lfo(0, kRate, 1); });
  Routes chain;
  wire(chain, kLfo2, lfo_target(0, kRate), 0.5), wire(chain, kLfo1, kPos, 1), wire(chain, kLfo3, lfo_target(3, kRate), 1);
  m->set_routes(chain), m->reset();
  for (std::uint64_t n = 0; n < 48000; n += 32) m->tick(n, nullptr, 0);
  check(m->lfo_position(1) > 0.9 && m->lfo_position(2) == 0 && m->lfo_position(3) == 0, "an LFO runs only if something it moves is heard");
  delete m;
}

static void shared() {
  g_group = "shared";
  Routes r;
  wire(r, kVelocity, kFx, 1);
  Setup s;
  s.seconds = 1.2;
  const Trace t = run(s, r, {{0.1, On, 1, 60, 0.3}, {0.3, On, 2, 60, 0.9}, {0.5, Off, 2}, {0.7, Off, 1}});
  auto at = [&](double x) { return t.at(-1, 900, std::uint64_t(x * 48000)); };
  check(std::abs(at(0.25) - 0.3) < 1e-6 && std::abs(at(0.45) - 0.9) < 1e-6, "an effect hears the newest held note");
  check(std::abs(at(0.65) - 0.3) < 1e-6, "and the older one once that is let go");
  check(std::abs(at(1.15) - 0.3) < 1e-6, "and keeps the last one's value with none held");
  double step = 0, last = 0;
  for (const Point& p : t.note.at(-1).at(900)) { if (p.at > 4832) step = std::max(step, std::abs(p.add - last)); last = p.add; }
  check(step < 0.045 * 0.6 && t.note.at(-1).at(900).front().add > 0.29, "it glides from one note to the next, and after silence it is there at once", "largest step %.4f of 0.6", step);
  // A shared source on a voice target is one event for every voice
  Routes w;
  wire(w, kLfo1, kPos, 1);
  std::vector<Ev> chord;
  for (int i = 0; i < 16; ++i) chord.push_back({0, On, i, 40 + i, 1});
  Setup k;
  k.seconds = 0.1;
  const Trace c = run(k, w, chord);
  check(c.offsets <= 150 + 32, "a shared source on 16 voices costs one event a tick, not 16", "%ld in 150 ticks", c.offsets);
}

static void quiet() {
  g_group = "quiet";
  Routes r;
  wire(r, kLfo1, kPos, 0), wire(r, kEnv2, kLevel, 0, Polarity::Inverse), wire(r, kVelocity, kFx, 0);
  Setup s;
  const Trace t = run(s, r, busy(48000));
  Mapping* m = fresh(48000, r);
  check(t.offsets == 0 && !m->active(), "routes at depth 0 send nothing, and the plug-in needn't split its blocks");
  Routes up = r;
  wire(up, kMacro1, depth_target(r[0].uid), 1);
  check(run(s, up, {{0.1, On, 1, 60, 1}}, [](Mapping& x) { x.set_macro(0, 1); }).offsets > 100, "but a depth 0 that something raises is heard");
  delete m;
}

// Every edit while a note holds: what a target hears moves no faster than the edit's glide
static void edits() {
  g_group = "edits";
  Routes base;
  const std::uint32_t uid = wire(base, kMacro1, kPos, 1);
  Routes less = base, none, more = base, turned = base;
  less.set(uid, -1, {true, Polarity::Unipolar, Curve::Linear, 0.2, 0, 1});
  turned.set(uid, -1, {true, Polarity::Inverse, Curve::Linear, 1, 0, 1});
  none = base, none.remove(uid);
  wire(more, kVelocity, kPos, 0.5, Polarity::Inverse);
  Routes moving;
  wire(moving, kLfo1, kPos, 1, Polarity::Bipolar);
  struct Case { const char* what; Routes from; std::function<void(Mapping&)> edit; double to; };
  Shape flat;
  flat.n = 1;
  for (double& y : flat.p[0].y) y = -1;
  const Case cases[] = {
      {"a depth moved", base, [=](Mapping& m) { m.set_routes(less); }, 0.2},
      {"a route removed", base, [=](Mapping& m) { m.set_routes(none); }, 0},
      {"a route added", base, [=](Mapping& m) { m.set_routes(more); }, 0.5},
      {"a polarity turned", base, [=](Mapping& m) { m.set_routes(turned); }, -1},
      {"a macro moved", base, [=](Mapping& m) { m.set_macro(0, 0); }, 0},
      {"an LFO's shape replaced", moving, [=](Mapping& m) { m.set_shape(0, flat); }, -1},
      {"an LFO made per note", moving, [=](Mapping& m) { m.set_lfo(0, kVoice, 1), m.set_lfo(0, kRetrig, 1); m.set_shape(0, flat); }, -1},
  };
  for (const Case& c : cases) {
    Setup s;
    s.seconds = 0.6;
    const Trace t = run(s, c.from, {{0.05, On, 1, 60, 1}, {0.25, Do, 0, 0, 0, 0, c.edit}}, [](Mapping& m) { m.set_macro(0, 1); m.set_lfo(0, kRate, 1); });
    double step = 0, last = 0, end = 0;
    for (const Point& p : t.note.at(1).at(11)) { if (p.at > 2432) step = std::max(step, std::abs(p.add - last)); last = end = p.add; }
    // The glide's steepest tick is 1/e of ci / tau: 0.041 of the way
    check(step < 2 * 0.045 && std::abs(end - c.to) < 1e-6, c.what, "largest step %.4f, ends at %.6f", step, end);
  }
  // Edits at every tick, as a host's automation and a dragged depth make them: nothing they don't touch may notice
  {
    Routes two;
    wire(two, kEnv2, kPos, 0.5), wire(two, kLfo1, kPos, 0.2, Polarity::Bipolar);
    const std::uint32_t other = wire(two, kLfo2, kLevel, 0.3, Polarity::Bipolar);
    Setup s;
    s.seconds = 0.6, s.keep_sources = true;
    std::vector<Ev> score{{0.1, On, 1, 60, 1}};
    for (int k = 0; k < 600; ++k)
      score.push_back({(4800 + 32 * k) / 48000., Do, 0, 0, 0, 0, [=](Mapping& m) {
                         Routes now = two;
                         now.set(other, -1, {true, Polarity::Bipolar, Curve::Linear, 0.3 + 0.001 * (k % 300), 0, 1});
                         m.set_routes(now);
                         m.set_lfo(0, kRate, 2 + 0.01 * k), m.set_lfo(0, kSpringHz, 1 + 0.01 * k), m.set_lfo(1, kRate, 1 + 0.02 * k), m.set_lfo(2, kRate, 1 + 0.02 * k);
                       }});
    const Trace t = run(s, two, score, [](Mapping& m) { m.set_lfo(0, kRate, 2); });
    double w = 0, p = 2 * 0.1;
    for (int k = 0; k < 600; ++k, p += (2 + 0.01 * (k - 1)) * 32 / 48000) w = std::max(w, std::abs(t.at(1, 11, std::uint64_t(4800 + 32 * k)) - 0.5 * std::min(1.0, 32 * k / 4800.) - 0.2 * ref::sine5(p)));
    check(w < 1e-9, "settings and another route changed at every tick: an envelope and an LFO move on untouched", "%.2e", w);
    Routes drag;
    const std::uint32_t held = wire(drag, kEnv2, kPos, 0);
    score.resize(1);
    for (int k = 0; k < 450; ++k)
      score.push_back({(4800 + 32 * k) / 48000., Do, 0, 0, 0, 0, [=](Mapping& m) { Routes now = drag; now.set(held, -1, {true, Polarity::Unipolar, Curve::Linear, k / 450., 0, 1}); m.set_routes(now); }});
    const Trace u = run(s, drag, score);
    w = 0;
    for (int k = 0; k < 450; ++k) w = std::max(w, std::abs(u.at(1, 11, std::uint64_t(4800 + 32 * k)) - k / 450. * std::min(1.0, 32 * k / 4800.)));
    check(w < 0.0125 / 0.3, "a depth dragged for 0.3 s is followed 12 ms behind", "%.4f at most", w);
  }
  // Every setting of an LFO flipped while it plays: a step of its own size glides, whatever caused it
  {
    using Set = std::vector<std::pair<int, double>>;
    struct Flip { const char* what; Set from, to; };
    const Flip flips[] = {{"sync", {}, {{kSync, 1}}}, {"a division", {{kSync, 1}}, {{kDivision, 13}}}, {"a phase on the song", {{kSync, 1}}, {{kPhase, 180}}}, {"envelope mode", {}, {{kEnvMode, 1}}},
                          {"S&H", {}, {{kShape, 1}, {kTravel, 0}}}, {"back from S&H", {{kShape, 1}, {kTravel, 0}}, {{kShape, 0}}}, {"a smoothing", {{kShape, 2}, {kTravel, 0}}, {{kSmooth, 2}}},
                          {"travel off", {{kShape, 1}, {kTravel, 2}, {kTravelRate, 0.5}}, {{kTravel, 0}}}, {"travel time", {{kShape, 1}, {kTravelTime, 0.02}}, {{kTravelTime, 4}}}};
    double worst_step = 0;
    const char* where = "";
    for (const Flip& f : flips)
      for (bool voice : {false, true})
        for (double at : {0.2503, 0.41, 0.507}) {   // 0.507: 7 ms into a cycle's travel
          Routes r;
          wire(r, kLfo1, kPos, 1), wire(r, kLfo1, kFx, 1);
          auto set = [](const Set& v) { return [=](Mapping& m) { for (auto [p, x] : v) m.set_lfo(0, p, x); }; };
          Setup s;
          s.seconds = 0.9;
          const Trace t = run(s, r, {{0, On, 1, 60, 1}, {at, Do, 0, 0, 0, 0, set(f.to)}}, [&](Mapping& m) { m.set_lfo(0, kRate, 2), m.set_lfo(0, kVoice, voice), m.set_seed(0, 5); set(f.from)(m); });
          for (int id : {1, -1}) {
            double last = NAN;
            const std::vector<Point>& all = t.note.at(id).at(id < 0 ? 900 : 11);
            for (const Point& p : all) {
              if (p.at > std::uint64_t(at * 48000) && p.at < std::uint64_t(at * 48000) + 33 && std::abs(p.add - last) > worst_step) worst_step = std::abs(p.add - last), where = f.what;
              last = p.add;
            }
          }
        }
    check(worst_step < 0.05 && worst_step > 0, "any setting flipped while it plays glides", "largest step %.4f, at %s", worst_step, where);
    // From one wave per note to one for all, and back, on a voice and on an effect
    Routes r;
    wire(r, kLfo1, kPos, 1), wire(r, kLfo1, kFx, 1);
    double step = 0;
    for (bool voice : {false, true}) {
      Setup s;
      s.seconds = 0.6;
      const Trace t = run(s, r, {{0.1, On, 1, 60, 1}, {0.2, On, 2, 60, 1}, {0.35, Do, 0, 0, 0, 0, [voice](Mapping& m) { m.set_lfo(0, kVoice, !voice); }}},
                          [voice](Mapping& m) { m.set_lfo(0, kRate, 1.7), m.set_lfo(0, kRetrig, 1), m.set_lfo(0, kPhase, 90), m.set_lfo(0, kVoice, voice); });
      for (int id : {1, 2, -1}) {
        double last = NAN;
        for (const Point& p : t.note.at(id).at(id < 0 ? 900 : 11)) { if (p.at > 16000) step = std::max(step, std::abs(p.add - last)); last = p.add; }
      }
    }
    check(step < 0.05, "an LFO turned per note, or back to global, glides on every voice and effect", "largest step %.4f", step);
    // The morph slides a drawn step across the place the wave is at
    Shape edge;
    edge.n = 4;
    const double when[4] = {0, 0.3, 0.3, 1}, high[4] = {1, 1, -1, -1};
    for (int i = 0; i < 4; ++i) { edge.p[i].id = std::uint32_t(i); for (int c = 0; c < 4; ++c) edge.p[i].t[c] = when[i] == 0.3 && c == 1 ? 0.7 : when[i], edge.p[i].y[c] = high[i]; }
    auto pad = [](double x) { return [x](Mapping& m) { Morph q; q.on = true, q.law = MorphLaw::Blend; corner_weights(x, 0, q.w); m.set_morph(q); }; };
    Setup s;
    s.seconds = 0.6;
    const Trace t = run(s, r, {{0.1, On, 1, 60, 1}, {0.3, Do, 0, 0, 0, 0, pad(1)}}, [&](Mapping& m) { m.set_shape(0, edge), m.set_lfo(0, kRate, 0.02), m.set_lfo(0, kPhase, 180), pad(0)(m); });
    double last = 0, most = 0;
    for (const Point& p : t.note.at(1).at(11)) { if (p.at > 9600) most = std::max(most, std::abs(p.add - last)); last = p.add; }
    check(most < 0.05 && std::abs(last - 1) < 1e-6, "a drawn step the morph slides past the wave's place glides", "largest step %.4f, ends at %.6f", most, last);
  }
  Routes fx;
  wire(fx, kMacro1, kFx, 1);
  Setup s;
  s.seconds = 0.6;
  const Trace t = run(s, fx, {{0.25, Do, 0, 0, 0, 0, [](Mapping& m) { m.set_routes(Routes{}); }}}, [](Mapping& m) { m.set_macro(0, 1); });
  double step = 0, last = 1;
  const std::vector<Point> told = t.note.count(-1) ? t.note.at(-1).at(900) : std::vector<Point>{};
  for (const Point& p : told) step = std::max(step, std::abs(p.add - last)), last = p.add;
  check(step < 0.045 && last == 0 && told.size() > 1 && told[0].add == 1, "an effect's route removed", "largest step %.4f, ends at %.6f", step, last);
}

// Random tables, settings, shapes, morphs, edits, notes and songs: what comes out is finite, no larger than its routes
// allow, and the same at two block sizes
static void storm() {
  g_group = "storm";
  int bad = 0, differ = 0;
  long offsets = 0, allocations = 0;
  for (std::uint32_t seed = 1; seed <= 60; ++seed) {
    ref::Stream u("storm", {seed});
    auto pick = [&](int n) { return int(u.next() * n); };
    auto table_of = [&] {
      Routes r;
      for (int i = 0, n = pick(20); i < n; ++i) {
        const int kind = pick(8);
        const Target t = kind < 4 ? engine_target(std::uint32_t(100 + pick(6)), pick(2) ? "osc1.x" : "osc2.y") : kind == 4 ? fx_target(900 + std::uint32_t(pick(3)), "fx.z", pick(3)) : kind == 5 && r.size() ? depth_target(r[pick(r.size())].uid) : lfo_target(pick(4), pick(kLfoParams));
        std::uint32_t uid = 0;
        if (r.add(pick(kSources), t, unsigned(pick(16)), &uid) != Refusal::None) continue;
        for (int c = 0; c < 4; ++c) r.set(uid, c, {pick(4) > 0, Polarity(pick(4)), Curve(pick(3)), u.next(), u.next(), u.next()});
      }
      return r;
    };
    auto patch = [&] {
      std::vector<std::array<double, 4>> rows;
      for (int i = 0; i < 40; ++i) { const int p = pick(kLfoParams); rows.push_back({double(pick(4)), double(p), from_v(row(p), u.next()), double(pick(5) - 1)}); }
      Shape sh;
      sh.n = pick(33);
      for (int i = 0; i < sh.n; ++i) { sh.p[i].id = std::uint32_t(i); for (int c = 0; c < 4; ++c) sh.p[i].t[c] = i ? u.next() : 0, sh.p[i].y[c] = 2 * u.next() - 1, sh.p[i].u[c] = 5 * u.next() - 2.5; }
      Morph m;
      m.on = pick(4) > 0, m.audible = pick(4), m.law = MorphLaw(pick(3)), m.temperature = 2 * u.next(), m.cohesion = u.next(), m.seed = std::uint32_t(pick(9999)), m.glide = pick(3) ? 0.05 * u.next() : 0;
      corner_weights(u.next(), u.next(), m.w);
      const int lfo = pick(4), group = pick(8);
      const unsigned on = unsigned(pick(16));
      return [=](Mapping& x) { for (auto& r : rows) x.set_lfo(int(r[0]), int(r[1]), r[2], int(r[3])); x.set_shape(lfo, sh); x.set_morph(m); x.set_on_corners(group, on); };
    };
    const Routes table = table_of();
    const auto first = patch();
    std::vector<Ev> score;
    for (int i = 0; i < 30; ++i) {
      const double t = u.next();
      score.push_back({t, On, i, pick(128), u.next(), pick(16)}), score.push_back({t + 0.3 * u.next(), Off, i, 0, u.next()});
      score.push_back({t + 0.1 * u.next(), What(Wheel + pick(6)), i, 0, u.next() * (pick(2) ? 1 : -1)});
      score.push_back({u.next(), pick(2) ? Tempo : Jump, 0, 0, 20 + 300 * u.next()});
      if (i % 6 == 0) { const auto p = patch(); score.push_back({u.next(), Do, 0, 0, 0, 0, p}); }
      if (i % 6 == 3) { const Routes r = table_of(); score.push_back({u.next(), Do, 0, 0, 0, 0, [r](Mapping& m) { m.set_routes(r); }}); }
    }
    Setup s;
    s.seconds = 1.2, s.keep_log = true, s.mono = seed % 4 == 0, s.release = 0.05;
    const Trace a = run(s, table, score, first);
    s.blocks = {37, 1, 1024, 300};
    const Trace b = run(s, table, score, first);
    differ += a.log != b.log;
    offsets += a.offsets, allocations += a.allocations;
    // 20 routes at depth 1 at most, twice over while one table gives way to another; a Control's residual the same
    for (const auto& [id, targets] : a.note)
      for (const auto& [target, points] : targets)
        for (const Point& p : points) bad += !(std::abs(p.add) <= 60) || !(p.keep >= -2 && p.keep <= 3);
  }
  check(bad == 0 && allocations == 0, "60 random patches with random edits: finite, bounded, nothing allocated", "%ld offsets, %d bad", offsets, bad);
  check(differ == 0, "and the same at two block patterns", "%d differ", differ);
}

static void limits() {
  g_group = "limits";
  Routes r;
  for (int i = 0; i < 64; ++i) wire(r, i % kSources, engine_target(std::uint32_t(100 + i), "osc1.x"), 0.5);
  Routes other;
  for (int i = 0; i < 64; ++i) wire(other, (i + 5) % kSources, engine_target(std::uint32_t(300 + i), "osc2.x"), 0.5);
  std::vector<Ev> score;
  for (int i = 0; i < 64; ++i) score.push_back({0.001 * i, On, i, 30 + i, 0.5});
  score.push_back({0.1, Do, 0, 0, 0, 0, [other](Mapping& m) { m.set_routes(other); }});
  for (int i = 0; i < 200; ++i) score.push_back({0.2 + 0.0005 * i, Off, i}), score.push_back({0.35 + 0.0005 * i, On, 64 + i, 30 + i % 64, 0.5});
  Setup s;
  s.seconds = 0.6, s.release = 0.01;
  Trace t = run(s, r, score, [](Mapping& m) { m.set_lfo(0, kVoice, 1), m.set_lfo(1, kVoice, 1); });
  check(t.counts.dropped_offsets == 0 && t.counts.cut_targets == 0 && t.offsets > 100000, "64 voices, 64 routes, and a whole new table: nothing lost", "%ld offsets", t.offsets);
  check(t.allocations == 0, "nothing allocated by any event, edit or tick", "%ld", t.allocations);
  // A third table inside the fade, every target still moving: what must go goes home, and is counted
  Routes three[3];
  for (int k = 0; k < 3; ++k)
    for (int i = 0; i < 64; ++i) wire(three[k], kMacro1 + i % 8, engine_target(std::uint32_t(100 + 200 * k + i), "sub.x"), 0.5);
  score[64].act = [r = three[1]](Mapping& m) { m.set_routes(r); };
  score.push_back({0.11, Do, 0, 0, 0, 0, [r = three[2]](Mapping& m) { m.set_routes(r); }});
  t = run(s, three[0], score, [](Mapping& m) { for (int i = 0; i < 8; ++i) m.set_macro(i, 1); });
  bool home = true;
  for (int i = 0; i < 128; ++i) home &= t.at(0, std::uint32_t(i < 64 ? 100 + i : 236 + i), 11400) == 0;
  check(t.counts.cut_targets == 64 && home && t.allocations == 0, "three tables in 10 ms: 64 targets are cut short, counted, and none is left behind", "%llu cut, home %d", (unsigned long long)t.counts.cut_targets, int(home));
#ifdef __APPLE__   // where instructions are counted
  const double plain = random_cost(0, 2), spring = random_cost(3, 2), rate = random_cost(2, 2);
  check(spring <= 3.5 * plain && rate <= 3.5 * plain, "Rate and Spring travel cost no more than 3.5 times none", "%.0f, %.0f and %.0f instructions a sample, 64 waves", rate, spring, plain);
#endif
  Mapping* m = fresh(48000, Routes{});
  check(!m->set_lfo(0, kRate, NAN) && !m->set_lfo(4, kRate, 1) && !m->set_lfo(0, kLfoParams, 1) && m->counts().refused == 3, "a bad setting is refused and counted");
  m->set_lfo(0, kRate, 1000);
  check(std::abs(m->lfo_value(0, kRate, 0) - 40) < 1e-9, "a setting stops at its row's end");
  int seen = 0;
  for (int i = 0; i < kParams; ++i) seen += row(i).def >= row(i).lo && row(i).def <= row(i).hi && std::abs(from_v(row(i), to_v(row(i), row(i).def)) - row(i).def) < 1e-9;
  check(seen == kParams && std::string(row(kLfoParams * 3 + kRate).key) == "lfo4.rate", "every row's default sits in its range and survives the round trip", "%d rows", seen);
  delete m;
}

// ---- cost ---------------------------------------------------------------------------------------------------------------------------
static void bench() {
  std::printf("instructions per sample at 48 kHz (a tick is %d samples); per voice in brackets\n", 32);
  for (int travel = 0; travel < 4; ++travel) {
    const char* names[] = {"None", "Time", "Rate", "Spring"};
    for (int smooth = 0; smooth < 4; ++smooth) std::printf("  4 per-note %-13s LFOs, 4 routes, 16 voices, travel %-6s %7.1f\n", smooth == 3 ? "S&H" : smooth == 2 ? "Random cubic" : smooth ? "Random cosine" : "Random linear", names[travel], random_cost(travel, smooth));
  }
  for (const char* kind : {"mixed", "shared", "swept"})
    for (int routes : {0, 16, 64})
      for (int n : {8, 16}) {
        Routes r;
        for (int i = 0; i < routes; ++i) {
          // mixed: a patch's spread, half per note. shared: all from two shared LFOs. swept: every source per note
          const int mixed[] = {kLfo1, kEnv2, kLfo3, kEnv3, kVelocity, kMacro1, kLfo2, kWheel}, per[] = {kEnv2, kLfo3, kEnv3, kLfo4};
          const int source = !std::strcmp(kind, "mixed") ? mixed[i % 8] : !std::strcmp(kind, "shared") ? kLfo1 + i % 2 : per[i % 4];
          wire(r, source, engine_target(std::uint32_t(100 + i / 2), "osc1.x"), 0.3, i % 3 ? Polarity::Bipolar : Polarity::Unipolar, Curve(i % 3));
        }
        Mapping* m = fresh(48000, r, [](Mapping& x) { x.set_lfo(2, kVoice, 1), x.set_lfo(3, kVoice, 1); });
        std::vector<VoiceIn> v(std::size_t(n), VoiceIn{});
        for (int i = 0; i < n; ++i) m->note_on(0, i, 0, 40 + i, 0.7), v[std::size_t(i)] = {i, i, 0, 40 + i, 0.7, std::uint64_t(i + 1), true, {}};
        const std::uint64_t ticks = 30000;
        for (std::uint64_t k = 0; k < 300; ++k) m->tick(k * 32, v.data(), n);
        long sent = 0;
        const std::uint64_t before = instructions();
        for (std::uint64_t k = 300; k < 300 + ticks; ++k) {
          for (int i = 0; i < n; ++i) for (double& e : v[std::size_t(i)].env) e = 0.5 + 0.4 * double(k % 1000) / 1000;
          if (m->active()) sent += long(m->tick(k * 32, v.data(), n).size());
        }
        const double per_sample = double(instructions() - before) / double(ticks * 32);
        std::printf("  %-6s %2d routes %2d voices  %7.1f  [%5.1f]  %5.1f offsets a tick\n", kind, routes, n, per_sample, per_sample / n, double(sent) / double(ticks));
        delete m;
      }
}

int main(int argc, char** argv) {
  if (argc > 1 && !std::strcmp(argv[1], "--bench")) return bench(), 0;
  const std::pair<const char*, void (*)()> groups[] = {{"table", table}, {"sources", sources}, {"laws", laws}, {"lfo", lfos}, {"tempo", song}, {"start", starts}, {"blocks", blocks},
                                                        {"morph", morphs}, {"settings", settings}, {"shared", shared}, {"quiet", quiet}, {"edits", edits}, {"storm", storm}, {"limits", limits}};
  for (auto [name, run_group] : groups)
    if (argc < 2 || !std::strcmp(argv[1], name)) run_group();
  std::printf("%s: %d failed\n", g_fails ? "mapping_check RED" : "mapping_check green", g_fails);
  return g_fails != 0;
}
