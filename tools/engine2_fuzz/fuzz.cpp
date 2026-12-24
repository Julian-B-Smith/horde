// The new engine's product-side fuzz: single settings and stacks of settings against six judges, and the planted faults
// each judge must catch (ROADMAP B761; ADR-426 ruling 15). Built and run by tools/engine2_fuzz_check.py, whose header
// says what is and is not proven. It drives the engine only through its public API (horde_engine.h). Seeded, no clock.
#include <algorithm>
#include <atomic>
#include <cfenv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <thread>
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
constexpr int kThreads = 4;
constexpr int kContexts = 8;   // seeded patches a row may be tried in before it is called unheard

enum Judge { kFinite, kBound, kSilence, kCoverage, kSounds, kHost, kJudges };
const char* const kJudgeName[kJudges] = {"non-finite", "bound", "silence", "coverage", "sounds", "host mode"};
enum Fault { kNone, kNoSwitch, kRunaway, kJustUnder, kSlowGrowth, kDoubling, kCorner, kCounter, kLatch, kResets, kDeafToNoteOff, kFaintTail, kDropsRow, kHidesRow, kDead };
const char* const kPlantRow = "sub.bumpAmount";   // the row the coverage and corner plants are about

struct Setting { const ParamInfo* row; double v, at; };   // at: a fraction of the hold; below 0, before the note
struct Case {
  std::string name;
  double rate = 44100, hold = 0.1, volume = 1;   // volume: the first note's expression, 0 to 4 (IF-1)
  int notes = 1, host = 0;                       // host: 1 to 3, rendered again from a host in that rounding mode (kHost)
  bool must_sound = false;                       // judged by kSounds, and struck at a velocity that sounds
  std::uint32_t seed = 1;                        // the keys, the velocities and the block sizes
  std::vector<Setting> settings;
};
constexpr int kHostModes[] = {FE_TONEAREST, FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO};
struct Render {
  std::string why[kJudges];   // empty: that judge has nothing against it
  double peak, bound;
  std::uint64_t bits = 14695981039346656037ull;   // FNV-1a over every sample that is not zero, and its place
};
// What a piece of the run saw. Pieces run on several threads and are added up in order, so the report never depends on them.
struct Outcome {
  int cases = 0, blade_failures = 0, quiet = 0, hosts = 0, rows = 0, selected = 0, retried = 0, faulty = 0;
  double nearest = 0;
  std::vector<std::pair<int, std::string>> failures;   // judge, why
};
using Piece = std::function<Outcome(Fault)>;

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
Event note(EventType type, int i, int key, double value) {
  Event e;
  e.type = type, e.note_id = i + 1, e.channel = 0, e.key = std::int16_t(key), e.value = value;
  e.expression = horde::ExpressionKind::Volume;   // read for an Expression event alone
  return e;
}

// The engine as the judges see it: its public calls, process() inside the switch as the shell's are, and at most one
// planted fault, added around the engine and never in it.
class Subject {
 public:
  Subject(Fault fault, const Case& c, double bound) : fault_(fault), row_(row(kPlantRow)->id), end_(c.hold * c.rate), rate_(c.rate), bound_(bound) {
    ok = e_ && e_->prepare(c.rate, kMaxBlock);
    for (const auto& x : c.settings) corner_ |= x.row->id == row_ && x.v == 1;
  }
  void start(const std::vector<Event>& patch) { const auto k = keep(patch); e_->flush(k.data(), k.size()); e_->reset(); }   // DT-6: no glide into the note
  void process(const std::vector<Event>& events, float* l, float* r, int n) {
    const auto call = [&] {
      const auto k = keep(events);
      e_->process(k.data(), k.size(), nullptr, 0, l, r, n);
      for (int i = 0; i < n; ++i, ++clock_) l[i] = spoil(l[i], false), r[i] = spoil(r[i], true);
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
  double param_v(std::uint32_t id) const { return fault_ == kHidesRow && id == row_ && told_ >= 0 ? told_ : e_->param_v(id); }
  bool ok = false;

 private:
  float spoil(float x, bool right) const {
    if (fault_ == kDead) return 0;
    if (fault_ == kFaintTail) return x + 1e-20f;
    if (fault_ == kSlowGrowth) return float(x * std::pow(10.0, 4.0 / 20 * clock_ / rate_));   // 4 dB a second
    if (fault_ == kDoubling) return float(x * std::exp2(clock_ / (0.04 * rate_)));
    // A rise that arrives as the notes end, just over the case's own bound or (the control) just under it.
    if ((fault_ == kRunaway || fault_ == kJustUnder || (fault_ == kCorner && corner_ && right)) && clock_ < end_)
      return std::max(x, float(bound_ * (fault_ == kJustUnder ? 0.99 : 1.01) * std::exp((clock_ + 1 - end_) / (0.02 * rate_))));
    return x;
  }
  std::vector<Event> keep(std::vector<Event> events) {
    if (fault_ == kDeafToNoteOff) std::erase_if(events, [](const Event& e) { return e.type == EventType::NoteOff; });
    if (fault_ == kDropsRow || fault_ == kHidesRow)
      std::erase_if(events, [&](const Event& e) { return e.type == EventType::Param && e.param_id == row_ && (told_ = e.value, true); });
    return events;
  }
  std::unique_ptr<horde::Engine> e_ = horde::make_engine();
  Fault fault_;
  std::uint32_t row_;
  bool corner_ = false;
  double end_, rate_, bound_, clock_ = 0, told_ = -1;
};

Render render(const Case& c, Fault fault, int host = 0) {
  Render r{};
  // Every number is worked out before the host's rounding mode is set. A row's largest value passed through sets the bound.
  Subject s(fault, c, fault == kRunaway || fault == kJustUnder || fault == kCorner ? render(c, kNone).bound : 0);
  if (!s.ok) return r.why[kFinite] = "the engine refused to prepare", r;
  const auto at = [&](double seconds) { return std::uint64_t(std::lround(seconds * c.rate)); };
  const std::uint64_t off = at(c.hold), deadline = off + at(kDeadline);
  std::vector<Event> patch, events;
  std::vector<std::pair<std::uint64_t, Event>> score;
  Rng rng{c.seed};
  std::vector<int> keys;
  for (int i = 0; i <= c.notes; ++i) {   // the notes, then one more struck over them
    keys.push_back(24 + rng.pick(84));
    const double velocity = rng.unit();
    score.push_back({i < c.notes ? at(0.01 * i) : at(0.6 * c.hold), note(EventType::NoteOn, i, keys[std::size_t(i)], c.must_sound ? 0.85 : velocity)});
  }
  if (c.volume != 1) score.push_back({0, note(EventType::Expression, 0, keys[0], c.volume)});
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
  for (int i = 0; i <= c.notes; ++i) score.push_back({off, note(EventType::NoteOff, i, keys[std::size_t(i)], 0)});
  std::stable_sort(score.begin(), score.end(), by_time);
  const auto read_back = [&](const std::vector<Event>& sent) {   // the last value sent to a row is the one it holds
    for (std::size_t i = 0; i < sent.size(); ++i) {
      const auto same_row = [&](const Event& e) { return e.type == EventType::Param && e.param_id == sent[i].param_id; };
      if (sent[i].type == EventType::Param && std::none_of(sent.begin() + std::ptrdiff_t(i) + 1, sent.end(), same_row) && s.param_v(sent[i].param_id) != sent[i].value)
        r.why[kCoverage] = text("row id %u was sent %.17g and reads back %.17g", sent[i].param_id, sent[i].value, s.param_v(sent[i].param_id));
    }
  };

  const int before = std::fegetround();
  std::fesetround(kHostModes[host]);
  s.start(patch);
  read_back(patch);
  std::vector<float> l(kMaxBlock), rr(kMaxBlock);
  double peak_at = 0;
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
      for (const bool right : {false, true}) {
        const float x = right ? rr[i] : l[i];
        const double a = std::fabs(double(x));
        if (!std::isfinite(x)) ++unfinite;
        else loudest = std::max(loudest, a);
        if (a > r.peak) r.peak = a, peak_at = double(t) / c.rate;
        std::uint32_t b;
        std::memcpy(&b, &x, sizeof b);
        if (x != 0) r.bits = (((r.bits ^ b) * 1099511628211ull) ^ (2 * t + right)) * 1099511628211ull;
      }
    if (done && (!s.silent() || loudest != 0)) r.why[kSilence] = text("%.2f s after the notes' end: silent() is %s and a block peaks at %.3g", double(t - off) / c.rate, s.silent() ? "true" : "false", loudest);
  }
  std::fesetround(before);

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
// Rows the sound passes through only where another row selects them, and that seeded patches don't reliably reach: what
// a row's own patches also set, and why. "@" is the row's oscillator, "%" its blade; a stepped value is k / (options - 1).
// The spec's own list of what each row needs to be live is the table before PA-9 (6.6).
constexpr struct { const char* rows; const char* needs; const char* reason; } kSelectors[] = {
    {"env2.", "osc1.env=0.3333", "ENV 2 is heard only through a source that follows it (RC-6.5)"},
    {"env3.", "osc1.env=0.6667", "ENV 3, likewise"},
    {"env4.", "osc1.env=1", "ENV 4, likewise"},
    {".env", "env4.attack=0.5", "ENV 1 to ENV 4 start alike, so choosing another changes nothing until one is set apart"},
    {"noise.density", "noise.type=0.3333", "Crackle's row"},
    {"noise.rate", "noise.type=0.6667", "S&H's row"},
    {"noise.length", "noise.type=1", "LFSR's row"},
    {"noise.lfsrKeytrack", "noise.type=1", "LFSR's row"},
    {"sub.pulseWidth", "sub.wave=0.6667", "the pulse's row"},
    {"sub.softness", "sub.wave=1", "the smooth square's row"},
    {"sub.bump", "sub.wave=0.8333", "the bump's rows"},
    {"sub.bump2", "sub.bump2Amount=1", "the second harmonic has amount 0 by default"},
    {"sub.priority", "sub.voiceMode=1", "which note the mono sub follows"},
    {".dissolve", "@.onsetLock=1", "how the onset burst fades: there is none at 0"},
    {".harmonicReach", "@.detuneLaw=1", "the harmonic law's row"},
    {".panImage", "@.unison=0.4", "two members sit in the same seats in every image"},
    {".timingCorrection", "@.onsetScatter=1 @.unison=0.4", "corrects entries that are scattered"},
    {".spreadLaw", "@.blade1.positionSpread=0.9", "a law for spreads: they are 0 by default"},
    {".spreadDrift", "@.blade1.positionSpread=0.9 @.spreadLaw=0.5", "the drift law's row"},
    {".motionGrain", "@.blade1.positionSpread=0.9 @.spreadLaw=0.5", "how a moving spread reaches the blades"},
    {".quantize", "@.blade1.cutSpread=0.7 @.blade1.mode=0", "snaps cut-rate spreads"},
    {".stacking", "@.upperHears=1", "which blade hears the other: neither does at 0"},
    {".collisionPitch", "@.blade1.width=1 @.blade2.width=1 @.blade2.mode=0", "acts where the windows overlap, on a carrier; by default they do not"},
    {".cutHz", "%.cutIn=1 %.mode=0", "the cut rate in Hz, on a carrier"},
    {".shape", "%.wave=1 %.mode=0", "the sine->saw carrier's row"},
    {".cutRule", "@.blade2.spreadSource=1 %.mode=0", "blade 2 uses blade 1's rule by default; on a carrier"},
    {".ruleDepth", "@.blade2.spreadSource=1 %.mode=0 %.cutRule=0.3333", "the even rule has no ratios"},
    {"Spread", "@.blade2.spreadSource=1", "blade 2 uses blade 1's spreads by default"},
    {".positionSpread", "@.spreadLaw=0.25", "the gradient puts the outer members half a cycle either way, the same place at both ends"},
    {".spreadSource", "@.blade1.widthSpread=0.9", "the two blades' spreads are alike by default"},
    {".fm", "%.mode=0.1667 @.blade2.fmSource=1", "FM's rows; blade 2 uses blade 1's by default"},
    {".modShape", "%.mode=0.1667 @.blade2.fmSource=1", "FM's modulator, likewise"},
    {".modIn", "%.mode=0.1667 @.blade2.fmSource=1", "likewise"},
    {".modRate", "%.mode=0.1667 @.blade2.fmSource=1", "likewise"},
    {".fmSource", "@.blade1.fmDepth=1", "the two blades' FM is alike by default"},
    {".modRateHz", "%.modIn=1", "the modulator's rate in Hz"},
    {".blade2.rotate", "@.blade2.rotation=1", "blade 2 turns with blade 1 by default"},
    {".rotation", "@.blade1.rotate=1 @.blade2.rotate=0.2", "where a turning window starts, and with which blade"},
};
// Rows whose two ends are one place by the spec, a whole cycle apart: heard at the minimum against the middle.
bool circular(const ParamInfo& r) {
  const std::string key = r.key;
  return r.law == horde::Law::LinWraps || key == "sub.startPhase" || key == "sub.bumpPhase" || key == "sub.bump2Phase";
}
// Everything on, so the sound passes through the row under test; the blades' modes turn with the case.
std::vector<Setting> all_on(int turn) {
  std::vector<Setting> s;
  for (const char* k : {"osc2.on", "sub.on", "noise.on", "noise.resonator", "noise.whisper", "noise.wind", "osc1.blade1.on", "osc1.blade2.on", "osc2.blade1.on", "osc2.blade2.on"})
    s.push_back({row(k), 1, -1});
  for (const auto& [k, v] : {std::pair{"sub.drive", 0.5}, {"noise.filter", 0.34}}) s.push_back({row(k), v, -1});
  for (const char* osc : {"osc1.", "osc2."})
    for (const auto& [k, v] : {std::pair{"unison", 0.07}, {"crossMod", 0.5}, {"feedback", 0.5}, {"coupling", 0.8}, {"driftDepth", 0.5}}) s.push_back({row(std::string(osc) + k), v, -1});
  for (const char* k : {"osc1.blade1.mode", "osc1.blade2.mode", "osc2.blade1.mode", "osc2.blade2.mode"}) s.push_back({row(k), (turn++ % 7) / 6.0, -1});
  return s;
}
// 4 to 40 rows at seeded values, half of them at an end. Moving: about half of them while the notes sound, at one of
// three moments, so several rows change in one block.
void add_random(Case& c, Rng& rng, bool moving) {
  const double moments[] = {rng.unit(), rng.unit(), rng.unit()};
  for (int k = 4 + rng.pick(37); k > 0; --k) {
    const ParamInfo& r = horde::manifest_param(std::size_t(rng.pick(int(horde::manifest_size()))));
    const double v = rng.pick(2) ? double(rng.pick(2)) : rng.unit(), when = moving && rng.pick(2) ? moments[rng.pick(3)] : -1;
    if (!r.reserved) c.settings.push_back({&r, v, when});
  }
}

// The settings a failure needs: halves, then smaller pieces, are taken away while the same judge still fails.
std::string minimised(Case c, int judge, bool& blade) {
  Case brief = c;
  brief.hold = std::min(c.hold, 0.5);   // a 12 s hold is rendered again and again below; most faults don't need it
  if (!render(brief, kNone).why[judge].empty()) c = brief;
  for (std::size_t piece = c.settings.size(); piece > 0; piece /= 2)
    for (std::size_t i = 0; i < c.settings.size();) {
      Case less = c;
      const auto from = less.settings.begin() + std::ptrdiff_t(i);
      less.settings.erase(from, from + std::ptrdiff_t(std::min(piece, c.settings.size() - i)));
      if (render(less, kNone).why[judge].empty()) i += piece;
      else c = less;
    }
  std::string s = text(" [%.0f Hz, %d notes, %.2f s, volume %.3f, seed %u; needs", c.rate, c.notes, c.hold, c.volume, c.seed);
  for (const auto& x : c.settings) s += text(x.at < 0 ? " %s=%.17g" : " %s=%.17g@%.4f", x.row->key, x.v, x.at), blade |= std::strstr(x.row->key, ".blade") != nullptr;
  return s + (blade ? "] BLADE ROWS" : "] no blade row");
}
// Renders one case, adds what its judges say to the outcome, and returns the render.
Render judged(Outcome& o, const Case& c, Fault fault) {
  Render r = render(c, fault);
  if (c.host && render(c, fault, c.host).bits != r.bits)
    r.why[kHost] = text("other bits from a host that rounds %s", c.host == 1 ? "up" : c.host == 2 ? "down" : "toward zero");
  ++o.cases;
  o.hosts += c.host > 0;
  o.quiet += r.peak <= kSounding;
  if (r.bound > 0) o.nearest = std::max(o.nearest, r.peak / r.bound);
  for (int j = 0; j < kJudges; ++j) {
    if (r.why[j].empty()) continue;
    bool blade = false;
    const std::string needs = fault == kNone && j != kHost ? minimised(c, j, blade) : "";
    o.blade_failures += blade;
    o.failures.push_back({j, c.name + ": " + r.why[j] + needs});
  }
  return r;
}

// One row: its two ends in the same patch, rate, notes and blocks must give different sound, in one of kContexts seeded
// patches; then, in that patch, every option of a stepped row, and a sweep through the row's range under the held notes.
Outcome row_piece(const ParamInfo& r, int n, std::uint32_t seed, Fault fault) {
  Outcome o;
  o.rows = 1;
  const std::string key = r.key, osc = key.substr(0, 4), blade = key.substr(0, key.find('.', 5));
  std::string needs;
  for (const auto& x : kSelectors)
    if (std::strstr(r.key, x.rows)) needs += std::string(x.needs) + " ";
  o.selected = !needs.empty();
  for (std::size_t i; (i = needs.find_first_of("@%")) != std::string::npos;) needs.replace(i, 1, needs[i] == '@' ? osc : blade);
  const auto context = [&](int turn) {
    Rng rng{seed + std::uint32_t(n * kContexts + turn)};
    Case c;
    c.rate = kRates[(n + turn) % 3], c.notes = 1 + (n + turn) % 4, c.seed = rng.next(), c.settings = all_on(n + turn);
    if (turn > 0) add_random(c, rng, false);
    char name[64];
    double v;
    int used;
    for (const char* at = needs.c_str(); std::sscanf(at, " %63[^=]=%lf%n", name, &v, &used) == 2; at += used) c.settings.push_back({row(name), v, -1});
    std::erase_if(c.settings, [&](const Setting& x) { return x.row == &r; });
    return c;
  };
  const auto with = [&](Case c, const std::string& what, double v) {
    c.name = key + what;
    c.settings.push_back({&r, v, -1});
    return judged(o, c, fault);
  };
  int turn = 0;
  bool heard = false, compared = false;
  for (; !heard && turn < kContexts; ++turn) {
    const Render low = with(context(turn), " at its minimum", 0), high = with(context(turn), " at its maximum", 1);
    const Render far = circular(r) ? with(context(turn), " at its middle", 0.5) : high;
    // Only renders with nothing against them are compared: a faulty one proves nothing, and is red already.
    const auto clean = [](const Render& x) { return std::all_of(x.why, x.why + kJudges, [](const auto& w) { return w.empty(); }); };
    if (!clean(low) || !clean(far)) continue;
    compared = true;
    heard = low.bits != far.bits;
  }
  if (compared && !heard) o.failures.push_back({kCoverage, text("%s: its two ends give the same sound in %d patches", r.key, kContexts)});
  o.faulty = !compared;   // red already, by the judge that spoke; counted so that no line calls the row heard
  o.retried = heard ? turn - 1 : 0;
  Case c = context(heard ? turn - 1 : 0);
  if (r.steps <= 16)
    for (std::uint32_t k = 1; k + 1 < r.steps; ++k) with(c, text(" at option %u", k), double(k) / (r.steps - 1));
  for (int k = 0; k <= 16; ++k) c.settings.push_back({&r, k / 16.0, k ? 0.05 * k : -1});
  c.name = key + " swept";
  judged(o, c, fault);
  return o;
}
void add_rows(std::vector<Piece>& p, const std::string& prefix, std::uint32_t seed) {
  int n = 0;
  for (std::size_t i = 0; i < horde::manifest_size(); ++i) {
    const ParamInfo& r = horde::manifest_param(i);
    if (!r.reserved && std::string(r.key).rfind(prefix, 0) == 0) p.push_back([&r, n, seed](Fault f) { return row_piece(r, n, seed, f); }), ++n;
  }
}
void add_case(std::vector<Piece>& p, const Case& c) {
  p.push_back([c](Fault f) { Outcome o; judged(o, c, f); return o; });
}
void add_sounding(std::vector<Piece>& p) {   // each source alone, at each rate
  const char* const on[] = {"osc1.on", "osc2.on", "sub.on", "noise.on"};
  for (int n = 0; n < 12; ++n) {
    Case c;
    c.name = text("control patch, %s alone", on[n / 3]);
    c.rate = kRates[n % 3], c.hold = 0.5, c.must_sound = true, c.host = n % 4 == 0 ? 1 + n / 4 : 0, c.seed = std::uint32_t(n + 1);
    for (int s = 0; s < 4; ++s) c.settings.push_back({row(on[s]), double(s == n / 3), -1});
    add_case(p, c);
  }
}
void add_stacks(std::vector<Piece>& p, const char* name, int count, double hold, std::uint32_t seed) {
  for (int n = 0; n < count; ++n) {
    Rng rng{seed + std::uint32_t(n)};
    Case c;
    c.name = text("%s %d", name, n);
    c.rate = kRates[n % 3], c.hold = hold, c.notes = 1 + rng.pick(4), c.volume = rng.pick(2) ? 4 * rng.unit() : 1;
    c.host = n % 8 == 0 ? 1 + n / 8 % 3 : 0, c.settings = all_on(rng.pick(7));
    add_random(c, rng, n % 2);
    c.seed = rng.next();
    add_case(p, c);
  }
}

Outcome run(const std::vector<Piece>& pieces, Fault fault) {
  std::vector<Outcome> each(pieces.size());
  std::atomic<std::size_t> next{0};
  std::vector<std::thread> threads;
  for (int i = 0; i < kThreads; ++i) threads.emplace_back([&] { for (std::size_t k; (k = next++) < pieces.size();) each[k] = pieces[k](fault); });
  for (auto& t : threads) t.join();
  Outcome all;
  for (const Outcome& o : each) {
    all.cases += o.cases, all.blade_failures += o.blade_failures, all.quiet += o.quiet, all.hosts += o.hosts, all.rows += o.rows, all.selected += o.selected, all.faulty += o.faulty;
    all.retried = std::max(all.retried, o.retried), all.nearest = std::max(all.nearest, o.nearest);
    all.failures.insert(all.failures.end(), o.failures.begin(), o.failures.end());
  }
  return all;
}
}  // namespace

int main(int argc, char** argv) {
  const std::uint32_t seed = argc > 1 ? std::uint32_t(std::strtoul(argv[1], nullptr, 10)) : 7610u;
  std::setvbuf(stdout, nullptr, _IOLBF, 0);
  bool green = true;

  // The same judges on a few cases: clean, then once per fault. The fault's own judge must fire, and no other.
  std::vector<Piece> brief, small;
  add_rows(brief, kPlantRow, seed);
  add_sounding(brief);
  small = brief;
  small.insert(small.begin(), [](Fault f) { Outcome o; judged(o, {.name = "12 s hold, default patch", .hold = 12, .settings = {}}, f); return o; });
  const struct { const char* name; Fault fault; int judge, also = -1; bool brief = false; } kPlants[] = {
      {"control: no fault", kNone, -1}, {"control: a rise ending 1 % under the bound", kJustUnder, -1},
      {"a runaway ending 1 % over the bound", kRunaway, kBound}, {"growth of 4 dB/s, over the bound only on the long hold", kSlowGrowth, kBound},
      {"a level doubling every 40 ms, on the short holds alone", kDoubling, kBound, -1, true},
      {"a runaway in the right channel at one end of one row", kCorner, kBound},
      {"a non-finite sample counted, clean samples", kCounter, kFinite}, {"the non-finite latch alone", kLatch, kFinite}, {"a non-finite voice reset alone", kResets, kFinite},
      {"deaf to note-offs", kDeafToNoteOff, kSilence}, {"1e-20 left behind silent()", kFaintTail, kSilence},
      {"sub.bumpAmount never reaches the engine", kDropsRow, kCoverage}, {"sub.bumpAmount reads back and is never heard", kHidesRow, kCoverage},
      {"a silent engine", kDead, kSounds, kCoverage}, {"the flush-to-zero switch removed", kNoSwitch, kHost}};
  for (const auto& p : kPlants) {
    const Outcome o = run(p.brief ? brief : small, p.fault);
    int failed[kJudges] = {};
    std::string fired, first;
    for (const auto& [judge, why] : o.failures) if (!failed[judge]++ && judge == p.judge) first = " -- " + why;
    bool ok = p.judge < 0 || failed[p.judge] > 0;
    for (int j = 0; j < kJudges; ++j) if (failed[j]) fired += text(" %s x%d", kJudgeName[j], failed[j]), ok &= j == p.judge || j == p.also;
    green &= ok;
    std::printf("plant %s: %s%s%s\n", p.name, !ok ? "WRONG" : p.judge < 0 ? "GREEN" : "FIRED", fired.c_str(), first.c_str());
  }

  constexpr int kStacks = 300;
  std::vector<Piece> full;
  add_stacks(full, "long hold", 3, 12, seed + 200000);   // one at each rate; first, so the others fill the threads beside them
  add_rows(full, "", seed);
  add_sounding(full);
  add_stacks(full, "stack", kStacks, 0.5, seed + 100000);
  const Outcome o = run(full, kNone);
  int unheard = 0;
  for (const auto& [judge, why] : o.failures) std::printf("FAIL %s: %s\n", kJudgeName[judge], why.c_str()), unheard += judge == kCoverage;
  green &= o.failures.empty() && o.rows > 0;
  std::printf("coverage: %d of the %d rows that are not reserved sound different at their two ends (%zu in the manifest; %d had no clean pair to compare); %d with a selector set; the hardest took %d patches\n", o.rows - unheard - o.faulty, o.rows, horde::manifest_size(), o.faulty, o.selected, o.retried + 1);
  std::printf("release: %.2f s at its own time, then every envelope time above %.2f s capped to it; silent within %.2f s of the notes' end\n", kOwnRelease, kCap, kDeadline);
  std::printf("nearest the bound: %.1f %% of it; %d cases peaked at or under -60 dBFS (settings that mute; judged like the rest)\n", 100 * o.nearest, o.quiet);
  std::printf("engine2_fuzz: %s (%d cases: %d on single rows, 12 one source alone, %d stacks, 3 holds of 12 s; %d again from another host; seed %u; %zu failures, %d of them needing blade rows)\n",
              green ? "GREEN" : "RED", o.cases, o.cases - kStacks - 15, kStacks, o.hosts, seed, o.failures.size(), o.blade_failures);
  return green ? 0 : 1;
}
