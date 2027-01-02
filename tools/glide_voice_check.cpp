/*
 * glide_voice_check: horde's glide (tools/engine-preview/glide_voice.h, B504), driven with no host and no sound.
 * WIRED: ./verify full.
 *
 * It plays event lists through GlideVoices exactly as the plug-in will (spans, sample offsets, IF-2's events and
 * streams), rebuilds the pitch the engine would hear for every note at every sample, and reads that. Every law is
 * judged on what comes out, against arithmetic written here, never against the class's own state.
 *
 * Each group has a control that must read the other way. The travel laws' own maths is held to its reference by
 * glide_check; this checks where glides start, their timing in seconds, the snap, the joins and the interface.
 */
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <new>
#include <string>
#include <vector>

#include "engine-preview/glide_voice.h"

static long g_allocations = 0;
void* operator new(std::size_t n) { ++g_allocations; if (void* p = std::malloc(n ? n : 1)) return p; std::abort(); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

using namespace preview;

static int g_fails = 0;
static void check(bool ok, const char* what, const char* fmt = "", ...) {
  std::printf("%s  %s", ok ? "ok  " : "FAIL", what);
  if (*fmt) { std::printf("  ["); va_list a; va_start(a, fmt); std::vprintf(fmt, a); va_end(a); std::printf("]"); }
  std::printf("\n");
  if (!ok) ++g_fails;
}

// ---- the driver -----------------------------------------------------------------------------------------------------
enum Kind { On, Off, Bend, Tune, Pedal, Set, NotesOff, SoundOff, Taken, Freed };
struct Ev { double t; Kind kind; int id; int key; double v = 0; int ch = 0; };   // Set: key is the parameter
using Settings = std::vector<std::pair<int, double>>;
struct Trace {
  std::map<int, std::vector<double>> hz;   // per note id, from its note-on; before it, 0
  std::map<int, std::size_t> on, last_stream;
  std::vector<PitchEvent> events;          // at absolute samples
  std::vector<int> newest;                 // the sounding id in mono: the newest key still held
  GlideVoices::Counts counts;
  long allocations = 0;
};
static double tet(double semis) { return 440 * std::pow(2.0, (semis - 69) / 12); }
static double semis(double hz) { return 69 + 12 * std::log2(hz / 440); }
static double cents(double hz, double key) { return 100 * (semis(hz) - key); }

// blocks: the host's block sizes, used in turn. How a block is played: Whole, one span; Split, a span ending at each
// next note-on, as the wiring plan's step 6 has it. Taken and Freed are told after their span, as the engine tells them.
// Late: the planted fault, every event moved to its block's start.
enum Drive { Whole, Split, Late };
static Trace play(double rate, const std::vector<int>& blocks, const Settings& set, const std::vector<Ev>& score, double seconds, Drive drive = Whole) {
  const bool late = drive == Late;
  Trace tr;
  GlideVoices g;
  g.prepare(rate, 4096);
  for (auto [p, v] : set) g.set(p, v);
  const std::size_t total = std::size_t(std::llround(seconds * rate));
  std::size_t pos = 0, next = 0, turn = 0, block_end = 0;
  std::map<int, double> tuning;
  std::map<int, double> heard;
  std::vector<int> held;
  tr.newest.assign(total, -1);
  while (pos < total) {
    if (pos == block_end) block_end = std::min(total, pos + std::size_t(blocks[turn++ % blocks.size()]));
    std::size_t span = block_end - pos;
    for (std::size_t i = next; drive == Split && i < score.size(); ++i) {
      const std::size_t when = std::size_t(std::llround(score[i].t * rate));
      if (when >= pos + span) break;
      if (score[i].kind == On && when > pos) span = when - pos;
    }
    std::vector<std::pair<std::uint32_t, Ev>> due;
    while (next < score.size() && std::size_t(std::llround(score[next].t * rate)) < pos + span) {
      due.push_back({late ? 0u : std::uint32_t(std::size_t(std::llround(score[next].t * rate)) - pos), score[next]});
      ++next;
    }
    const long before = g_allocations;
    g.begin();
    for (auto& [at, e] : due) switch (e.kind) {
      case On: g.note_on(at, e.id, e.ch, e.key); break;
      case Off: g.note_off(at, e.id, e.ch, -1); break;
      case Bend: g.bend(at, e.ch, e.v); break;
      case Tune: g.tuning(at, e.id, e.ch, -1, e.v); break;
      case Pedal: g.pedal(at, e.ch, e.v > 0); break;
      case Set: g.set(e.key, e.v, at); break;
      case NotesOff: g.all_notes_off(at); break;
      case SoundOff: g.all_sound_off(at); break;
      default: break;
    }
    g.finish(std::uint32_t(span));
    for (auto& [at, e] : due) {
      if (e.kind == Taken) g.voice_taken(e.id);
      if (e.kind == Freed) g.voice_freed(e.id);
    }
    tr.allocations += g_allocations - before;
    // the engine's side: events in order at their sample, then the stream's value where it has one
    std::size_t d = 0, o = 0;
    for (std::uint32_t k = 0; k < span; ++k) {
      for (; d < due.size() && due[d].first <= k; ++d) {
        const Ev& e = due[d].second;
        if (e.kind == On) { heard[e.id] = tet(e.key); tr.on[e.id] = pos + k; if (tr.hz[e.id].empty()) tr.hz[e.id].assign(total, 0.0); held.push_back(e.id); }
        if (e.kind == Off) held.erase(std::remove(held.begin(), held.end(), e.id), held.end());
        if (e.kind == NotesOff || e.kind == SoundOff) held.clear();
      }
      for (; o < g.events().size() && g.events()[o].sample <= k; ++o) {
        heard[g.events()[o].id] = g.events()[o].hz;
        PitchEvent e = g.events()[o];
        e.sample += std::uint32_t(pos);
        tr.events.push_back(e);
      }
      for (const auto& s : g.streams()) if (std::isfinite(s.hz[k])) { heard[s.id] = s.hz[k]; tr.last_stream[s.id] = pos + k; }
      for (auto& [id, h] : heard) tr.hz[id][pos + k] = h;
      tr.newest[pos + k] = held.empty() ? (pos + k ? tr.newest[pos + k - 1] : -1) : held.back();
    }
    pos += span;
  }
  tr.counts = g.counts();
  return tr;
}
static const std::vector<int> kPlain = {256};
static bool same(const Trace& a, const Trace& b) {
  if (a.events.size() != b.events.size() || a.hz != b.hz) return false;
  for (std::size_t i = 0; i < a.events.size(); ++i)
    if (a.events[i].sample != b.events[i].sample || a.events[i].id != b.events[i].id || a.events[i].hz != b.events[i].hz) return false;
  return true;
}
// The same with each note heard only while its voice sounds: to its Freed, or through the 5 ms fade of its Taken (VO-3).
// How soon the glide stops moving a note no one hears is told by the block's end, and is no difference.
static Trace audible(Trace t, const std::vector<Ev>& score, double rate) {
  for (const Ev& e : score) {
    if (e.kind != Freed && e.kind != Taken) continue;
    const std::size_t dead = std::size_t(std::llround((e.t + (e.kind == Taken ? 0.005 : 0)) * rate));
    auto& v = t.hz.at(e.id);
    std::fill(v.begin() + std::ptrdiff_t(std::min(dead, v.size())), v.end(), 0.0);
    std::erase_if(t.events, [&](const PitchEvent& p) { return p.id == e.id && p.sample >= dead; });
  }
  return t;
}
static double at(const Trace& t, int id, double rate, double sec) {
  const auto& v = t.hz.at(id);
  return semis(v[std::min(v.size() - 1, t.on.at(id) + std::size_t(std::llround(sec * rate)))]);
}
static double start(const Trace& t, int id) { return semis(t.hz.at(id)[t.on.at(id)]); }
// seconds from the note-on until the pitch is within `tol` cents of key for good
static double arrival(const Trace& t, int id, double rate, int key, double tol = 0.5) {
  const auto& v = t.hz.at(id);
  std::size_t k = v.size();
  while (k > t.on.at(id) && std::fabs(cents(v[k - 1], key)) <= tol) --k;
  return k == v.size() ? 1e9 : double(k - t.on.at(id)) / rate;
}
// what a mono player hears: the newest held note's pitch, sample by sample
static std::vector<double> sounding(const Trace& t) {
  std::vector<double> out;
  for (std::size_t k = 0; k < t.newest.size(); ++k) if (t.newest[k] >= 0) out.push_back(semis(t.hz.at(t.newest[k])[k]));
  return out;
}
static double biggest_step(const std::vector<double>& v) {
  double m = 0;
  for (std::size_t k = 1; k < v.size(); ++k) m = std::max(m, std::fabs(v[k] - v[k - 1]));
  return m;
}
static double biggest_step(const Trace& t, int id) {
  const auto& h = t.hz.at(id);
  std::vector<double> v;
  for (std::size_t k = t.on.at(id); k < h.size(); ++k) v.push_back(semis(h[k]));
  return biggest_step(v);
}
static const double kRates[] = {44100, 48000, 96000};
static const std::vector<std::vector<int>> kBlocks = {{1}, {16}, {61}, {64}, {441}, {512}, {4096}, {7, 333, 1, 128, 29, 1024}};
static const char* kLawNames[] = {"off", "time", "rate", "lag", "spring"};

// ---- the laws, in seconds ---------------------------------------------------------------------------------------------
static void laws() {
  for (double rate : kRates) {
    auto leap = [&](Settings s, int to, double sec) {
      s.push_back({kFrom, 2});
      return play(rate, kPlain, s, {{0, On, 1, 60}, {0.1, Off, 1, 0}, {0.2, On, 2, to}}, 0.2 + sec);
    };
    char what[160];
    double far = arrival(leap({{kLaw, 1}, {kTimeMs, 200}}, 84, 1), 2, rate, 84), near = arrival(leap({{kLaw, 1}, {kTimeMs, 200}}, 62, 1), 2, rate, 62);
    std::snprintf(what, sizeof what, "%.0f Hz: constant time, 200 ms, takes 200 ms over 24 semitones and over 2", rate);
    check(std::fabs(far - 0.2) < 0.002 && std::fabs(near - 0.2) < 0.002, what, "%.2f ms, %.2f ms", far * 1e3, near * 1e3);
    far = arrival(leap({{kLaw, 2}, {kRate, 24}}, 72, 1), 2, rate, 72); near = arrival(leap({{kLaw, 2}, {kRate, 24}}, 66, 1), 2, rate, 66);
    std::snprintf(what, sizeof what, "%.0f Hz: constant rate, 24 st/s, takes 500 ms over 12 semitones and 250 ms over 6", rate);
    check(std::fabs(far - 0.5) < 0.002 && std::fabs(near - 0.25) < 0.002, what, "%.2f ms, %.2f ms", far * 1e3, near * 1e3);
    const Trace lag = leap({{kLaw, 3}, {kLagMs, 80}}, 72, 1.5);
    const double one = (at(lag, 2, rate, 0.08) - 60) / 12, three = (at(lag, 2, rate, 0.24) - 60) / 12;
    std::snprintf(what, sizeof what, "%.0f Hz: lag, 80 ms, is 63.2 %% there at 80 ms and 95.0 %% at 240 ms", rate);
    check(std::fabs(one - 0.63212) < 0.0005 && std::fabs(three - 0.95021) < 0.0005, what, "%.2f %%, %.2f %%", one * 100, three * 100);
    // the arrival reader must be able to miss: a glide a hundredth longer reads outside the tolerance used above
    far = arrival(leap({{kLaw, 1}, {kTimeMs, 204}}, 84, 1), 2, rate, 84);
    std::snprintf(what, sizeof what, "%.0f Hz: control: a 204 ms glide doesn't pass as 200", rate);
    check(!(std::fabs(far - 0.2) < 0.002), what, "%.2f ms", far * 1e3);
  }
}

// ---- the spring -------------------------------------------------------------------------------------------------------
static void spring() {
  for (double rate : kRates)
    for (double hz : {4.0, 20.0})
      for (double z : {0.2, 0.6, 1.0}) {
        const Trace t = play(rate, kPlain, {{kLaw, 4}, {kFrom, 2}, {kSpringHz, hz}, {kDamping, z}}, {{0, On, 1, 60}, {0.1, Off, 1, 0}, {0.2, On, 2, 72}}, 4);
        double peak = 0;
        for (double h : t.hz.at(2)) if (h > 0) peak = std::max(peak, semis(h));
        const double got = (peak - 72) / 12, want = z >= 1 ? 0 : std::exp(-3.141592653589793 * z / std::sqrt(1 - z * z));
        const double quiet = double(t.last_stream.at(2) - t.on.at(2)) / rate;
        char what[160];
        std::snprintf(what, sizeof what, "%.0f Hz: spring %g Hz, damping %g: overshoots by its setting, then rests on the note", rate, hz, z);
        check(std::fabs(got - want) < 0.03 && t.hz.at(2).back() == tet(72) && quiet < 3.5, what,
              "overshoot %.2f %%, the setting's %.2f %%; still after %.2f s", got * 100, want * 100, quiet);
      }
  auto over = [](double curve, int to) {
    const Trace t = play(48000, kPlain, {{kLaw, 4}, {kFrom, 2}, {kDistance, curve}}, {{0, On, 1, 60}, {0.1, Off, 1, 0}, {0.2, On, 2, to}}, 3);
    double peak = 0;
    for (double h : t.hz.at(2)) if (h > 0) peak = std::max(peak, semis(h));
    return (peak - to) / (to - 60);
  };
  check(over(2, 67) > 2 * over(2, 62), "distance 2: a fifth overshoots by a larger share than a tone", "%.1f %%, %.1f %%", over(2, 67) * 100, over(2, 62) * 100);
  check(std::fabs(over(1, 67) - over(1, 62)) < 0.002, "control: distance 1: the same share", "%.1f %%, %.1f %%", over(1, 67) * 100, over(1, 62) * 100);
}

// ---- the same at every block size, and no allocation ------------------------------------------------------------------
static std::vector<Ev> phrase() {
  return {{0, On, 1, 60}, {0.05, Bend, -1, 0, 0.3}, {0.113, On, 2, 67}, {0.1131, On, 3, 71}, {0.2, Tune, 2, 0, 0.35}, {0.21, Off, 1, 0},
          {0.25, Set, -1, kTimeMs, 90}, {0.3003, On, 4, 49}, {0.31, Bend, -1, 0, -1}, {0.35, Off, 2, 0}, {0.352, Off, 4, 0}, {0.4, On, 5, 85},
          {0.41, Set, -1, kStick, 20}, {0.5, Off, 3, 0}, {0.55, Off, 5, 0}, {0.6, On, 6, 60}, {0.61, Bend, -1, 0, 0}, {0.7, Off, 6, 0}};
}
static void blocks() {
  int wrong = 0, cases = 0;
  long allocations = 0;
  for (double rate : kRates)
    for (int mode : {0, 1, 2})
      for (int law = 0; law <= 4; ++law)
        for (int snap : {0, 2}) {
          const Settings s = {{kMode, double(mode)}, {kLaw, double(law)}, {kFrom, 2}, {kQuantize, double(snap)}, {kStepMs, snap ? 15.0 : 0.0}};
          const Trace base = play(rate, kBlocks[0], s, phrase(), 1.2);
          for (std::size_t b = 1; b < kBlocks.size(); ++b, ++cases) {
            const Trace t = play(rate, kBlocks[b], s, phrase(), 1.2);
            wrong += !same(base, t);
            allocations += t.allocations;
          }
        }
  check(wrong == 0, "every law, voicing and snap: bit-identical at every block size and rate", "%d of %d differ", wrong, cases);
  check(allocations == 0, "nothing allocates while notes play", "%ld allocations", allocations);
  const Settings s = {{kLaw, 1}, {kFrom, 2}};
  check(!same(play(48000, {1}, s, phrase(), 1.2), play(48000, {512}, s, phrase(), 1.2, Late)), "control: events moved to their block's start read as different");

  // Notes that die or are taken just before the next note-on, inside one host block: every From reads that.
  // In mono nothing is taken: there the engine takes only a voice a panic is fading, whose key is no longer held.
  const std::vector<Ev> poly = {{0, On, 1, 48}, {0.095, Off, 1, 0}, {0.1, On, 2, 72}, {0.12, Off, 2, 0}, {0.13, Freed, 2, 0}, {0.1375, On, 3, 60},
                                 {0.2, On, 4, 67}, {0.2, Taken, 3, 0}, {0.21, Off, 4, 0}, {0.2137, On, 5, 55}, {0.3, Off, 3, 0}, {0.3, Off, 5, 0}, {0.31, Freed, 4, 0}, {0.3101, Freed, 5, 0}, {0.32, On, 6, 64}};
  std::vector<Ev> solo = poly;
  std::erase_if(solo, [](const Ev& e) { return e.kind == Taken; });
  int split = 0, whole[3] = {};
  cases = 0;
  for (double rate : kRates)
    for (int mode : {0, 1, 2})
      for (int law : {1, 2, 3, 4})
        for (int from : {0, 1, 2})
          for (int chord : {0, 1}) {
            const Settings d = {{kMode, double(mode)}, {kLaw, double(law)}, {kLagMs, 50}, {kFrom, double(from)}, {kChord, double(chord)}};
            const std::vector<Ev>& dying = mode ? solo : poly;
            auto heard = [&](std::size_t b, Drive drive) { return audible(play(rate, kBlocks[b], d, dying, 0.5, drive), dying, rate); };
            const Trace base = heard(0, Split);
            for (std::size_t b = 1; b < kBlocks.size(); ++b, ++cases) {
              split += !same(base, heard(b, Split));
              whole[from] += !same(base, heard(b, Whole));
            }
          }
  check(split == 0, "a voice freed or taken just before a note-on: the same at every block size, spans ending at note-ons", "%d of %d differ", split, cases);
  check(whole[0] > 0 && whole[1] > 0 && whole[2] > 0, "control: told only at the block's end, starts depend on the block under From held, ringing and always", "%d, %d, %d differ", whole[0], whole[1], whole[2]);
}

// ---- silence, a preset swap and a panic ---------------------------------------------------------------------------------
static void between() {
  // a 4 ms note, a second the silent engine skips, then 72: the second counts, so 72 is a new strike, from the 4 ms note
  auto after = [](int how) {   // 0: rendered, 1: skip(), 2: the planted fault, the glide isn't told
    GlideVoices g;
    g.prepare(48000, 512);
    g.set(kLaw, 2); g.set(kRate, 0.5); g.set(kFrom, 2);
    g.begin(); g.note_on(0, 1, 0, 48); g.finish(512);
    for (int i = 0; i < 20; ++i) { g.begin(); g.finish(512); }
    g.voice_freed(1);
    g.begin(); g.note_on(0, 2, 0, 60); g.note_off(192, 2, 0, 60); g.finish(512);
    g.voice_freed(2);
    if (how == 0) for (int i = 0; i < 94; ++i) { g.begin(); g.finish(512); }
    if (how == 1) g.skip(94 * 512);
    g.begin(); g.note_on(0, 3, 0, 72); g.finish(512);
    return g.events().empty() ? 72.0 : semis(g.events()[0].hz);
  };
  check(std::fabs(after(0) - 60) < 0.01 && after(1) == after(0), "a skipped second of silence counts as a rendered one for the 30 ms note groups", "starts at %.3f, %.3f", after(1), after(0));
  check(std::fabs(after(2) - 48) < 0.01, "control: skipped and not told, the next note joins the old strike", "starts at %.3f", after(2));

  // reset(), a preset swap: the wheel is where it was, on its channel; the pedal is up, as a fresh engine's is
  GlideVoices g;
  g.prepare(48000, 512);
  g.begin(); g.bend(0, 3, 1); g.pedal(0, 3, true); g.note_on(0, 1, 3, 48); g.finish(512);
  g.reset();
  g.begin(); g.note_on(0, 2, 3, 60); g.note_on(0, 3, 0, 60); g.finish(512);
  check(g.events().size() == 1 && g.events()[0].id == 2 && std::fabs(semis(g.events()[0].hz) - 62) < 1e-9, "a held pitch wheel outlives reset(): the next note on its channel is bent, another channel's isn't", "%zu events", g.events().size());
  g.set(kMode, 1);
  g.begin(); g.note_on(0, 4, 3, 60); g.note_on(8, 5, 3, 72); g.note_off(16, 5, 3, 72); g.finish(512);
  check(!g.events().empty() && g.events().back().id == 4 && std::fabs(semis(g.events().back().hz) - 62) < 1e-9, "a pedal down before reset() is up after it: mono returns to the held key");

  // a panic lifts the engine's pedal (VO-13), so the glide's too: a trill comes back to the held key, on its pitch
  for (int mode : {1, 2})
    for (Kind panic : {NotesOff, SoundOff}) {
      const Settings s = {{kMode, double(mode)}, {kLaw, 3}, {kLagMs, 100}};
      const std::vector<Ev> trill = {{0, Pedal, -1, 0, 1}, {0.05, panic, -1, 0}, {0.1, On, 1, 48}, {0.3, On, 2, 60}, {0.32, On, 3, 72}, {0.6, Off, 3, 0}};
      const Trace t = play(48000, kPlain, s, trill, 2);
      std::vector<Ev> kept = trill;
      kept.erase(kept.begin() + 1);
      const Trace c = play(48000, kPlain, s, kept, 2);
      char what[160];
      std::snprintf(what, sizeof what, "%s: %s lifts the pedal: a trill's held key comes back to its own pitch", mode == 1 ? "mono" : "legato", panic == NotesOff ? "CC 123" : "CC 120");
      check(t.hz.at(2).back() == tet(60) && semis(c.hz.at(3).back()) > 71.9 && c.hz.at(2).back() != tet(60), what, "%.3f; pedal still down (control): the trill's 72 stays, %.3f", semis(t.hz.at(2).back()), semis(c.hz.at(3).back()));
      const Trace tail = play(48000, kPlain, s, {{0, Pedal, -1, 0, 1}, {0.05, panic, -1, 0}, {0.1, On, 1, 48}, {0.2, Off, 1, 0}, {0.3, On, 2, 60}}, 0.5);
      std::snprintf(what, sizeof what, "%s: after %s, From held doesn't glide off a released tail", mode == 1 ? "mono" : "legato", panic == NotesOff ? "CC 123" : "CC 120");
      check(std::fabs(start(tail, 2) - 60) < 1e-9, what, "starts at %.3f", start(tail, 2));
    }
}

// ---- the snap ----------------------------------------------------------------------------------------------------------
// The pitches a snapped glide rests on: anything that holds still for more than one tick.
static std::vector<double> rests(const std::vector<double>& v, std::vector<std::size_t>* when = nullptr) {
  std::vector<double> out;
  for (std::size_t k = 0; k < v.size();) {
    std::size_t e = k + 1;
    while (e < v.size() && std::fabs(v[e] - v[k]) < 1e-4) ++e;
    if (e - k > std::size_t(GlideVoices::kTick)) {
      if (out.empty() || std::fabs(out.back() - v[k]) > 1e-3) { out.push_back(v[k]); if (when) when->push_back(k); }
    }
    k = e;
  }
  return out;
}
static std::vector<double> heard_from(const Trace& t, int id) {
  std::vector<double> v;
  for (std::size_t k = t.on.at(id); k < t.hz.at(id).size(); ++k) v.push_back(semis(t.hz.at(id)[k]));
  return v;
}
static void snap() {
  int off_scale = 0, unsettled = 0, cases = 0, visits = 0;
  for (double rate : kRates)
    for (int law = 1; law <= 4; ++law)
      for (int scale = 0; scale < kGlideScales; ++scale)
        for (int to : {73, 41, 66}) {
          const Trace t = play(rate, kPlain, {{kMode, 1}, {kLaw, double(law)}, {kFrom, 2}, {kQuantize, 2}, {kScale, double(scale)}, {kRoot, 2}, {kDamping, 0.3}},
                               {{0, On, 1, 57}, {0.2, On, 2, to}}, 3);
          ++cases;
          const auto v = heard_from(t, 2);
          for (double r : rests(v)) { ++visits; off_scale += std::fabs(r - std::round(r)) > 1e-3 || !(glide_scale_has(scale, 2, int(std::lround(r))) || (int(std::lround(r)) - to) % 12 == 0); }
          unsettled += t.hz.at(2).back() != tet(to);
        }
  check(off_scale == 0 && unsettled == 0, "snap to 18 scales, 4 laws, 3 rates: rests only on scale notes and the played note's own pitch class (ADR-111), ends on the note played",
        "%d rests in %d glides, %d off the scale, %d not home", visits, cases, off_scale, unsettled);
  const auto smooth = heard_from(play(48000, kPlain, {{kMode, 1}, {kLaw, 2}, {kFrom, 2}, {kRate, 12}}, {{0, On, 1, 57}, {0.2, On, 2, 73}}, 3), 2);
  std::vector<int> passed;
  for (double x : smooth) if (std::fabs(x - std::round(x)) > 0.2) passed.push_back(1);
  check(passed.size() > 10000, "control: with the snap off the same glide passes between the notes", "%zu samples", passed.size());
  // no flicker: a one-way glide takes each scale note once, in order
  for (int law : {1, 2, 3}) {
    const auto r = rests(heard_from(play(48000, kPlain, {{kMode, 1}, {kLaw, double(law)}, {kFrom, 2}, {kQuantize, 2}, {kTimeMs, 600}, {kLagMs, 200}}, {{0, On, 1, 60}, {0.2, On, 2, 84}}, 3), 2));
    const bool up = std::is_sorted(r.begin(), r.end());
    char what[120];
    std::snprintf(what, sizeof what, "snap, %s, C major, two octaves: each scale note once, in order", kLawNames[law]);
    check(up && r.size() == 15, what, "%zu notes", r.size());
  }
  const auto sprung = rests(heard_from(play(48000, kPlain, {{kMode, 1}, {kLaw, 4}, {kFrom, 2}, {kQuantize, 2}, {kDamping, 0.3}}, {{0, On, 1, 60}, {0.2, On, 2, 72}}, 4), 2));
  const double top = *std::max_element(sprung.begin(), sprung.end());
  check(top > 72.5 && std::fabs(sprung.back() - 72) < 1e-3, "snap with the spring: the overshoot lands on scale notes above, then comes home", "top %.3f", top);
  const auto leave = sounding(play(48000, kPlain, {{kMode, 1}, {kLaw, 2}, {kFrom, 2}, {kQuantize, 2}}, {{0, On, 1, 61}, {0.2, On, 2, 72}}, 1));
  check(biggest_step(leave) < 0.13, "mono, snapped: leaving a note outside the scale is spread over a tick too", "%.4f st", biggest_step(leave));
  std::vector<std::size_t> when;
  rests(heard_from(play(48000, kPlain, {{kMode, 1}, {kLaw, 2}, {kFrom, 2}, {kQuantize, 2}, {kRate, 60}, {kStepMs, 50}}, {{0, On, 1, 60}, {0.2, On, 2, 84}}, 3), 2), &when);
  std::size_t least = ~std::size_t(0);
  for (std::size_t i = 2; i < when.size(); ++i) least = std::min(least, when[i] - when[i - 1]);
  check(when.size() > 4 && least >= 2400, "step time 50 ms: no two steps closer", "%zu steps, closest %.1f ms", when.size(), least / 48.0);
}

// ---- where glides start -----------------------------------------------------------------------------------------------
static void starts() {
  const Settings slow = {{kLaw, 2}, {kRate, 0.5}};
  auto with = [&](std::initializer_list<std::pair<int, double>> more) { Settings s = slow; s.insert(s.end(), more); return s; };
  auto near = [](double a, double b) { return std::fabs(a - b) < 0.01; };
  const std::vector<Ev> chords = {{0, On, 1, 60}, {0, On, 2, 64}, {0.01, On, 3, 67}, {0.5, Off, 1, 0}, {0.5, Off, 2, 0}, {0.6, On, 11, 61}, {0.61, On, 12, 65}, {0.62, On, 13, 69}, {0.7, Off, 3, 0}};
  Trace t = play(48000, kPlain, with({}), chords, 1);
  check(near(start(t, 1), 60) && near(start(t, 2), 60) && near(start(t, 3), 60 + 0.005), "a first chord: its first note on pitch, each later one from the note struck before it, where that sounds (ADR-348)",
        "%.3f %.3f %.3f", start(t, 1), start(t, 2), start(t, 3));
  check(near(start(t, 11), 60) && near(start(t, 12), 64) && near(start(t, 13), 67), "the next chord: each note from the nearest of the chord before (GUI-92), a hair-spread strike included",
        "%.3f %.3f %.3f", start(t, 11), start(t, 12), start(t, 13));
  t = play(48000, kPlain, with({{kChord, 1}}), chords, 1);
  check(!near(start(t, 12), 64) && std::fabs(start(t, 12) - start(t, 11)) < 0.02, "control: chord 1: the second note from the first instead", "%.3f after %.3f", start(t, 12), start(t, 11));
  t = play(48000, kPlain, with({}), {{0, On, 1, 60}, {0.1, Off, 1, 0}, {0.3, On, 2, 72}, {0.301, On, 3, 76}, {0.5, Off, 2, 0}}, 0.6);
  check(near(start(t, 2), 72) && near(start(t, 3), 60), "a chord struck with nothing held: its first note on pitch, the next from the chord before it, however long gone (the demo's rule, 2026-12-29)", "%.3f %.3f", start(t, 2), start(t, 3));
  const std::vector<Ev> detached = {{0, On, 1, 60}, {0, On, 2, 64}, {0, On, 3, 67}, {0.3, Off, 1, 0}, {0.3, Off, 2, 0}, {0.3, Off, 3, 0},
                                    {0.6, On, 11, 65}, {0.6, On, 12, 69}, {0.6, On, 13, 72}};
  t = play(48000, kPlain, with({}), detached, 1);
  check(near(start(t, 11), 65) && near(start(t, 12), 67) && near(start(t, 13), 67), "C E G released, then F A C: F on pitch, A and C from G", "%.3f %.3f %.3f", start(t, 11), start(t, 12), start(t, 13));
  t = play(48000, kPlain, with({{kChord, 1}}), detached, 1);
  check(near(start(t, 12), 65) && std::fabs(start(t, 13) - start(t, 12)) < 0.02, "control: chord 1: A from the new F, C from A where it sounds", "%.3f %.3f", start(t, 12), start(t, 13));
  t = play(48000, kPlain, with({{kChord, 1}}), {{0, On, 1, 60}, {0.1, Tune, 1, 0, 0.5}, {0.3, On, 2, 72}}, 0.4);
  check(near(start(t, 2), 60.5), "chord 1: from the last note as it sounds, its tuning included", "%.3f", start(t, 2));
  const std::vector<Ev> spread = {{0, On, 1, 60}, {0.5, On, 2, 64}, {0.54, On, 3, 67}, {0.6, Off, 1, 0}};
  t = play(48000, kPlain, with({}), spread, 1);
  check(near(start(t, 3), 64), "notes 40 ms apart are a line, not a chord: from the last note", "%.3f", start(t, 3));

  auto second = [&](int from, bool hold, bool freed) {
    std::vector<Ev> s = {{0, On, 1, 60}};
    if (!hold) s.push_back({0.2, Off, 1, 0});
    if (freed) s.push_back({0.3, Freed, 1, 0});
    s.push_back({0.4, On, 2, 72});
    return start(play(48000, kPlain, with({{kFrom, double(from)}}), s, 0.6), 2);
  };
  check(near(second(0, true, false), 60) && near(second(0, false, false), 72), "from held: glides with a key down, not over a ringing tail");
  check(near(second(1, false, false), 60) && near(second(1, false, true), 72), "from ringing: glides over the tail, not after it has died");
  check(near(second(2, false, true), 60), "from always: glides after silence");
  check(near(start(play(48000, kPlain, with({{kFrom, 2}}), {{0, On, 1, 72}}, 0.1), 1), 72), "from always: the first note ever starts on pitch");
  check(near(start(play(48000, kPlain, {}, {{0, On, 1, 60}, {0.2, On, 2, 72}}, 0.4), 2), 72), "glide off: no note glides");
}

// ---- mono and legato --------------------------------------------------------------------------------------------------
static void mono() {
  for (int mode : {1, 2}) {
    const char* name = mode == 1 ? "mono" : "legato";
    char what[160];
    Trace t = play(48000, kPlain, {{kMode, double(mode)}, {kLaw, 1}, {kTimeMs, 100}}, {{0, On, 1, 60}, {0.2, On, 2, 72}, {0.5, Off, 2, 0}, {0.9, Off, 1, 0}}, 1);
    const auto v = sounding(t);
    std::snprintf(what, sizeof what, "%s: glides to the new key, and back to the held one when it is released", name);
    check(std::fabs(v[9600] - 60) < 0.02 && std::fabs(v[9600 + 2400] - 66) < 0.02 && std::fabs(v[9600 + 4900] - 72) < 0.005 &&
          std::fabs(v[24000 + 2400] - 66) < 0.02 && std::fabs(v[24000 + 4900] - 60) < 0.005, what, "%.2f %.2f %.2f, %.2f %.2f", v[9600], v[12000], v[14500], v[26400], v[28900]);
    // a note 40 ms into a 100 ms glide: its own 100 ms, not the old one's speed
    t = play(48000, kPlain, {{kMode, double(mode)}, {kLaw, 1}, {kTimeMs, 100}}, {{0, On, 1, 48}, {0.2, On, 2, 72}, {0.24, On, 3, 60}}, 1);
    const double got = arrival(t, 3, 48000, 60);
    std::snprintf(what, sizeof what, "%s: constant time restarts for a note struck mid-glide", name);
    check(std::fabs(got - 0.1) < 0.002, what, "%.2f ms", got * 1e3);
    t = play(48000, kPlain, {{kMode, double(mode)}, {kLaw, 1}, {kTimeMs, 100}}, {{0, Pedal, -1, 0, 1}, {0, On, 1, 60}, {0.2, On, 2, 72}, {0.5, Off, 2, 0}, {0.7, Pedal, -1, 0, 0}}, 1);
    std::snprintf(what, sizeof what, "%s: under the pedal a release changes nothing; pedal-up returns", name);
    check(std::fabs(semis(t.hz.at(2)[33000]) - 72) < 1e-6 && std::fabs(semis(t.hz.at(1)[33600 + 2400]) - 66) < 0.02 && std::fabs(semis(t.hz.at(1)[33600 + 4900]) - 60) < 0.005, what);
  }
  const Settings swing = {{kMode, 1}, {kLaw, 4}, {kDamping, 0.3}, {kSpringHz, 4}};
  const auto v = sounding(play(48000, kPlain, swing, {{0, On, 1, 60}, {0.2, On, 2, 72}, {0.26, On, 3, 71}}, 1));
  const std::size_t k = std::size_t(0.26 * 48000);
  const double before = v[k - 1] - v[k - 101], after = v[k + 100] - v[k];
  check(before > 0.1 && after / before > 0.7, "mono, spring: the swing carries into the next note", "%.3f then %.3f st in 100 samples", before, after);
  // handing over from the free note to the held one after a bend moved while it was silent
  const Trace t = play(48000, kPlain, {{kMode, 1}}, {{0, On, 1, 60}, {0.1, On, 2, 72}, {0.2, Bend, -1, 0, 1}, {0.3, Off, 2, 0}}, 0.5);
  check(t.hz.at(1).back() == tet(60) * std::pow(2.0, 2.0 / 12), "mono: the key returned to has the bend that moved meanwhile", "%.3f", semis(t.hz.at(1).back()));
}

// ---- no jump ----------------------------------------------------------------------------------------------------------
// The stated size: 0.02 semitones a sample at 44.1 kHz for any leap up to four octaves at the default settings; with
// the snap, one scale step spread over a tick (a sixteenth of 3 semitones, the widest gap in the scales used here).
static void jumps() {
  std::uint32_t seed = 7;
  auto draw = [&](int n) { seed = seed * 1664525u + 1013904223u; return int((seed >> 8) % std::uint32_t(n)); };
  double worst = 0, worst_start = 0, worst_snap = 0, worst_mono = 0;
  int notes = 0;
  for (int law = 1; law <= 4; ++law)
    for (int run = 0; run < 12; ++run) {
      std::vector<Ev> s;
      std::vector<int> live;
      double t = 0;
      for (int id = 1; id <= 60; ++id) {
        t += 0.001 * (1 + draw(60));
        s.push_back({t, On, id, 36 + draw(49)});
        live.push_back(id);
        if (draw(3)) { const int i = draw(int(live.size())); s.push_back({t + 0.0003, Off, live[std::size_t(i)], 0}); if (draw(2)) s.push_back({t + 0.0004, draw(2) ? Taken : Freed, live[std::size_t(i)], 0}); live.erase(live.begin() + i); }
      }
      for (int snap : {0, 2}) {
        const Trace p = play(44100, {64}, {{kLaw, double(law)}, {kFrom, 2}, {kQuantize, double(snap)}}, s, t + 0.5);
        for (auto& [id, on] : p.on) {
          (void)on;
          ++notes;
          (snap ? worst_snap : worst) = std::max(snap ? worst_snap : worst, biggest_step(p, id));
        }
        // the sounding note, across keys: only with every voice alive, since a freed voice's next note starts afresh
        std::vector<Ev> kept;
        for (const Ev& e : s) if (e.kind == On || e.kind == Off) kept.push_back(e);
        kept.insert(kept.begin(), Ev{0, On, 1000, 60});
        const Trace m = play(44100, {64}, {{kMode, 1}, {kLaw, double(law)}, {kFrom, 2}, {kQuantize, double(snap)}}, kept, t + 0.5);
        (snap ? worst_snap : worst_mono) = std::max(snap ? worst_snap : worst_mono, biggest_step(sounding(m)));
      }
      const Trace p = play(44100, {64}, {{kLaw, double(law)}, {kFrom, 2}}, {{0, On, 1, 48}, {0.2, On, 2, 72 + run}}, 0.3);
      worst_start = std::max(worst_start, std::fabs(start(p, 2) - 48));
    }
  check(worst < 0.02, "poly: starts, releases, steals and restrikes never step a note's pitch by more than 0.02 semitones", "%.4f st, %d notes", worst, notes);
  check(worst_mono < 0.02, "mono: nor does the sounding pitch across keys", "%.4f st", worst_mono);
  check(worst_snap < 3.0 / 16 + 1e-3, "snapped: a step is spread over 16 samples", "%.4f st", worst_snap);
  check(worst_start < 1e-4, "a glide's first sample is the pitch it leaves", "%.6f st off", worst_start);
  // the same keys struck again and again, and two channels bent apart with a tuning on one: still one unbroken pitch
  double again = 0, apart = 0;
  for (int law = 1; law <= 4; ++law) {
    const Settings s = {{kMode, 1}, {kLaw, double(law)}, {kFrom, 2}};
    again = std::max(again, biggest_step(sounding(play(44100, {64}, s, {{0, On, 1, 48}, {0.1, On, 2, 72}, {0.13, Off, 2, 0}, {0.14, On, 3, 72}, {0.17, On, 4, 72}, {0.2, Off, 3, 0}, {0.21, On, 4, 60}}, 0.5))));
    apart = std::max(apart, biggest_step(sounding(play(44100, {64}, s, {{0, Bend, -1, 0, 1, 1}, {0, On, 1, 60}, {0.01, Tune, 1, 0, 1e-3}, {0.1, On, 2, 72, 0, 1}, {0.15, On, 3, 67}, {0.3, Off, 3, 0}, {0.35, Off, 2, 0, 0, 1}}, 0.8))));
  }
  check(again < 0.02, "mono: a key struck again, and an id reused, step nothing", "%.4f st", again);
  check(apart < 0.02, "mono: between channels bent two semitones apart the heard pitch carries on", "%.4f st", apart);
  const double off = biggest_step(sounding(play(44100, {64}, {{kMode, 1}}, {{0, On, 1, 48}, {0.2, On, 2, 72}}, 0.3)));
  check(off > 20, "control: with the glide off the same reader sees the jump", "%.1f st", off);
  // a stolen note goes on travelling through the engine's 5 ms fade
  const Trace st = play(48000, {64}, {{kLaw, 2}, {kFrom, 2}}, {{0, On, 1, 48}, {0.1, On, 2, 72}, {0.2, Taken, 2, 0}, {0.2, On, 3, 60}}, 0.4);
  const double moved = double(st.last_stream.at(2)) / 48000 - 0.2;
  check(moved > 0.005 && moved < 0.012, "a stolen note keeps travelling through its fade, then stops", "%.2f ms", moved * 1e3);
}

// ---- bend and tuning, and what is sent ---------------------------------------------------------------------------------
static void on_top() {
  const Trace quiet = play(48000, kPlain, {}, {{0, On, 1, 60}, {0.1, On, 2, 64}, {0.2, Tune, 1, 0, 0.5}, {0.3, Off, 1, 0}}, 0.5);
  check(quiet.events.empty() && quiet.last_stream.empty(), "no glide, no bend: nothing is sent, the engine plays its own 12-TET");
  Trace t = play(48000, kPlain, {}, {{0, On, 1, 60}, {0, On, 2, 64, 0, 1}, {0.1, Bend, -1, 0, 1}, {0.2, Tune, 1, 0, 0.5}, {0.3, Bend, -1, 0, 0}}, 0.5);
  const auto& a = t.hz.at(1);
  check(a[4799] == tet(60) && a[4800] == tet(60) * std::pow(2.0, 2.0 / 12) && a[9600] == 440 * std::pow(2.0, (60 - 69) / 12.0 + 0.5 / 12) * std::pow(2.0, 2.0 / 12) &&
        a[14400] == 440 * std::pow(2.0, (60 - 69) / 12.0 + 0.5 / 12), "bend and tuning land exactly, at their sample, and add");
  check(t.hz.at(2).back() == tet(64) && std::none_of(t.events.begin(), t.events.end(), [](const PitchEvent& e) { return e.id == 2; }), "a bend reaches its own channel only");
  t = play(48000, kPlain, {{kBendRange, 12}}, {{0, On, 1, 60}, {0.1, Bend, -1, 0, -0.5}}, 0.2);
  check(std::fabs(semis(t.hz.at(1).back()) - 54) < 1e-9, "bend range 12, half down: six semitones");
  // on a moving, snapped note: the bend is added, the snap underneath unchanged
  const Settings s = {{kLaw, 1}, {kFrom, 2}, {kQuantize, 2}, {kTimeMs, 400}};
  const Trace plain = play(48000, kPlain, s, {{0, On, 1, 60}, {0.1, On, 2, 72}}, 0.8);
  const Trace bent = play(48000, kPlain, s, {{0, On, 1, 60}, {0.05, Bend, -1, 0, 0.35}, {0.1, On, 2, 72}, {0.2, Tune, 2, 0, -0.2}}, 0.8);
  double worst = 0;
  for (std::size_t k = 4800; k < plain.hz.at(2).size(); ++k)
    worst = std::max(worst, std::fabs(semis(bent.hz.at(2)[k]) - semis(plain.hz.at(2)[k]) - 0.7 + (k >= 9600 ? 0.2 : 0)));
  check(worst < 1e-4, "bend and tuning ride on a snapped glide without moving it", "%.6f st", worst);
  t = play(48000, kPlain, {{kLaw, 1}, {kFrom, 2}}, {{0, Bend, -1, 0, 1}, {0, On, 1, 60}, {0.1, On, 2, 72}}, 0.5);
  check(std::fabs(start(t, 2) - 62) < 1e-4 && t.hz.at(2).back() == tet(72) * std::pow(2.0, 2.0 / 12), "a glide under a held bend starts and ends bent");
  // IF-2: the engine sets a voice up from the event at its note-on, so a glide's first pitch is one, the stream's own value
  const auto first = std::find_if(t.events.begin(), t.events.end(), [](const PitchEvent& e) { return e.id == 2; });
  check(first != t.events.end() && first->sample == t.on.at(2) && first->hz == t.hz.at(2)[t.on.at(2)], "a gliding note's first pitch is an event at its note-on, equal to its stream there");
  GlideVoices g;
  g.prepare(48000, 512);
  check(!g.set(kLaw, NAN) && !g.set(kGlideParams, 0) && !g.set(-1, 0) && g.set(kRate, 1e9) && g.get(kRate) == 200, "set refuses what isn't a number or a parameter, and holds the rest to range");
  // set between spans: a bend range is heard at the next span's first sample
  g.begin(); g.note_on(0, 1, 0, 60); g.bend(0, 0, 1); g.finish(512);
  g.set(kBendRange, 5);
  g.begin(); g.finish(512);
  check(g.events().size() == 1 && g.events()[0].sample == 0 && std::fabs(semis(g.events()[0].hz) - 65) < 1e-9, "a bend range set between spans is sent at the next span's start");
  for (int i = 0; i < 70; ++i) { g.begin(); g.note_on(0, 100 + i, 0, 40 + i % 40); g.finish(16); }
  check(g.counts().dropped == 7, "past 64 notes the oldest is dropped and counted", "%llu dropped", (unsigned long long)g.counts().dropped);
}

// ---- 10.3, the bank's law ---------------------------------------------------------------------------------------------
// ln f(t) = ln f + (ln from - ln f) e^(-3t/T), from the note struck last, a chord note by note: what the plug-in plays
// today, and what a preset's stored glide becomes here (lag T/3, chord 1).
static void bank() {
  for (double T : {0.040, 0.150}) {
    const Trace t = play(48000, {128}, {{kLaw, 3}, {kLagMs, T * 1000 / 3}, {kChord, 1}}, {{0, On, 1, 60}, {0.3, On, 2, 72}, {0.32, On, 3, 55}}, 0.8);
    auto law = [&](double from, double key, double sec) { return key + (from - key) * std::exp(-3 * sec / T); };
    double worst = 0;
    const double third = law(60, 72, 0.02);
    for (std::size_t k = 0; k < std::size_t(0.3 * 48000); ++k) {
      worst = std::max(worst, std::fabs(semis(t.hz.at(2)[14400 + k]) - law(60, 72, k / 48000.0)));
      worst = std::max(worst, std::fabs(semis(t.hz.at(3)[15360 + k]) - law(third, 55, k / 48000.0)));
    }
    char what[120];
    std::snprintf(what, sizeof what, "10.3's bank glide, %.0f ms: within 0.15 cents of today's law", T * 1000);
    check(worst < 0.0015, what, "%.4f cents", worst * 100);
  }
}

// ---- cost --------------------------------------------------------------------------------------------------------------
static void cost() {
  for (int law : {1, 4})
    for (int snap : {0, 2}) {
      GlideVoices g;
      g.prepare(48000, 128);
      for (auto [p, v] : Settings{{kLaw, double(law)}, {kFrom, 2}, {kTimeMs, 1500}, {kSpringHz, 0.5}, {kDamping, 0}, {kDistance, 1.2}, {kQuantize, double(snap)}}) g.set(p, v);
      const int voices = 16, spans = 375;   // one second
      g.begin();
      g.note_on(0, 1, 0, 36);
      g.finish(128);
      for (int k = 0; k < 20; ++k) { g.begin(); g.finish(128); }
      g.begin();
      for (int i = 0; i < voices; ++i) g.note_on(0, 10 + i, 0, 60 + i);
      const auto c0 = g.counts();
      g.finish(128);
      const auto t0 = std::chrono::steady_clock::now();
      for (int k = 1; k < spans; ++k) { g.begin(); g.finish(128); }
      const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
      const auto c = g.counts();
      const double ticks = double(c.ticks - c0.ticks) / voices, pows = double(c.pows - c0.pows) / voices;
      char what[120];
      std::snprintf(what, sizeof what, "cost, %s%s: at most one evaluation and two powers a voice each 16 samples", kLawNames[law], snap ? ", snapped" : "");
      check(ticks <= 3000 && ticks > 2900 && pows <= 2 * ticks, what, "%.0f evaluations, %.0f powers a voice-second; %.4f %% of a core a voice (timed, not judged)", ticks, pows, us / voices / 1e4);
    }
}

int main() {
  laws();
  spring();
  blocks();
  between();
  snap();
  starts();
  mono();
  jumps();
  on_top();
  bank();
  cost();
  std::printf("glide_voice_check: %s\n", g_fails ? "RED" : "GREEN");
  return g_fails ? 1 : 0;
}
