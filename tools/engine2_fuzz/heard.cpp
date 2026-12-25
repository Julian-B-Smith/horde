// Three faults the human heard in the old engine, judged on the new one: steals that click (B459), the default level that
// clips (B486, B489) and member spreads that step at the control tick (B460, B485). ROADMAP B761; ADR-426 ruling 15.
// Built and run by tools/engine2_heard_check.py, whose header says what is and is not proven. It drives the engine only
// through its public API (horde_engine.h). Seeded, no clock. "Item" is the clean room's own suite.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "flush_to_zero.h"
#include "horde_engine.h"

namespace {
using horde::Event, horde::EventType, horde::OutType, horde::ParamInfo;

// Item 10.3's ratified numbers: VO-3's 5 ms; an error of 1.5 of the ramp's steepest step, and 1e-6; a first sample at or
// under 0.005; and "audible", over 0.02. 10.3 allows the 1e-6 inside the fade alone and wants
// the same bits before it; here it holds everywhere, because what must sound is a sum of float renders. Item 10.b10's: a ramp
// bends by at most 1e-9 of 1 + the value. QS-5's: 0 dBFS.
constexpr double kPi = 3.14159265358979323846, kFade = 0.005, kRampStep = 1.5 * kPi / 2, kSame = 1e-6, kFromSilence = 0.005, kAudible = 0.02, kBend = 1e-9, kFullScale = 1;
// C.0's raised cosine
double rising(double n, double N) { return n <= 0 ? 0 : n >= N ? 1 : 0.5 * (1 - std::cos(kPi * n / N)); }

struct Setting { std::string key; double x; };   // x in the row's own unit; a stepped row's option as the manifest numbers it
using Patch = std::vector<Setting>;
struct Note { int key; long on, off; double velocity = 0.8, volume = 1; };   // samples; volume: the note's expression (IF-1)
struct Sound { std::vector<float> l, r; std::vector<horde::OutEvent> out; };

Event set(const Setting& s) {
  const ParamInfo* p = horde::find_param(s.key);
  if (!p) std::printf("engine2_heard: RED (the manifest has no row %s)\n", s.key.c_str()), std::exit(2);
  const double span = p->hi - p->lo;
  Event e;
  e.param_id = p->id;
  switch (p->law) {   // value_of's inverse
    case horde::Law::Log: e.value = std::log(s.x / p->lo) / std::log(p->hi / p->lo); break;
    case horde::Law::Pow: e.value = std::sqrt((s.x - p->lo) / span); break;
    case horde::Law::LogOffZone: e.value = 0.01 + 0.99 * std::log(s.x / 0.004) / std::log(p->hi / 0.004); break;
    case horde::Law::Step: e.value = (s.x - p->lo) / (p->steps - 1); break;
    default: e.value = (s.x - p->lo) / span;
  }
  return e;
}
Event note(EventType type, std::size_t i, int key, double value) {
  Event e;
  e.type = type, e.note_id = int(i) + 1, e.channel = 0, e.key = std::int16_t(key), e.value = value;
  e.expression = horde::ExpressionKind::Volume;   // read for an Expression event alone
  return e;
}
template <class Each>
Sound play(double rate, const Patch& patch, const std::vector<Note>& notes, long frames, const std::vector<int>& blocks, Each&& each) {
  auto e = horde::make_engine();
  if (!e || !e->prepare(rate, 4096)) std::printf("engine2_heard: RED (the engine refused to prepare)\n"), std::exit(2);
  std::vector<Event> events;
  for (const auto& s : patch) events.push_back(set(s));
  e->flush(events.data(), events.size());
  e->reset();   // DT-6: no glide into the first note
  std::vector<std::pair<long, Event>> score;
  for (std::size_t i = 0; i < notes.size(); ++i) {
    if (notes[i].volume != 1) score.push_back({notes[i].on, note(EventType::Expression, i, notes[i].key, notes[i].volume)});
    score.push_back({notes[i].on, note(EventType::NoteOn, i, notes[i].key, notes[i].velocity)});
    score.push_back({notes[i].off, note(EventType::NoteOff, i, notes[i].key, 0)});
  }
  std::stable_sort(score.begin(), score.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
  Sound s{std::vector<float>(std::size_t(frames)), std::vector<float>(std::size_t(frames)), {}};
  std::vector<horde::OutEvent> out(256);
  std::size_t next = 0;
  for (long t = 0, k = 0; t < frames; ++k) {
    const int n = int(std::min<long>(blocks[std::size_t(k) % blocks.size()], frames - t));
    for (events.clear(); next < score.size() && score[next].first < t + n; ++next)
      events.push_back(score[next].second), events.back().sample = std::uint32_t(score[next].first - t);
    horde2::underFlushToZero([&] { e->process(events.data(), events.size(), nullptr, 0, s.l.data() + t, s.r.data() + t, n); });
    for (std::size_t got; (got = e->drain_output_events(out.data(), out.size())) > 0;) s.out.insert(s.out.end(), out.begin(), out.begin() + long(got));
    t += n;
    each(t, *e);
  }
  // The engine writes zero over a non-finite sample (RT-3), which every judge here would take for quiet.
  if (e->counters().nonfinite_latch) std::printf("engine2_heard: RED (a non-finite output)\n"), std::exit(2);
  return s;
}
Sound play(double rate, const Patch& patch, const std::vector<Note>& notes, long frames, const std::vector<int>& blocks = {512}) {
  return play(rate, patch, notes, frames, blocks, [](long, horde::Engine&) {});
}
double peak(const Sound& s, long from, long to) {
  double p = 0;
  for (long i = std::max(from, 0L); i < std::min(to, long(s.l.size())); ++i) p = std::max({p, std::fabs(double(s.l[std::size_t(i)])), std::fabs(double(s.r[std::size_t(i)]))});
  return p;
}

template <class... A>
std::string text(const char* format, A... a) {
  char b[300];
  std::snprintf(b, sizeof b, format, a...);
  return b;
}
Patch with(Patch a, const Patch& b) { a.insert(a.end(), b.begin(), b.end()); return a; }
using Why = std::map<std::string, std::string>;   // judge: the first thing it has against the run; empty is green

// ---- 1 STEAL -----------------------------------------------------------------------------------------------------------
enum Fault { kNone, kCut, kShort, kEarly, kMidAttack, kOtherBits, kDeaf, kLongWait, kNoTakes };
struct Case { std::string name; double rate; Patch patch; int pool; std::vector<Note> notes; long frames; bool line; };
struct Part { long take, wait; Sound x; };   // notes taken at one moment, sounding alone; take -1: never taken

// What the pool of `pool` voices must play, built from renders in which no voice is ever taken (64 voices): the notes
// that are taken at one moment sound alone (every other note's volume is 0), times the fade; the rest go on. DT-4 makes
// this exact: a note-on never changes a voice already sounding. A note that waited is struck, and released, late.
Why steal(const Case& c, Fault fault, std::string* line) {
  Why why;
  const auto say = [&](const char* judge, const std::string& what) { why.try_emplace(judge, what); };
  auto sent = c.notes;
  if (fault == kDeaf) for (auto& n : sent) n.off = std::max(n.off, c.frames);
  const Patch real = with(c.patch, {{"voice.polyphony", fault == kNoTakes ? 64 : double(c.pool)}});
  const Sound a = play(c.rate, real, sent, c.frames);
  if (fault == kOtherBits) sent.back().on += 1;
  const Sound b = play(c.rate, real, sent, c.frames, {1, 37, 256, 7, 1024, 128});
  if (a.l != b.l || a.r != b.r) say("bits", "another block plan renders other samples (DT-2)");

  const std::size_t count = c.notes.size();
  std::vector<long> taken(count, -1), late(count, 0), order;
  std::vector<bool> freed(count, false), begun(count, false);
  std::map<long, long> waits;   // the moments of the takes, and each one's fade
  int choices = 0, takes = 0;
  for (const auto& o : a.out) {
    const long at = long(o.sample);
    const auto id = std::size_t((o.type == OutType::VoiceTaken ? o.new_note_id : o.note_id) - 1);
    if (o.type == OutType::VoiceFreed && id < count) freed[id] = true;
    if (o.type == OutType::VoiceStarted) {
      begun[id] = true, order.push_back(long(id));   // the engine numbers the notes (DT-4) in this order, so the reference does too
      if (at != c.notes[id].on + late[id]) say("wait", text("note %zu starts at %ld, not at %ld", id + 1, at, c.notes[id].on + late[id]));
    }
    if (o.type != OutType::VoiceTaken) continue;
    const auto old = std::size_t(o.old_note_id - 1);
    const auto up = [&](std::size_t i) { return c.notes[i].off + late[i] <= at; };
    bool tail = false;
    for (std::size_t i = 0; i < count; ++i) tail |= begun[i] && up(i) && taken[i] < 0 && !freed[i];
    choices += tail && std::any_of(c.notes.begin(), c.notes.end(), [&](const Note& n) { return n.on < at && n.off > at; });
    if (tail && !up(old)) say("held", text("at %.3f s note %zu, still held, is taken while a released note sounds (VO-2)", double(at) / c.rate, old + 1));
    ++takes, taken[old] = at, late[id] = waits[at] = long(o.start_sample) - at + 2 * (fault == kLongWait);
    if (std::fabs(double(late[id]) - kFade * c.rate) >= 1) say("wait", text("a wait of %ld samples, not 5 ms", late[id]));
  }
  if (order.size() != count) say("wait", text("%zu of %zu notes start", order.size(), count));
  if (!takes || (c.line && !choices)) say("empty", "no voice was taken, or none with a held and a released note to choose from");
  if (!takes || order.size() != count || fault == kDeaf) return why;   // no reference to build

  const auto alone = [&](long frames, long shift, auto&& chosen) {
    std::vector<Note> notes;
    for (const long i : order) {
      Note n = c.notes[std::size_t(i)];
      const long by = late[std::size_t(i)] ? late[std::size_t(i)] - shift : 0;
      n.on += by, n.off += by, n.volume = chosen(std::size_t(i)) ? 1 : 0;
      notes.push_back(n);
    }
    return play(c.rate, with(c.patch, {{"voice.polyphony", 64}}), notes, frames);
  };
  const auto parts = [&](long shift) {
    std::vector<Part> p{{-1, 0, alone(c.frames, shift, [&](std::size_t i) { return taken[i] < 0; })}};
    for (const auto& [at, wait] : waits) p.push_back({at, wait, alone(at + wait, shift, [&, at = at](std::size_t i) { return taken[i] == at; })});
    return p;
  };
  const auto sum = [&](const std::vector<Part>& p, Fault f, bool right) {
    std::vector<double> y(std::size_t(c.frames), 0.0);
    for (const auto& [at, wait, x] : p)
      for (long n = 0; n < long(x.l.size()); ++n) {
        double gain = at < 0 || n < at ? 1 : 1 - rising(double(n - at), double(wait));
        if (at >= 0 && n >= at && f == kCut) gain = 0;
        if (at >= 0 && n >= at && f == kShort) gain = std::max(gain, 1.0 / 16);   // the ramp stops there, and the sound with it at the fade's end
        y[std::size_t(n)] += gain * double(right ? x.r[std::size_t(n)] : x.l[std::size_t(n)]);
      }
    return y;
  };
  const auto good = parts(0), early = fault == kEarly ? parts(1) : std::vector<Part>{};
  struct { double over = 0, error = 0, allowed = 0, at = 0; } worst[2];   // outside the fades, inside them: the furthest over its allowance
  for (const bool right : {false, true}) {
    const auto want = sum(good, kNone, right);
    std::vector<double> got = right ? std::vector<double>(a.r.begin(), a.r.end()) : std::vector<double>(a.l.begin(), a.l.end());
    if (fault == kCut || fault == kShort || fault == kEarly) got = sum(fault == kEarly ? early : good, fault, right);
    std::vector<double> allow(std::size_t(c.frames), kSame);
    for (const auto& [at, wait, x] : good)
      for (long n = at; at >= 0 && n < at + wait; ++n) allow[std::size_t(n)] += std::fabs(double(right ? x.r[std::size_t(n)] : x.l[std::size_t(n)])) * kRampStep / double(wait);
    for (std::size_t n = 0; n < want.size(); ++n) {
      const double error = std::fabs(got[n] - want[n]), over = error / allow[n];
      const auto next = waits.upper_bound(long(n));
      const bool fading = next != waits.begin() && long(n) < std::prev(next)->first + std::prev(next)->second;
      if (over > worst[fading].over) worst[fading] = {over, error, allow[n], double(n) / c.rate};
    }
  }
  for (const bool fading : {false, true})
    if (const auto& w = worst[fading]; w.over > 1) say(fading ? "fade" : "start", text("%.3g off what must sound at %.4f s (allowed %.2g)", w.error, w.at, w.allowed));
  double old_sound = 1;   // the quietest of the taken sounds, by its peak where it fades
  for (const auto& [at, wait, x] : good) if (at >= 0) old_sound = std::min(old_sound, peak(x, at, at + wait));
  if (old_sound <= kAudible) say("empty", text("a taken sound peaks at %.3g: nothing to hear end", old_sound));
  // On the reference, not the output: "start" has just held the output to it.
  const long first = waits.begin()->first, starts = first + waits.begin()->second;
  const Sound fresh = alone(std::min(c.frames, starts + 2000), 0, [&](std::size_t i) { return late[i] && c.notes[i].on == first; });
  const long from = fault == kMidAttack ? starts + std::lround(0.02 * c.rate) : starts;
  if (peak(fresh, from, from + 1) > kFromSilence || peak(fresh, 0, starts) > 0) say("silence", text("the new notes start at %.3g", peak(fresh, from, from + 1)));
  if (peak(fresh, starts + 400, starts + 1400) <= kAudible) say("empty", "the new notes are not heard");
  if (line) *line = text("%d voices taken at %zu moments (%d with a held and a released note to choose from); the taken sounds peak at %.3f or more; the output is within %.2g of the allowance", takes, waits.size(), choices, old_sound, std::max(worst[0].over, worst[1].over));
  return why;
}
std::vector<Case> steal_cases(double rate) {
  const Patch plain = {{"osc1.unison", 1}, {"env1.release", 2}, {"env1.releaseCurve", 0}};   // item 10's own (setup)
  const Patch pad = {{"osc1.unison", 9}, {"osc1.detune", 0.5}, {"osc1.coupling", 0.45}, {"osc1.driftDepth", 10}, {"osc1.phaseRandom", 100}, {"osc2.on", 1},
                     {"osc2.octave", 1}, {"sub.on", 1}, {"noise.on", 1}, {"env1.attack", 0.1}, {"env1.release", 3}};
  std::vector<Case> all;
  const auto at = [&](double s) { return std::lround(s * rate); };
  for (const bool rich : {false, true}) {
    const auto chords = [&](const char* name, int pool, double held) {   // five triads, 0.35 s apart
      Case c{text("%s, %s, %.0f Hz", rich ? "pad" : "plain", name, rate), rate, rich ? pad : plain, pool, {}, at(1.75), false};
      for (int k = 0; k < 5; ++k) for (const int third : {0, 4, 7}) c.notes.push_back({(const int[]){48, 53, 55, 50, 57}[k] + third, at(0.35 * k), at(0.35 * k + held)});
      all.push_back(c);
    };
    chords("8 voices, some taken", 8, 0.3), chords("3 voices, tails", 3, 0.3), chords("3 voices, all held", 3, 0.4);
    Case c{text("%s, a line over a held chord, %.0f Hz", rich ? "pad" : "plain", rate), rate, rich ? pad : plain, 6, {}, at(0.9), true};
    for (const int key : {48, 52, 55}) c.notes.push_back({key, 0, at(1)});
    for (int k = 0; k < 10; ++k) c.notes.push_back({72 + 5 * k % 12, at(0.1 + 0.07 * k), at(0.15 + 0.07 * k)});
    all.push_back(c);
  }
  return all;
}

// ---- 2 HEADROOM --------------------------------------------------------------------------------------------------------
const std::pair<const char*, Patch> kSounds[] = {{"default", {}}, {"osc 2 added", {{"osc2.on", 1}}}, {"sub added", {{"sub.on", 1}}}, {"noise added", {{"noise.on", 1}}},
    {"every source on", {{"osc2.on", 1}, {"sub.on", 1}, {"noise.on", 1}}}, {"nine locked members", {{"osc1.unison", 9}, {"osc1.coupling", 1}}}};
double chord_peak(double rate, const Patch& patch) {   // OU-2's chord
  std::vector<Note> notes;
  for (const int key : {60, 64, 67, 71}) notes.push_back({key, 0, std::lround(3 * rate), 0.85});
  return peak(play(rate, patch, notes, std::lround(3 * rate)), 0, std::lround(3 * rate));
}

// ---- 3 SPREAD STEPS ----------------------------------------------------------------------------------------------------
// Every member spread that Motion grain governs, wandering (the drift law), and the value each one feeds. These tables, and
// nothing else here, name a spread: the wavetable's frame spread takes their place when the blades leave (S7).
const Patch kSpreadPatch = {{"osc1.unison", 5}, {"osc1.spreadLaw", 2}, {"osc1.spreadDrift", 6}, {"osc1.blade1.on", 1}, {"osc1.blade1.wave", 5}, {"osc1.blade1.depth", 0.6},
    {"osc1.blade1.positionSpread", 0.3}, {"osc1.blade1.widthSpread", 0.4}, {"osc1.blade1.depthSpread", 0.3}, {"osc1.blade1.shapeSpread", 0.3}, {"osc1.blade1.fmIndexSpread", 0.3}, {"osc1.blade1.cutSpread", 3}};
const std::pair<const char*, double horde::BladeView::*> kSpreadValues[] = {{"position", &horde::BladeView::centre}, {"width", &horde::BladeView::width}, {"depth", &horde::BladeView::depth},
    {"shape", &horde::BladeView::shape}, {"FM index", &horde::BladeView::fm_index}, {"cut", &horde::BladeView::cut}};
// Each in both: the engine ramps the spreads once for Sync (its default, and the pad the human heard) and once for the other modes.
const std::pair<const char*, Patch> kSpreadModes[] = {{"Sync", {{"osc1.blade1.mode", 0}}}, {"FM reset", {{"osc1.blade1.mode", 1}}}};
constexpr std::size_t kValues = std::size(kSpreadValues);
struct Ticks { int moved = 0, bent = 0; };   // control intervals in which a value moved, and moved in unequal shares

// The values fed to the blades after every sample, over 0.2 s, one control interval at a time: from the sample after a tick
// to the next tick's own, in which a ramp moves by equal shares and a step moves whole at the last. Item 10.b10 leaves the
// samples about a tick out, so an engine that steps at Motion grain 0 passes it; this reads them.
void fed_values(double rate, const Patch& mode, double grain, Ticks (&ticks)[kValues]) {
  const long interval = std::lround(rate / 1500), from = 100 * interval, frames = from + std::lround(0.2 * rate);   // PA-3's grid
  std::vector<double> v[kValues][5];
  play(rate, with(with(kSpreadPatch, mode), {{"osc1.motionGrain", grain}}), {{57, 0, frames}}, frames, {1}, [&](long done, horde::Engine& e) {
    horde::VoiceView view;
    if (done < from) return;
    for (int i = 0; i < e.voice_count(); ++i)
      if (e.observe_voice(i, view) && view.sounding)
        for (std::size_t k = 0; k < kValues; ++k) for (std::size_t m = 0; m < 5; ++m) v[k][m].push_back(view.osc[0].member[m].blade[0].*kSpreadValues[k].second);
  });
  for (std::size_t k = 0; k < kValues; ++k)
    for (const auto& x : v[k])   // x[1] is a tick's own sample
      for (std::size_t t = 2; t + std::size_t(interval) <= x.size(); t += std::size_t(interval)) {
        const auto move = [&](std::size_t n) { const double d = x[n] - x[n - 1]; return k ? d : d - std::round(d); };   // the position is circular
        double whole = 0, bend = 0;
        for (std::size_t n = t; n < t + std::size_t(interval); ++n) whole += move(n), bend = std::max(bend, n > t ? std::fabs(move(n) - move(n - 1)) : 0);
        const double tolerance = kBend * (1 + std::fabs(x[t]));
        ticks[k].moved += std::fabs(whole) > tolerance, ticks[k].bent += std::fabs(whole) > tolerance && bend > tolerance;
      }
}
// The sound: the size of its fourth difference at each place in the control interval, over the median place. A step at
// the tick stands out at one place; a sound that knows nothing of the tick is even, but for its own wave.
std::vector<double> places(double rate, const Patch& mode, const Setting& last) {
  const auto interval = std::size_t(std::lround(rate / 1500));
  const Sound s = play(rate, with(with(kSpreadPatch, mode), {last}), {{36, 0, std::lround(3 * rate)}}, std::lround(3 * rate));
  std::vector<double> e(interval, 0.0);
  for (std::size_t n = std::size_t(0.2 * rate); n < s.l.size(); ++n)
    for (const auto* x : {&s.l, &s.r}) {
      const auto at = [&](std::size_t back) { return double((*x)[n - back]); };
      const double d = at(0) - 4 * at(1) + 6 * at(2) - 4 * at(3) + at(4);
      e[n % interval] += d * d;
    }
  auto sorted = e;
  std::sort(sorted.begin(), sorted.end());
  for (auto& x : e) x = std::sqrt(x / sorted[interval / 2]);
  return e;
}

// One line of the report. A plant's line says FIRED and which judges spoke, or WRONG; a judged row's says ok or FAIL.
std::string row(const std::string& name, bool ok, const std::string& what) { return name + (ok ? ": ok -- " : ": FAIL -- ") + what + "\n"; }
std::string plant(const std::string& name, bool ok, const std::string& judges, const std::string& what) { return "plant " + name + (ok ? ": FIRED " : ": WRONG ") + judges + " -- " + what + "\n"; }

std::string steal_plant(const Case& c, const char* name, Fault fault, const char* judge) {
  const Why why = steal(c, fault, nullptr);
  std::string spoke;
  for (const auto& [by, what] : why) spoke += (spoke.empty() ? "" : " ") + by;
  return plant(name + (", " + c.name), why.count(judge), spoke, why.count(judge) ? why.at(judge) : "");
}
std::string steal_row(const Case& c) {
  std::string line, bad;
  for (const auto& [judge, what] : steal(c, kNone, &line)) bad += judge + ": " + what + "; ";
  return row("steal " + c.name, bad.empty(), bad + line);
}
std::string headroom(double rate, const char* name, const Patch& patch) {
  const double now = chord_peak(rate, patch), four = chord_peak(rate, with(patch, {{"out.level", 20 * std::log10(4.0)}}));   // the level the human heard clip, against today's
  return row(text("headroom %s, %.0f Hz", name, rate), now < kFullScale && now > kAudible, text("the chord peaks at %.3f of full scale", now)) +
         plant(text("four times the level, %s, %.0f Hz", name, rate), !(four < kFullScale), "headroom", text("%.3f of full scale", four));
}
std::string spread_fed(double rate, const char* mode, const Patch& patch) {
  Ticks smooth[kValues], stepped[kValues];
  fed_values(rate, patch, 0, smooth), fed_values(rate, patch, 1, stepped);
  std::string lines;
  for (std::size_t k = 0; k < kValues; ++k) {
    const char* const name = kSpreadValues[k].first;
    const auto [moved, bent] = smooth[k];
    lines += row(text("spread %s, %s, %.0f Hz", name, mode, rate), moved > 0 && bent == 0, text("Motion grain 0: %d of %d moves are not a ramp", bent, moved));
    lines += plant(text("Motion grain 1, %s, %s, %.0f Hz", name, mode, rate), stepped[k].moved > 0 && stepped[k].bent == stepped[k].moved, "spread", text("%d of %d moves are not a ramp", stepped[k].bent, stepped[k].moved));
  }
  return lines;
}
std::string spread_heard(double rate, const char* mode, const Patch& patch) {   // held still: the gradient law, the same spreads and no walk
  const auto still = places(rate, patch, {"osc1.spreadLaw", 0}), ramps = places(rate, patch, {"osc1.motionGrain", 0}), steps = places(rate, patch, {"osc1.motionGrain", 1});
  const auto at = std::size_t(std::max_element(steps.begin(), steps.end()) - steps.begin());
  const double line = *std::max_element(still.begin(), still.end());
  return row(text("spread heard, %s, %.0f Hz", mode, rate), std::fabs(ramps[at] - still[at]) < std::fabs(steps[at] - ramps[at]), text("Motion grain 0 reads %.3f at place %zu, nearer to %.3f (held still) than to %.3f (Motion grain 1)", ramps[at], at, still[at], steps[at])) +
         plant(text("Motion grain 1, heard, %s, %.0f Hz", mode, rate), steps[at] > line, "spread", text("%.3f at place %zu; held still, at most %.3f anywhere", steps[at], at, line));
}
}  // namespace

int main() {
  const auto cases = steal_cases(44100);   // plain 0 to 3, pad 4 to 7; the line over a held chord is the last of each
  const struct { const char* name; Fault fault; const char* judge; std::size_t which; bool both; } kPlants[] = {   // both: on the pad too; the others test this program, not the patch
      {"a cut with no ramp", kCut, "fade", 0, true}, {"a ramp that stops at a sixteenth", kShort, "fade", 0, true}, {"new notes one sample early", kEarly, "start", 0, true},
      {"new notes heard from 20 ms into their attack", kMidAttack, "silence", 0, false}, {"a note one sample late in the other block plan", kOtherBits, "bits", 0, false},
      {"a wait two samples too long", kLongWait, "wait", 0, false}, {"a pool that is never full", kNoTakes, "empty", 0, false}, {"a taken held note", kDeaf, "held", 3, true}};
  std::vector<std::function<std::string()>> jobs;
  for (const auto& p : kPlants) for (const std::size_t patch : {0, 4}) if (!patch || p.both) jobs.push_back([&cases, p, patch] { return steal_plant(cases[patch + p.which], p.name, p.fault, p.judge); });
  for (const double rate : {44100.0, 48000.0}) {
    for (const Case& c : steal_cases(rate)) jobs.push_back([c] { return steal_row(c); });
    for (const auto& s : kSounds) jobs.push_back([rate, &s] { return headroom(rate, s.first, s.second); });
    for (const auto& m : kSpreadModes) jobs.push_back([rate, &m] { return spread_fed(rate, m.first, m.second); }), jobs.push_back([rate, &m] { return spread_heard(rate, m.first, m.second); });
  }
  std::vector<std::string> lines(jobs.size());   // printed in order, so the report never depends on the threads
  std::atomic<std::size_t> next{0};
  std::vector<std::thread> threads;
  for (int i = 0; i < 4; ++i) threads.emplace_back([&] { for (std::size_t k; (k = next++) < jobs.size();) lines[k] = jobs[k](); });
  for (auto& t : threads) t.join();
  bool green = true;
  for (const auto& l : lines) std::printf("%s", l.c_str()), green &= l.find(": FAIL ") == l.npos && l.find(": WRONG ") == l.npos;
  std::printf("engine2_heard: %s\n", green ? "GREEN" : "RED");
  return green ? 0 : 1;
}
