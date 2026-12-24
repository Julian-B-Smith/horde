// The new engine's product-side fuzz: single settings and stacks of settings against six judges, and the planted faults
// each judge must catch (ROADMAP B761; ADR-426 ruling 15). Built and run by tools/engine2_fuzz_check.py, whose header
// says what is and is not proven. It drives the engine only through its public API (horde_engine.h). Seeded, no clock.
#include <algorithm>
#include <cfenv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "flush_to_zero.h"
#include "horde_engine.h"

namespace {
using horde::Event, horde::EventType, horde::ParamInfo;

// The frozen reference renders' largest peak, as clean-room check 4.p embeds it (item04_bank.cpp, kReferencePeak).
constexpr double kReferencePeak = 0.6721036434173584;
constexpr double kSounding = 1e-3;   // -60 dB, the bottom of every level row's range: a control patch must exceed it
// Notes release at their own setting for kOwnRelease seconds; then every envelope time above kCap comes down to it, so
// a 30 s release does not take 30 s. The deadline is all four stages at the cap (a one-shot envelope still runs its
// attack, hold and decay after the key is up), twice over: the times themselves glide (PA-1).
constexpr double kOwnRelease = 0.02, kCap = 0.05, kDeadline = kOwnRelease + 8 * kCap;
constexpr int kMaxBlock = 1024, kBlocks[] = {64, 512, 1, 37, 256, 1024, 7, 128};
constexpr double kRates[] = {44100, 48000, 96000};

enum Judge { kFinite, kBound, kSilence, kCoverage, kSounds, kHost, kJudges };
const char* const kJudgeName[kJudges] = {"non-finite", "bound", "silence", "coverage", "sounds", "host mode"};
enum Fault { kNone, kNoSwitch, kRunaway, kJustUnder, kSlowGrowth, kCounter, kLatch, kResets, kDeafToNoteOff, kFaintTail, kDropsRow, kDead };

struct Setting { const ParamInfo* row; double v, at; };   // at: a fraction of the hold; below 0, before the note
struct Case {
  std::string name;
  double rate = 44100, hold = 0.1, volume = 1;   // volume: the first note's expression, 0 to 4 (IF-1)
  int notes = 1;
  bool must_sound = false, hosts = false;         // judged by kSounds; rendered again from another host (kHost)
  std::uint32_t seed = 1;
  std::vector<Setting> settings;
};
struct Plan { std::vector<Case> cases; std::vector<const ParamInfo*> rows; };   // rows: what kCoverage holds the run to
struct Render {
  std::string why[kJudges];   // empty: that judge has nothing against it
  double peak, bound, growth_db;
  std::uint64_t bits = 14695981039346656037ull;   // FNV-1a over every output sample
};
struct Outcome { int failed[kJudges] = {}, blade_failures = 0, quiet = 0, hosts = 0; std::string first[kJudges]; double nearest = 0; };
using Reached = std::map<std::uint32_t, int>;     // row id -> 1 (minimum) | 2 (maximum), as read back from the engine

struct Rng {   // mulberry32
  std::uint32_t a;
  std::uint32_t next() {
    a += 0x6D2B79F5u;
    std::uint32_t t = (a ^ (a >> 15)) * (1u | a);
    t = (t + ((t ^ (t >> 7)) * (61u | t))) ^ t;
    return t ^ (t >> 14);
  }
  int pick(int n) { return int(next() % std::uint32_t(n)); }
  double unit() { return next() / 4294967296.0; }
};
template <class... A>
std::string text(const char* format, A... a) {
  char b[300];
  std::snprintf(b, sizeof b, format, a...);
  return b;
}
const ParamInfo* row(const std::string& key) {
  const ParamInfo* p = horde::find_param(key);
  if (!p) std::printf("engine2_fuzz: RED (the manifest has no row %s)\n", key.c_str()), std::exit(2);
  return p;
}
Event param(const ParamInfo* p, double v) {
  Event e;
  e.param_id = p->id, e.value = v;
  return e;
}
Event note(EventType type, int i, double value) {
  Event e;
  e.type = type, e.note_id = i + 1, e.channel = 0, e.key = std::int16_t(36 + 7 * i), e.value = value;
  e.expression = horde::ExpressionKind::Volume;   // read for an Expression event alone
  return e;
}

// The engine as the judges see it: its public calls, process() inside the switch as the shell's are, and at most one
// planted fault, added around the engine and never in it.
class Subject {
 public:
  Subject(Fault fault, const Case& c, double bound) : fault_(fault), end_(c.hold * c.rate), rate_(c.rate), bound_(bound) { ok = e_ && e_->prepare(c.rate, kMaxBlock); }
  void start(const std::vector<Event>& patch) { const auto k = keep(patch); e_->flush(k.data(), k.size()); e_->reset(); }   // DT-6: no glide into the note
  void process(const std::vector<Event>& events, float* l, float* r, int n) {
    const auto call = [&] {
      const auto k = keep(events);
      e_->process(k.data(), k.size(), nullptr, 0, l, r, n);
      for (int i = 0; i < n; ++i, ++clock_) l[i] = spoil(l[i]), r[i] = spoil(r[i]);
    };
    if (fault_ == kNoSwitch) call();
    else horde2::underFlushToZero(call);
  }
  horde::Counters counters() const {
    auto k = e_->counters();
    if (fault_ == kCounter) k.nonfinite_output_samples = 1;
    if (fault_ == kLatch) k.nonfinite_latch = true;
    if (fault_ == kResets) k.nonfinite_voice_resets = 1;
    return k;
  }
  bool silent() const { return e_->silent(); }
  double param_v(std::uint32_t id) const { return e_->param_v(id); }
  bool ok = false;

 private:
  float spoil(float x) const {
    if (fault_ == kDead) return 0;
    if (fault_ == kFaintTail) return x + 1e-20f;
    if (fault_ == kSlowGrowth) return float(x * std::pow(10.0, 4.0 / 20 * clock_ / rate_));   // 4 dB a second
    // A rise that arrives as the notes end, just over the case's own bound or (the control) just under it.
    if ((fault_ == kRunaway || fault_ == kJustUnder) && clock_ < end_)
      return std::max(x, float(bound_ * (fault_ == kRunaway ? 1.01 : 0.99) * std::exp((clock_ + 1 - end_) / (0.02 * rate_))));
    return x;
  }
  std::vector<Event> keep(std::vector<Event> events) const {
    if (fault_ == kDeafToNoteOff) std::erase_if(events, [](const Event& e) { return e.type == EventType::NoteOff; });
    if (fault_ == kDropsRow) std::erase_if(events, [](const Event& e) { return e.type == EventType::Param && e.param_id == row("sub.bumpAmount")->id; });
    return events;
  }
  std::unique_ptr<horde::Engine> e_ = horde::make_engine();
  Fault fault_;
  double end_, rate_, bound_, clock_ = 0;
};

Render render(const Case& c, Fault fault, int rounding = FE_TONEAREST, Reached* reached = nullptr) {
  Render r{};
  // Every number is worked out before the host's rounding mode is set. A row's largest value passed through sets the bound.
  Subject s(fault, c, fault == kRunaway || fault == kJustUnder ? render(c, kNone).bound : 0);
  if (!s.ok) return r.why[kFinite] = "the engine refused to prepare", r;
  const auto at = [&](double seconds) { return std::uint64_t(std::lround(seconds * c.rate)); };
  const std::uint64_t off = at(c.hold), deadline = off + at(kDeadline);
  std::vector<Event> patch, events;
  std::vector<std::pair<std::uint64_t, Event>> score;
  for (int i = 0; i < c.notes; ++i) score.push_back({at(0.01 * i), note(EventType::NoteOn, i, 0.85 - 0.1 * i)});
  if (c.volume != 1) score.push_back({0, note(EventType::Expression, 0, c.volume)});
  for (const auto& x : c.settings) {
    if (x.at < 0) patch.push_back(param(x.row, x.v));
    else score.push_back({std::uint64_t(x.at * double(off)), param(x.row, x.v)});
  }
  const auto by_time = [](const auto& a, const auto& b) { return a.first < b.first; };
  std::stable_sort(score.begin(), score.end(), by_time);
  double level = -INFINITY, mix = -INFINITY;
  for (std::size_t i = 0; i < horde::manifest_size(); ++i) {
    const ParamInfo& p = horde::manifest_param(i);
    const std::string key = p.key;
    double v = s.param_v(p.id);
    for (const auto& e : patch) if (e.param_id == p.id) v = e.value;
    double most = horde::value_of(p, v);
    for (const auto& [t, e] : score) if (e.type == EventType::Param && e.param_id == p.id) v = e.value, most = std::max(most, horde::value_of(p, v));
    if (key == "out.level") level = most;
    if (key.rfind("mix.", 0) == 0) mix = std::max(mix, most);
    const std::string stage = key.rfind("env", 0) == 0 ? key.substr(5) : "";
    if ((stage != "attack" && stage != "hold" && stage != "decay" && stage != "release") || horde::value_of(p, v) <= kCap) continue;
    while (horde::value_of(p, v) > kCap) v -= 1.0 / 256;   // each of these rows' laws rises with v
    score.push_back({off + at(kOwnRelease), param(&p, std::max(v, 0.0))});
  }
  for (int i = 0; i < c.notes; ++i) score.push_back({off, note(EventType::NoteOff, i, 0)});
  std::stable_sort(score.begin(), score.end(), by_time);
  const auto read_back = [&](const std::vector<Event>& sent) {
    for (const auto& e : sent)
      if (reached && e.type == EventType::Param && (e.value == 0 || e.value == 1) && s.param_v(e.param_id) == e.value) (*reached)[e.param_id] |= e.value == 0 ? 1 : 2;
  };

  const int before = std::fegetround();
  std::fesetround(rounding);
  s.start(patch);
  read_back(patch);
  Rng rng{c.seed};
  std::vector<float> l(kMaxBlock), rr(kMaxBlock);
  double peak_at = 0, energy[2] = {};
  std::uint32_t voices = 1;
  std::uint64_t t = 0, unfinite = 0;
  std::size_t next = 0;
  // Until the engine calls itself silent with the score played, or the deadline; then one more block, which must be zero.
  for (bool done = false; !done;) {
    done = t >= deadline || (next == score.size() && s.silent());
    const int n = done ? kMaxBlock : kBlocks[rng.pick(8)];
    for (events.clear(); next < score.size() && score[next].first < t + std::uint64_t(n); ++next) {
      events.push_back(score[next].second);
      events.back().sample = std::uint32_t(score[next].first - t);
    }
    s.process(events, l.data(), rr.data(), n);
    read_back(events);
    voices = std::max(voices, s.counters().voices_sounding);
    double loudest = 0;
    for (std::size_t i = 0; i < std::size_t(n); ++i, ++t)
      for (const float x : {l[i], rr[i]}) {
        const double a = std::fabs(double(x)), now = double(t) / c.rate;
        if (!std::isfinite(x)) ++unfinite;
        else loudest = std::max(loudest, a);
        if (a > r.peak) r.peak = a, peak_at = now;
        if (now >= 2 && now < 4) energy[0] += a * a;
        if (now >= c.hold - 2 && now < c.hold) energy[1] += a * a;
        std::uint32_t b;
        std::memcpy(&b, &x, sizeof b);
        r.bits = (r.bits ^ b) * 1099511628211ull;
      }
    if (done && (!s.silent() || loudest != 0)) r.why[kSilence] = text("%.2f s after the notes' end: silent() is %s and a block peaks at %.3g", double(t - off) / c.rate, s.silent() ? "true" : "false", loudest);
  }
  std::fesetround(before);

  if (energy[0] > 0 && energy[1] > 0) r.growth_db = 10 * std::log10(energy[1] / energy[0]);
  // The counters, not only the samples: the engine writes zero over a non-finite sample before it leaves (RT-3).
  const auto k = s.counters();
  if (unfinite || k.nonfinite_output_samples || k.nonfinite_latch || k.nonfinite_voice_resets)
    r.why[kFinite] = text("%d samples; counted: %d output samples of %d, latch %d, %d voice resets", int(unfinite), int(k.nonfinite_output_samples), int(2 * t), int(k.nonfinite_latch), int(k.nonfinite_voice_resets));
  // 4.p's formula with this case's own level, mix, volume and voices: 4 (12 dB) the margin, 4 the sources.
  r.bound = 4 * kReferencePeak * std::pow(10.0, level / 20) * std::pow(10.0, mix / 20) * 4 * std::max(1.0, c.volume) * std::max(1.0, voices / 4.0);
  if (!(r.peak <= r.bound)) r.why[kBound] = text("peak %.4g over %.4g, at %.2f s", r.peak, r.bound, peak_at);
  if (c.must_sound && !(r.peak > kSounding)) r.why[kSounds] = text("peak %.3g where a note must sound", r.peak);
  return r;
}

// ---- the cases --------------------------------------------------------------------------------------------------------
// Everything on, so the sound passes through the row under test; the blades' modes turn with the case.
std::vector<Setting> all_on(int turn) {
  std::vector<Setting> s;
  for (const char* k : {"osc2.on", "sub.on", "noise.on", "noise.resonator", "noise.whisper", "noise.wind", "osc1.blade1.on", "osc1.blade2.on", "osc2.blade1.on", "osc2.blade2.on"})
    s.push_back({row(k), 1, -1});
  for (const auto& [k, v] : {std::pair{"osc1.unison", 0.07}, {"osc2.unison", 0.07}, {"osc1.crossMod", 0.5}, {"osc1.feedback", 0.5}, {"osc1.coupling", 0.8}, {"osc1.driftDepth", 0.5}, {"sub.drive", 0.5}, {"noise.filter", 0.34}})
    s.push_back({row(k), v, -1});
  for (const char* k : {"osc1.blade1.mode", "osc1.blade2.mode", "osc2.blade1.mode", "osc2.blade2.mode"}) s.push_back({row(k), (turn++ % 7) / 6.0, -1});
  return s;
}
void add_rows(Plan& p, const std::string& prefix) {
  for (std::size_t i = 0; i < horde::manifest_size(); ++i) {
    const ParamInfo& r = horde::manifest_param(i);
    if (r.reserved || std::string(r.key).rfind(prefix, 0) != 0) continue;
    p.rows.push_back(&r);
    for (int end : {0, 1}) {
      const int n = int(p.cases.size());
      Case c;
      c.name = text("%s at its %s", r.key, end ? "maximum" : "minimum");
      c.rate = kRates[n % 3], c.notes = 1 + n / 2 % 4, c.seed = std::uint32_t(n + 1), c.settings = all_on(n / 2);
      c.settings.push_back({&r, double(end), -1});
      p.cases.push_back(c);
    }
  }
}
void add_sounding(Plan& p) {   // each source alone, at each rate
  const char* const on[] = {"osc1.on", "osc2.on", "sub.on", "noise.on"};
  for (int n = 0; n < 12; ++n) {
    Case c;
    c.name = text("control patch, %s alone", on[n / 3]);
    c.rate = kRates[n % 3], c.must_sound = true, c.hosts = n % 4 == 0;
    for (int s = 0; s < 4; ++s) c.settings.push_back({row(on[s]), double(s == n / 3), -1});
    p.cases.push_back(c);
  }
}
// Seeded stacks: half of the values at an end; every other stack sends about half of its rows while the notes sound.
void add_stacks(Plan& p, const char* name, int count, double hold, std::uint32_t seed) {
  for (int n = 0; n < count; ++n) {
    Rng rng{seed + std::uint32_t(n)};
    Case c;
    c.name = text("%s %d", name, n);
    c.rate = kRates[n % 3], c.hold = hold, c.notes = 1 + rng.pick(4), c.volume = rng.pick(2) ? 4 * rng.unit() : 1;
    c.seed = rng.a, c.hosts = n % 8 == 0, c.settings = all_on(rng.pick(7));
    for (int k = 4 + rng.pick(37); k > 0; --k) {
      const ParamInfo& r = horde::manifest_param(std::size_t(rng.pick(int(horde::manifest_size()))));
      const double v = rng.pick(2) ? double(rng.pick(2)) : rng.unit(), when = n % 2 && rng.pick(2) ? rng.unit() : -1;
      if (!r.reserved) c.settings.push_back({&r, v, when});
    }
    p.cases.push_back(c);
  }
}

// ---- the run ----------------------------------------------------------------------------------------------------------
// The settings a failure needs: each is taken away in turn, and stays away while the same judge still fails.
std::string minimised(Case c, int judge, bool& blade) {
  for (std::size_t i = 0; i < c.settings.size();) {
    Case less = c;
    less.settings.erase(less.settings.begin() + std::ptrdiff_t(i));
    if (render(less, kNone).why[judge].empty()) ++i;
    else c = less;
  }
  std::string s = text(" [%.0f Hz, %d notes, %.2f s, volume %.3f, block seed %u; needs", c.rate, c.notes, c.hold, c.volume, c.seed);
  for (const auto& x : c.settings) s += text(x.at < 0 ? " %s=%.17g" : " %s=%.17g@%.4f", x.row->key, x.v, x.at), blade |= std::strstr(x.row->key, ".blade") != nullptr;
  return s + (blade ? "] BLADE ROWS" : "] no blade row");
}
Outcome run(const Plan& plan, Fault fault, bool say) {
  Outcome o;
  Reached reached;
  const auto fail = [&](int judge, const std::string& why) {
    if (!o.failed[judge]++) o.first[judge] = why;
    if (say) std::printf("FAIL %s: %s\n", kJudgeName[judge], why.c_str());
  };
  for (const Case& c : plan.cases) {
    Render r = render(c, fault, FE_TONEAREST, &reached);
    const int mode = o.hosts % 3;
    if (c.hosts && render(c, fault, mode == 0 ? FE_UPWARD : mode == 1 ? FE_DOWNWARD : FE_TOWARDZERO).bits != r.bits)
      r.why[kHost] = text("other bits from a host that rounds %s", mode == 0 ? "up" : mode == 1 ? "down" : "toward zero");
    o.hosts += c.hosts;
    o.quiet += r.peak <= kSounding;
    if (r.bound > 0) o.nearest = std::max(o.nearest, r.peak / r.bound);
    for (int j = 0; j < kJudges; ++j) {
      if (r.why[j].empty()) continue;
      bool blade = false;
      const std::string needs = say && j != kHost ? minimised(c, j, blade) : "";
      o.blade_failures += blade;
      fail(j, c.name + ": " + r.why[j] + needs);
    }
    if (say && c.hold >= 4) std::printf("     %s: %.0f Hz, %d notes: peak %.3g of %.3g, growth %+.2f dB (the last 2 s against seconds 2 to 4; printed, not judged)\n", c.name.c_str(), c.rate, c.notes, r.peak, r.bound, r.growth_db);
  }
  for (const auto* p : plan.rows)
    if (reached[p->id] != 3) fail(kCoverage, text("%s never read back at its %s", p->key, reached[p->id] == 1 ? "maximum" : reached[p->id] == 2 ? "minimum" : "minimum or its maximum"));
  return o;
}
}  // namespace

int main(int argc, char** argv) {
  const std::uint32_t seed = argc > 1 ? std::uint32_t(std::strtoul(argv[1], nullptr, 10)) : 7610u;
  std::setvbuf(stdout, nullptr, _IOLBF, 0);
  bool green = true;

  // The same judges on a few cases: clean, then once per fault. The fault's own judge must fire, and no other.
  Plan small;
  add_rows(small, "sub.bumpA");
  add_sounding(small);
  small.cases.push_back({.name = "12 s hold, default patch", .hold = 12, .settings = {}});
  const struct { const char* name; Fault fault; int judge; } kPlants[] = {
      {"control: no fault", kNone, -1}, {"control: a rise ending 1 % under the bound", kJustUnder, -1},
      {"a runaway ending 1 % over the bound", kRunaway, kBound}, {"growth of 4 dB/s, over the bound only on the long hold", kSlowGrowth, kBound},
      {"a non-finite sample counted, clean samples", kCounter, kFinite}, {"the non-finite latch alone", kLatch, kFinite}, {"a non-finite voice reset alone", kResets, kFinite},
      {"deaf to note-offs", kDeafToNoteOff, kSilence}, {"1e-20 left behind silent()", kFaintTail, kSilence},
      {"sub.bumpAmount never reaches the engine", kDropsRow, kCoverage}, {"a silent engine", kDead, kSounds}, {"the flush-to-zero switch removed", kNoSwitch, kHost}};
  for (const auto& p : kPlants) {
    const Outcome o = run(small, p.fault, false);
    std::string fired;
    bool ok = p.judge < 0 || o.failed[p.judge] > 0;
    for (int j = 0; j < kJudges; ++j) if (o.failed[j]) fired += text(" %s x%d", kJudgeName[j], o.failed[j]), ok &= j == p.judge;
    green &= ok;
    std::printf("plant %s: %s%s%s%s\n", p.name, !ok ? "WRONG" : p.judge < 0 ? "GREEN" : "FIRED", fired.c_str(), p.judge < 0 ? "" : " -- ", p.judge < 0 ? "" : o.first[p.judge].c_str());
  }

  constexpr int kStacks = 300;
  Plan full;
  add_rows(full, "");
  const std::size_t ends = full.cases.size();
  add_sounding(full);
  add_stacks(full, "stack", kStacks, 0.15, seed + 1000);
  add_stacks(full, "long hold", 3, 12, seed + 5000);   // one at each rate
  const Outcome o = run(full, kNone, true);
  int failures = 0;
  for (int f : o.failed) failures += f;
  green &= failures == 0 && !full.rows.empty();
  std::printf("coverage: %zu of the %zu rows that are not reserved read back at both ends (%zu in the manifest)\n", full.rows.size() - std::size_t(o.failed[kCoverage]), full.rows.size(), horde::manifest_size());
  std::printf("release: %.2f s at its own time, then every envelope time above %.2f s capped to it; silent within %.2f s of the notes' end\n", kOwnRelease, kCap, kDeadline);
  std::printf("nearest the bound: %.1f %% of it; %d cases peaked at or under -60 dBFS (settings that mute; judged like the rest)\n", 100 * o.nearest, o.quiet);
  std::printf("engine2_fuzz: %s (%zu cases: %zu one row at an end, 12 one source alone, %d stacks, 3 holds of 12 s; %d again from another host; seed %u; %d failures, %d of them needing blade rows)\n",
              green ? "GREEN" : "RED", full.cases.size(), ends, kStacks, o.hosts, seed, failures, o.blade_failures);
  return green ? 0 : 1;
}
