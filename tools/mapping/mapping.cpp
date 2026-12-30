// horde's mapping core. The rules, the wiring plan and the saved fields are in mapping.h.
#include "mapping/mapping.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <type_traits>

namespace mapping {
namespace {

// An LFO moving further than this in one tick has jumped: a 40 Hz sine's steepest tick is 0.09
constexpr double kSteepest = 0.12;
constexpr double kTau = 6.283185307179586476925286766559;
static_assert(std::is_trivially_copyable_v<Routes>);   // set_routes copies it on the audio thread

// ---- MS-5's streams: draw k of a purpose is mulberry32 at h + (k + 1) x 0x6D2B79F5, read by index -------------------------
std::uint32_t fnv(const char* s, std::uint32_t h = 0x811C9DC5u) {
  for (; *s; ++s) h = (h ^ std::uint8_t(*s)) * 0x01000193u;
  return h;
}
std::uint32_t fnv_word(std::uint32_t word, std::uint32_t h) {
  for (int i = 0; i < 4; ++i) h = (h ^ ((word >> (8 * i)) & 255)) * 0x01000193u;
  return h;
}
std::uint32_t fnv_number(std::uint32_t n, std::uint32_t h) {   // its decimal digits; snprintf takes the locale's lock
  if (n > 9) h = fnv_number(n / 10, h);
  return (h ^ ('0' + n % 10)) * 0x01000193u;
}
std::uint32_t lfo_purpose(int lfo, const char* rest) { return fnv(rest, fnv_number(std::uint32_t(lfo + 1), fnv("mod/lfo"))); }
double draw(std::uint32_t h, std::uint32_t k) {
  const std::uint32_t a = h + (k + 1) * 0x6D2B79F5u;
  std::uint32_t t = (a ^ (a >> 15)) * (a | 1);
  t = (t + (t ^ (t >> 7)) * (t | 61)) ^ t;
  return double(t ^ (t >> 14)) / 4294967296.0;
}
void gumbel(std::uint32_t h, double g[kCorners]) {   // MO-6
  for (int c = 0; c < kCorners; ++c) g[c] = -std::log(-std::log(std::clamp(draw(h, std::uint32_t(c)), 1e-9, 1 - 1e-9)));
}

// C.12: y(0) = 0, y(1) = 1, bent by u
double bent(double tau, double u) {
  const double c = 4 * u;
  return std::abs(c) < 1e-9 ? tau : std::expm1(-c * tau) / std::expm1(-c);
}
double travelled(double y0, double r, double seconds, double time) {   // LF-11's Time, the lab's SLEW
  constexpr double bend = 1.1512925464970229;   // ln(100) / 4: 99 % of the way before the last step
  return seconds >= time ? r : y0 + (r - y0) * bent(seconds / time, bend);
}

double curved(Curve c, double s) { return c == Curve::Linear ? s : c == Curve::Exponential ? s * s : 1 - (1 - s) * (1 - s); }
double shaped(Polarity p, Curve c, double s) {   // MS-14, MS-15 at depth 1
  if (p == Polarity::Bipolar) {
    const double y = 2 * s - 1;
    return y < 0 ? -curved(c, -y) : curved(c, y);
  }
  return p == Polarity::Inverse ? -curved(c, s) : curved(c, s);
}

// RC-7.4's fixed table, in quarter notes; a bar's rows follow the time signature
constexpr const char* kDivisions =
    "1/32,1/16T,1/32D,1/16,1/8T,1/16D,1/8,1/4T,1/8D,1/4,1/2T,1/4D,1/2,1 bar T,1/2D,1 bar,2 bars T,1 bar D,2 bars,4 bars T,2 bars D,4 bars";
double division_quarters(int i, const Transport& t) {
  static constexpr double len[22] = {1. / 8, 1. / 6, 3. / 16, 1. / 4, 1. / 3, 3. / 8, 1. / 2, 2. / 3, 3. / 4, 1, 4. / 3,
                                     3. / 2, 2, 2. / 3, 3, 1, 4. / 3, 3. / 2, 2, 8. / 3, 3, 4};
  const bool bars = i == 13 || i > 14;
  return bars ? len[i] * 4 * t.num / t.den : len[i];
}

constexpr Row kLfoRow[kLfoParams] = {
    {"voice", "Voice", 0, 1, 0, true, false, "", "Global,Per note", false, false},
    {"kind", "Kind", 0, 2, 0, true, false, "", "Drawn,S&H,Random", false, false},
    {"smooth", "Smoothing", 0, 2, 0, true, false, "", "Linear,Cosine,Cubic", false, false},
    {"travel", "Travel", 0, 3, 1, true, false, "", "None,Time,Rate,Spring", false, false},
    {"travelTime", "Travel time", 0.001, 4, 0.08, false, true, "s", "", false, true},
    {"travelRate", "Travel rate", 0.05, 50, 2, false, true, "/s", "", false, true},
    {"springHz", "Tension", 0.2, 12, 3, false, true, "Hz", "", false, true},
    {"springZeta", "Damping", 0.02, 1.5, 0.35, false, false, "", "", false, true},
    {"strike", "Strike", 0, 2, 0, true, false, "", "Next draw,Keep held value,Rewind", false, false},
    {"rate", "Rate", 0.02, 40, 1, false, true, "Hz", "", true, true},
    {"sync", "Sync", 0, 1, 0, true, false, "", "Off,On", true, false},
    {"division", "Division", 0, 21, 9, true, false, "", kDivisions, true, false},
    {"triplet", "Triplets", 0, 1, 0, true, false, "", "Off,On", true, false},
    {"dotted", "Dotted", 0, 1, 0, true, false, "", "Off,On", true, false},
    {"retrig", "Retrigger", 0, 1, 0, true, false, "", "Off,On", true, false},
    {"phase", "Start phase", 0, 360, 0, false, false, "deg", "", false, true},
    {"envMode", "Envelope mode", 0, 1, 0, true, false, "", "Off,On", false, false},
};
// An LFO's continuous rows, in Live's order
enum { kMTime, kMRate, kMOmega, kMZeta, kMHz, kMPhase };
constexpr int kMovedParam[6] = {kTravelTime, kTravelRate, kSpringHz, kSpringZeta, kRate, kPhase};

struct Names {   // the rows with their whole keys, built once
  char key[kParams][24], label[kParams][24];
  Row row[kParams];
  Names() {
    for (int i = 0; i < kParams; ++i) {
      if (i < kLfos * kLfoParams) {
        row[i] = kLfoRow[i % kLfoParams];
        std::snprintf(key[i], sizeof key[i], "lfo%d.%s", i / kLfoParams + 1, row[i].key);
        std::snprintf(label[i], sizeof label[i], "LFO %d %s", i / kLfoParams + 1, row[i].label);
      } else {
        row[i] = {"", "", 0, 1, 0, false, false, "", "", true, false};
        std::snprintf(key[i], sizeof key[i], "macro%d", i - kLfos * kLfoParams + 1);
        std::snprintf(label[i], sizeof label[i], "Macro %d", i - kLfos * kLfoParams + 1);
      }
      row[i].key = key[i];
      row[i].label = label[i];
    }
  }
};

double pick_score(double w, double temperature) { return w > 1e-9 ? std::log(w) / std::max(0.02, temperature) : -1e12; }

}  // namespace

const Row& row(int param) {
  static const Names names;
  return names.row[std::clamp(param, 0, kParams - 1)];
}
double to_v(const Row& r, double x) {
  x = std::clamp(x, r.lo, r.hi);
  return r.log ? std::log(x / r.lo) / std::log(r.hi / r.lo) : (x - r.lo) / (r.hi - r.lo);
}
double from_v(const Row& r, double v) {
  if (r.stepped) return r.lo + std::round(v * (r.hi - r.lo));
  return r.log ? r.lo * std::pow(r.hi / r.lo, v) : r.lo + (r.hi - r.lo) * v;
}

const SourceRow& source_row(int source) {
  static constexpr SourceRow rows[kSources] = {
      {"env1", "ENV 1", true, false}, {"env2", "ENV 2", true, false}, {"env3", "ENV 3", true, false}, {"env4", "ENV 4", true, false},
      {"vel", "Velocity", true, false}, {"key", "Key", true, false}, {"pressure", "Channel pressure", true, false},
      {"mpe.pressure", "MPE pressure", true, false}, {"mpe.slide", "MPE slide", true, false}, {"mpe.bend", "MPE bend", true, true},
      {"mpe.lift", "MPE lift", true, false}, {"random", "Random per note", true, true},
      {"lfo1", "LFO 1", false, true}, {"lfo2", "LFO 2", false, true}, {"lfo3", "LFO 3", false, true}, {"lfo4", "LFO 4", false, true},
      {"wheel", "Mod wheel", false, false}, {"bend", "Pitch bend", false, true},
      {"macro1", "Macro 1", false, false}, {"macro2", "Macro 2", false, false}, {"macro3", "Macro 3", false, false},
      {"macro4", "Macro 4", false, false}, {"macro5", "Macro 5", false, false}, {"macro6", "Macro 6", false, false},
      {"macro7", "Macro 7", false, false}, {"macro8", "Macro 8", false, false}};
  return rows[std::clamp(source, 0, int(kSources) - 1)];
}

Shape sine_shape() {
  static constexpr double at[5][3] = {{0, 0, .5}, {.25, 1, -.5}, {.5, 0, .5}, {.75, -1, -.5}, {1, 0, 0}};
  Shape s;
  s.n = 5;
  for (int i = 0; i < 5; ++i) {
    s.p[i].id = std::uint32_t(i);
    for (int c = 0; c < kCorners; ++c) s.p[i].t[c] = at[i][0], s.p[i].y[c] = at[i][1], s.p[i].u[c] = at[i][2];
  }
  return s;
}

// ---- targets and the table ------------------------------------------------------------------------------------------------
namespace {
Target make_target(Kind kind, std::uint32_t id, const char* key, int group) {
  Target t;
  t.kind = kind, t.id = id, t.group = std::int8_t(group);
  std::snprintf(t.key, sizeof t.key, "%s", key ? key : "");
  return t;
}
}  // namespace
Target engine_target(std::uint32_t id, const char* key) {
  static constexpr const char* of[4][2] = {{"osc1.", "mix.osc1"}, {"osc2.", "mix.osc2"}, {"sub.", "mix.sub"}, {"noise.", "mix.noise"}};
  int group = -1;
  for (int i = 0; key && i < 4; ++i)
    if (!std::strncmp(key, of[i][0], std::strlen(of[i][0])) || !std::strcmp(key, of[i][1])) group = i;
  return make_target(Kind::Engine, id, key, group);
}
Target fx_target(std::uint32_t host_id, const char* key, int slot) { return make_target(Kind::Fx, host_id, key, 4 + slot); }
Target lfo_target(int lfo, int param) {
  const int i = std::clamp(lfo, 0, kLfos - 1) * kLfoParams + std::clamp(param, 0, kLfoParams - 1);
  return make_target(Kind::Lfo, std::uint32_t(i), row(i).key, -1);
}
Target depth_target(std::uint32_t uid) { return make_target(Kind::Depth, uid, "depth", -1); }

const char* refusal_text(Refusal r) {
  switch (r) {
    case Refusal::None: return "";
    case Refusal::Full: return "64 routes is the most a patch holds: remove one first";
    case Refusal::Exists: return "this source already moves this target";
    case Refusal::MorphPosition: return "nothing modulates the morph position";
    case Refusal::BadSource: return "not a source";
    case Refusal::BadTarget: return "this can't be modulated: it is stepped, or not a target";
    case Refusal::NestedDepth: return "a route that moves a depth can't have its own depth moved";
    case Refusal::SecondControl: return "one Control route per target";
    case Refusal::BadValue: return "not a number";
    case Refusal::NoRoute: return "no such route";
  }
  return "";
}

const Route* Routes::find(std::uint32_t uid) const {
  for (int i = 0; i < n_; ++i)
    if (r_[i].uid == uid) return &r_[i];
  return nullptr;
}

Refusal Routes::add(int source, const Target& t, unsigned corners, std::uint32_t* uid) {
  corners &= 15;
  if (source < 0 || source >= kSources) return Refusal::BadSource;
  if (!std::strncmp(t.key, "morph.", 6)) return Refusal::MorphPosition;   // ADR-425 R2
  if (t.kind == Kind::Lfo && (t.id >= std::uint32_t(kLfos * kLfoParams) || !row(int(t.id)).target)) return Refusal::BadTarget;
  if (t.kind == Kind::Depth) {
    const Route* onto = find(t.id);
    if (!onto) return Refusal::BadTarget;
    if (onto->target.kind == Kind::Depth) return Refusal::NestedDepth;
  }
  Route* r = nullptr;
  for (int i = 0; i < n_; ++i)
    if (r_[i].source == source && r_[i].target.kind == t.kind && r_[i].target.id == t.id) r = &r_[i];
  if (r) {
    bool gained = false;
    for (int c = 0; c < kCorners; ++c)
      if ((corners >> c & 1) && !r->corner[c].on) gained = true;
    if (uid) *uid = r->uid;
    if (!gained) return Refusal::Exists;
  } else {
    if (n_ == kRoutes) return Refusal::Full;
    r = &r_[n_++];
    *r = Route{};
    r->uid = next_++;
    r->source = std::uint8_t(source);
    r->target = t;
  }
  for (int c = 0; c < kCorners; ++c)
    if ((corners >> c & 1) && !r->corner[c].on) {
      r->corner[c] = Instance{};
      r->corner[c].on = true;
      r->corner[c].polarity = source_row(source).bipolar ? Polarity::Bipolar : Polarity::Unipolar;
    }
  if (uid) *uid = r->uid;
  return Refusal::None;
}

Refusal Routes::set(std::uint32_t uid, int corner, const Instance& in) {
  Route* r = const_cast<Route*>(find(uid));
  if (!r || corner >= kCorners) return Refusal::NoRoute;
  if (!std::isfinite(in.depth) || !std::isfinite(in.lo) || !std::isfinite(in.hi)) return Refusal::BadValue;
  if (in.on && in.polarity == Polarity::Control) {
    if (r->target.kind == Kind::Depth) return Refusal::NestedDepth;   // MS-17: a depth wire adds, never replaces
    for (int i = 0; i < n_; ++i)
      for (int c = 0; c < kCorners; ++c)
        if (&r_[i] != r && (corner < 0 || c == corner) && r_[i].target.kind == r->target.kind && r_[i].target.id == r->target.id &&
            r_[i].corner[c].on && r_[i].corner[c].polarity == Polarity::Control)
          return Refusal::SecondControl;
  }
  for (int c = 0; c < kCorners; ++c)
    if (corner < 0 || c == corner) {
      r->corner[c] = in;
      r->corner[c].depth = std::clamp(in.depth, 0.0, 1.0);
      r->corner[c].lo = std::clamp(in.lo, 0.0, 1.0);
      r->corner[c].hi = std::clamp(in.hi, 0.0, 1.0);
    }
  return Refusal::None;
}

Refusal Routes::remove(std::uint32_t uid, int corner) {
  Route* r = const_cast<Route*>(find(uid));
  if (!r || corner >= kCorners) return Refusal::NoRoute;
  if (corner >= 0) {
    r->corner[corner].on = false;
    for (const Instance& i : r->corner)
      if (i.on) return Refusal::None;
  }
  int kept = 0;
  for (int i = 0; i < n_; ++i)
    if (r_[i].uid != uid && !(r_[i].target.kind == Kind::Depth && r_[i].target.id == uid)) r_[kept++] = r_[i];
  n_ = kept;
  return Refusal::None;
}

// ---- the morph --------------------------------------------------------------------------------------------------------------
void corner_weights(double x, double y, double w[kCorners]) {
  x = std::clamp(x, 0.0, 1.0), y = std::clamp(y, 0.0, 1.0);
  w[0] = (1 - x) * (1 - y), w[1] = x * (1 - y), w[2] = (1 - x) * y, w[3] = x * y;
}
namespace {
int best(const double lam[kCorners], const double g[kCorners], const double shared[kCorners], double h, unsigned corners, int held, double band) {
  double s[kCorners];
  int top = 0;
  for (int c = 0; c < kCorners; ++c) {
    s[c] = (corners >> c & 1 ? lam[c] : -1e12) + (1 - h) * g[c] + h * shared[c];
    if (s[c] > s[top]) top = c;
  }
  return held >= 0 && !(s[top] > s[held] + band) ? held : top;   // MO-8
}
}  // namespace
int quantum_pick(const char* key, const Morph& m, unsigned corners) {
  double lam[kCorners], g[kCorners], shared[kCorners];
  gumbel(fnv_word(m.seed, fnv(key, fnv("morph/key/"))), g);
  gumbel(fnv_word(m.seed, fnv("morph/shared")), shared);
  for (int c = 0; c < kCorners; ++c) lam[c] = pick_score(m.w[c], m.temperature);
  return best(lam, g, shared, m.cohesion, corners, -1, 0);
}

void Mapping::Smooth::step(double p, double h) {
  if (e1 == 0 && e2 == 0) return;
  e2 = p * (e2 + h * e1);
  e1 *= p;
  if (std::abs(e1) < 1e-6 && std::abs(e2) < 1e-6) e1 = e2 = 0;
}

void Mapping::retarget(Mix& m, bool structural, bool snap) {
  unsigned in = m.group >= 0 ? on_[m.group] & 15 : 15;
  double total = 0;
  for (int c = 0; c < kCorners; ++c)
    if (in >> c & 1) total += morph_.w[c];
  if (!(total > 1e-9)) in = 15, total = 1;
  if (!morph_.on) {
    for (int c = 0; c < kCorners; ++c) m.t[c] = c == morph_.audible;
    m.held = morph_.audible;
  } else if (structural || morph_.law == MorphLaw::Quantum) {
    if (!m.drawn || m.seed != morph_.seed) {
      gumbel(fnv_word(morph_.seed, m.purpose), m.g);
      m.seed = morph_.seed, m.drawn = true;
    }
    m.held = best(log_w_, m.g, shared_draw_, morph_.cohesion, in, structural && !snap ? m.held : -1, std::log(0.55 / 0.45) / std::max(0.02, morph_.temperature));
    for (int c = 0; c < kCorners; ++c) m.t[c] = c == m.held;
  } else {
    for (int c = 0; c < kCorners; ++c) m.t[c] = (in >> c & 1) ? morph_.w[c] / total : 0;
  }
  if (snap || structural) std::copy(m.t, m.t + kCorners, m.k);
}

bool Mapping::glide(Mix& m) const {
  if (std::equal(m.k, m.k + kCorners, m.t)) return false;
  const double a = morph_.glide > 0 ? -std::expm1(-double(ci_) / (rate_ * morph_.glide)) : 1;
  bool there = true;
  for (int c = 0; c < kCorners; ++c) {
    m.k[c] += (m.t[c] - m.k[c]) * a;
    there &= std::abs(m.t[c] - m.k[c]) < 1e-6;
  }
  if (there) std::copy(m.t, m.t + kCorners, m.k);
  return true;
}

void Mapping::retarget_lfo(Lfo& l, bool snap) {
  for (int p = 0; p < kLfoParams; ++p) retarget(l.mix[p], kLfoRow[p].stepped, snap);
  for (int i = 0; i < l.shape.n; ++i) retarget(l.point[i], false, snap);
}

void Mapping::step_morph(bool snap) {
  if (morphed_ || snap) {
    for (int c = 0; c < kCorners; ++c) log_w_[c] = pick_score(morph_.w[c], morph_.temperature);
    gumbel(fnv_word(morph_.seed, fnv("morph/shared")), shared_draw_);
    for (Slot& s : slot_)
      if (s.live) retarget(s.mix, false, snap);
    for (Lfo& l : lfo_)
      if (l.used) retarget_lfo(l, snap);
    morphed_ = false;
    gliding_ = resolve_ = true;
    collect_terms();
  }
  if (!gliding_) return;
  bool slots = false, lfos = false;
  for (Slot& s : slot_)
    if (s.live) slots |= glide(s.mix);
  for (Lfo& l : lfo_)
    if (l.used) {
      for (int p = 0; p < kLfoParams; ++p)
        if (!kLfoRow[p].stepped) lfos |= glide(l.mix[p]);
      for (int i = 0; i < l.shape.n; ++i) lfos |= glide(l.point[i]);
    }
  if (slots) collect_terms();
  resolve_ |= lfos;
  gliding_ = slots || lfos;
}

// ---- the LFOs ----------------------------------------------------------------------------------------------------------------
void Mapping::resolve_shape(Lfo& l) {
  std::uint32_t id[kPoints];
  for (int i = 0; i < l.shape.n; ++i) {
    const Shape::Point& p = l.shape.p[i];
    double t = 0, y = 0, u = 0;
    for (int c = 0; c < kCorners; ++c) t += l.point[i].k[c] * p.t[c], y += l.point[i].k[c] * p.y[c], u += l.point[i].k[c] * p.u[c];
    int j = i;   // by time, then id, so the list never runs backward (LF-8)
    for (; j > 0 && (l.t[j - 1] > t || (l.t[j - 1] == t && id[j - 1] > p.id)); --j) l.t[j] = l.t[j - 1], l.y[j] = l.y[j - 1], l.c[j] = l.c[j - 1], id[j] = id[j - 1];
    l.t[j] = t, l.y[j] = y, l.c[j] = 4 * u, id[j] = p.id;
  }
  for (int i = 0; i < l.shape.n; ++i) l.den[i] = std::abs(l.c[i]) < 1e-9 ? 0 : 1 / std::expm1(-l.c[i]);
}

double Mapping::shape_at(const Lfo& l, double x) const {
  const int n = l.shape.n;
  if (n == 0) return 0;
  int i = 0;
  while (i + 1 < n && l.t[i + 1] <= x) ++i;
  if (i + 1 == n || x <= l.t[i]) return l.y[i];
  const double tau = (x - l.t[i]) / (l.t[i + 1] - l.t[i]);
  return l.y[i] + (l.y[i + 1] - l.y[i]) * (l.den[i] == 0 ? tau : std::expm1(-l.c[i] * tau) * l.den[i]);
}

void Mapping::resolve_lfos(std::uint64_t at) {
  resolve_ = false;
  for (int n = 0; n < kLfos; ++n) {
    Lfo& l = lfo_[n];
    if (!l.used) continue;
    auto option = [&](int p) { return int(from_v(kLfoRow[p], l.v[p][l.mix[p].held])); };
    const bool voices = option(kVoice), sync = option(kSync), env = option(kEnvMode), struck = option(kRetrig) || env;
    const int kind = option(kShape), smooth = option(kSmooth), travel = option(kTravel);
    const double length = division_quarters(option(kDivision), transport_);
    if (!l.fresh && (voices != l.per_note || sync != l.sync || env != l.env || struck != l.struck || kind != l.kind || smooth != l.smooth || travel != l.travel || length != l.length))
      edit_ = true;   // a flip: the targets go on from where they are heard (LF-8's crossing, for every row)
    const bool turned = voices != l.per_note;
    l.per_note = voices, l.sync = sync, l.env = env, l.struck = struck, l.kind = kind, l.smooth = smooth, l.travel = travel, l.length = length;
    l.strike = option(kStrike);
    for (int i = 0; i < kMoved; ++i) {
      const int p = kMovedParam[i];
      l.base[i] = 0;
      for (int c = 0; c < kCorners; ++c) l.base[i] += l.mix[p].k[c] * l.v[p][c];
      l.rest.at[i] = from_v(kLfoRow[p], l.base[i]);
    }
    l.rest.at[kMPhase] /= 360;
    resolve_shape(l);
    if (turned)
      for (Body& b : bodies_) b.run[n].started = false;
    if (l.fresh || turned) begin_shared(n, at);
    l.fresh = false;
    if (turned) collect_terms();   // its routes change between one value and one per voice
  }
}

Mapping::Live Mapping::live(const Lfo& l, const Body* b) const {
  Live out = l.rest;
  for (int i = 0; i < kMoved; ++i) {
    const int k = l.slot[i];
    if (k < 0) continue;
    const double add = slot_[k].per_voice ? (b ? b->add[k] : 0) : slot_[k].add, keep = slot_[k].per_voice ? (b ? b->keep[k] : 1) : slot_[k].keep;
    if (add == 0 && keep == 1) continue;
    out.at[i] = from_v(kLfoRow[kMovedParam[i]], std::clamp(keep * l.base[i] + add, 0.0, 1.0));
    if (i == kMPhase) out.at[i] /= 360;
  }
  return out;
}

double Mapping::phase(const Lfo& l, const Run& r, const Live& v, std::uint64_t at) const {   // LF-4
  return on_song(l) ? song(at) / l.length + v.at[kMPhase] : r.p0 + r.inc * double(at - r.n0);
}
void Mapping::place(const Lfo& l, const Run& r, double p, std::int64_t& k, double& x) const {
  const double f = std::floor(p);
  k = std::int64_t(f), x = p - f;
  if (l.env && k > r.last) k = r.last, x = 1;   // LF-13: one cycle, then its last value
}
double Mapping::raw(const Lfo& l, const Run& r, std::int64_t k, double x) const {
  if (l.kind == 0) return shape_at(l, x);
  // A shared synced LFO's draws are the song's: the same bar meets the same draw (LF-12)
  const std::uint32_t d = (on_song(l) && !l.per_note ? 0 : r.base) + std::uint32_t(k);
  auto y = [&](std::uint32_t i) { return 2 * draw(r.hash, d + i) - 1; };
  const double y0 = y(0);
  if (l.kind == 1) return y0;
  const double y1 = y(1);
  if (l.smooth == 0) return y0 + (y1 - y0) * x;
  if (l.smooth == 1) return y0 + (y1 - y0) * (1 - std::cos(kTau / 2 * x)) / 2;
  const double ym = y(std::uint32_t(-1)), y2 = y(2);
  return std::clamp(y0 + 0.5 * x * (y1 - ym + x * (2 * ym - 5 * y0 + 4 * y1 - y2 + x * (3 * (y0 - y1) + y2 - ym))), -1.0, 1.0);
}

// A change of rate, tempo or mode carries on from the phase it finds, never jumps it. The song's position does not need it.
void Mapping::anchor(const Lfo& l, Run& r, const Live& v) const {
  const double inc = l.sync ? quarters_ / l.length : v.at[kMHz] / rate_;
  if (!on_song(l) && (inc != r.inc || r.on_song)) r.p0 = r.p, r.n0 = r.at;
  r.inc = inc, r.on_song = on_song(l);
}

void Mapping::begin(const Lfo& l, Run& r, const Live& v, std::uint64_t at, double p, std::uint32_t hash) const {
  r = Run{};
  r.started = true;
  r.hash = hash, r.at = r.n0 = r.cycle_at = at, r.p = r.p0 = p;
  r.last = std::int64_t(std::floor(p));
  r.base = std::uint32_t(-r.last);   // the first cycle reads draw 0
  anchor(l, r, v);
  double x;
  place(l, r, p, r.k, x);
  r.y = r.y0 = raw(l, r, r.k, x);   // no travel into the first value: there is nothing to come from
}
void Mapping::begin_shared(int n, std::uint64_t at) {
  const Live v = live(lfo_[n], nullptr);
  begin(lfo_[n], run_[n], v, at, on_song(lfo_[n]) ? phase(lfo_[n], run_[n], v, at) : v.at[kMPhase], fnv_word(lfo_[n].seed, lfo_purpose(n, "/global")));
}
void Mapping::begin_note(int n, Body& b, std::uint64_t at) const {
  const Lfo& l = lfo_[n];
  const Live v = live(l, &b);
  std::uint32_t h = lfo_purpose(n, l.strike == 2 ? "/global" : "/note");
  if (l.strike != 2) h = fnv_word(std::uint32_t(b.n), h);   // Rewind: every note plays the one riff
  // Unstruck, it starts where an unstruck wave is now, so notes run free and agree in phase (LF-3)
  const double p = l.struck ? v.at[kMPhase] : on_song(l) ? phase(l, b.run[n], v, at) : run_[n].p + run_[n].inc * double(at - run_[n].at);
  begin(l, b.run[n], v, at, p, fnv_word(l.seed, h));
}

void Mapping::advance(const Lfo& l, Run& r, const Live& v, std::uint64_t to) const {
  anchor(l, r, v);
  const double p = phase(l, r, v, to);
  std::int64_t k;
  double x;
  place(l, r, p, k, x);
  if (l.kind == 0 || l.travel == 0) {
    r.y = raw(l, r, k, x);
  } else if (l.travel == 1) {
    // Each cycle's travel starts at the sample the cycle does, wherever in the tick that falls (LF-11)
    std::uint64_t cur = r.at;
    for (int guard = 0; k != r.k && guard < 64; ++guard) {
      std::uint64_t m = cur;
      if (k > r.k && r.inc > 0) {
        m = cur + std::uint64_t(std::clamp(std::ceil((double(r.k + 1) - phase(l, r, v, cur)) / r.inc), 0.0, double(to - cur)));
        while (m < to && std::floor(phase(l, r, v, m)) <= double(r.k)) ++m;
        while (m > cur && std::floor(phase(l, r, v, m - 1)) > double(r.k)) --m;
      }
      r.y0 = travelled(r.y0, raw(l, r, r.k, 1), double(m - r.cycle_at) / rate_, v.at[kMTime]);
      r.cycle_at = cur = m;
      double unused;
      place(l, r, phase(l, r, v, m), r.k, unused);
    }
    r.y = travelled(r.y0, raw(l, r, k, x), double(to - r.cycle_at) / rate_, v.at[kMTime]);
  } else {
    const double dt = 1 / rate_, most = 2 * v.at[kMRate] * dt, w = kTau * v.at[kMOmega];
    for (std::uint64_t n = r.at + 1; n <= to; ++n) {
      std::int64_t kn;
      double xn;
      place(l, r, phase(l, r, v, n), kn, xn);
      const double goal = raw(l, r, kn, xn);
      if (l.travel == 2) {
        r.y += std::clamp(goal - r.y, -most, most);
      } else {
        r.speed += (w * w * (goal - r.y) - 2 * v.at[kMZeta] * w * r.speed) * dt;
        r.y += r.speed * dt;
        if (std::abs(r.y) > 1) r.y = std::clamp(r.y, -1.0, 1.0), r.speed = 0;
      }
    }
  }
  r.p = p, r.k = k, r.at = to;
}

void Mapping::strike(const Lfo& l, Run& r, const Live& v, std::uint64_t at) const {   // LF-3, LF-12
  const std::uint32_t heard = r.base + std::uint32_t(r.k);
  r.p = r.p0 = v.at[kMPhase], r.n0 = r.at = r.cycle_at = at;
  r.last = std::int64_t(std::floor(r.p));
  r.base = (l.strike == 0 ? heard + 1 : l.strike == 1 ? heard : 0) - std::uint32_t(r.last);
  r.y0 = r.y, r.released = false;
  double x;
  place(l, r, r.p, r.k, x);
  if (l.kind == 0 || l.travel == 0) r.y = raw(l, r, r.k, x);
}

double Mapping::level(const Run& r) const {
  if (!r.released) return (r.y + 1) / 2;
  const double t = double(r.at - r.released_at) / (rate_ * release_);
  return t >= 1 ? 0 : r.from * (1 - bent(t, release_curve_));
}

void Mapping::advance_shared(std::uint64_t to) {
  for (int n = 0; n < kLfos; ++n) {
    Lfo& l = lfo_[n];
    if (!l.used || to < run_[n].at) continue;   // at the same sample too: the song may just have moved
    const Live v = live(l, nullptr);
    if (!l.per_note) {
      advance(l, run_[n], v, to);
    } else if (!on_song(l)) {   // only its place, which a free per-note wave starts from
      anchor(l, run_[n], v);
      run_[n].p = phase(l, run_[n], v, to), run_[n].at = to;
    }
  }
}
void Mapping::advance_all(std::uint64_t to) {
  advance_shared(to);
  for (int n = 0; n < kLfos; ++n)
    if (lfo_[n].used && lfo_[n].per_note)
      for (Body& b : bodies_)
        if (b.live && b.run[n].started && to >= b.run[n].at) advance(lfo_[n], b.run[n], live(lfo_[n], &b), to);
}

// ---- the table, compiled ------------------------------------------------------------------------------------------------------
bool Mapping::per_note(int source) const {
  return source >= kLfo1 && source <= kLfo4 ? lfo_[source - kLfo1].per_note : source_row(source).per_note;
}

int Mapping::slot_for(const Target& t) {
  int free = -1, fading = -1;
  for (int k = 0; k < kSlots; ++k) {
    if (slot_[k].live && slot_[k].t.kind == t.kind && slot_[k].t.id == t.id) return k;
    if (!slot_[k].live && free < 0) free = k;
    if (slot_[k].live && slot_[k].dying && fading < 0) fading = k;
  }
  if (free < 0) {   // three whole tables inside 0.1 s: the oldest target still fading goes home at once, and is counted
    if (fading < 0) return -1;
    cut_[n_cut_++] = slot_[fading].t;
    ++counts_.cut_targets;
    clear_slot(free = fading);
  }
  Slot& s = slot_[free];
  s = Slot{};
  s.live = true, s.t = t;
  s.mix.group = t.group;
  s.mix.purpose = fnv(t.key, fnv("morph/key/"));
  retarget(s.mix, false, true);
  for (Body& b : bodies_) b.add[free] = b.res_add[free] = b.res_keep[free] = 0, b.keep[free] = 1;
  ++n_slots_;
  return free;
}
void Mapping::clear_slot(int k) {
  if (slot_[k].t.kind == Kind::Lfo) {
    Lfo& l = lfo_[slot_[k].t.id / kLfoParams];
    for (int& at : l.slot)
      if (at == k) at = -1;
  }
  slot_[k] = Slot{};
  --n_slots_;
}

void Mapping::rebuild() {
  dirty_ = false;
  bool acts[kRoutes] = {};
  for (int i = 0; i < routes_.size(); ++i) {
    parent_[i] = -1, wired_[i] = false, slot_of_[i] = -1;
    for (const Instance& in : routes_[i].corner) acts[i] |= in.on && (in.depth > 0 || in.polarity == Polarity::Control);
  }
  for (int i = 0; i < routes_.size(); ++i) {
    if (routes_[i].target.kind != Kind::Depth || !acts[i]) continue;
    for (int j = 0; j < routes_.size(); ++j)
      if (routes_[j].uid == routes_[i].target.id) parent_[i] = std::int16_t(j), wired_[j] = acts[j] = true;
  }
  // An LFO runs only if what it moves is heard, through other LFOs or straight
  bool used[kLfos] = {};
  auto use = [&](int source) { if (source >= kLfo1 && source <= kLfo4) used[source - kLfo1] = true; };
  for (int pass = 0; pass <= kLfos; ++pass)
    for (int i = 0; i < routes_.size(); ++i) {
      const Route& r = routes_[i];
      const Target& t = parent_[i] >= 0 ? routes_[parent_[i]].target : r.target;
      if (!acts[i] || t.kind == Kind::Depth || (t.kind == Kind::Lfo && !used[t.id / kLfoParams])) continue;
      use(r.source);
    }
  for (int n = 0; n < kLfos; ++n) {
    if (used[n] && !lfo_[n].used) {
      lfo_[n].fresh = resolve_ = true;
      retarget_lfo(lfo_[n], true);
    }
    lfo_[n].used = used[n];
  }
  for (Slot& s : slot_) s.dying = s.live, s.routes = 0;
  for (int i = 0; i < routes_.size(); ++i) {
    const Target& t = routes_[i].target;
    if (!acts[i] || t.kind == Kind::Depth || (t.kind == Kind::Lfo && !used[t.id / kLfoParams])) continue;
    const int k = slot_for(t);
    if (k < 0) continue;   // can't happen: 64 routes, 128 slots
    slot_of_[i] = std::int16_t(k);
    slot_[k].dying = false;
    if (t.kind == Kind::Lfo)
      for (int m = 0; m < kMoved; ++m)
        if (kMovedParam[m] == int(t.id % kLfoParams)) lfo_[t.id / kLfoParams].slot[m] = k;
  }
  n_ordered_ = 0;
  for (int k = 0; k < kSlots; ++k) {
    slot_[k].first_route = n_ordered_;
    if (!slot_[k].live || slot_[k].dying) continue;
    for (int i = 0; i < routes_.size(); ++i)
      if (slot_of_[i] == k) order_[n_ordered_++] = std::int16_t(i), ++slot_[k].routes;
  }
  collect_terms();
}

// The routes of a target as few terms: its corners' instances of one polarity and curve are one term, weights and depths
// multiplied out here, once, so a tick costs one curve per route and voice however many corners hold it.
void Mapping::collect_terms() {
  int n = 0;
  for (Slot& s : slot_) {
    if (!s.live) continue;
    s.first = n, s.wired = false, s.per_note = false;
    s.per_voice = s.t.kind == Kind::Engine || (s.t.kind == Kind::Lfo && lfo_[s.t.id / kLfoParams].per_note);
    for (int q = 0; q < s.routes; ++q) {
      const int i = order_[s.first_route + q];
      const Route& r = routes_[i];
      s.per_note |= per_note(r.source);
      if (wired_[i]) {   // its depths differ by voice and are clamped before they are weighed, so eval() does it whole
        s.wired = true;
        for (int j = 0; j < routes_.size(); ++j)
          if (parent_[j] == i) s.per_note |= per_note(routes_[j].source);
        continue;
      }
      const int own = n;
      for (int c = 0; c < kCorners; ++c) {
        const Instance& in = r.corner[c];
        const double k = s.mix.k[c];
        if (!in.on || k == 0) continue;
        int at = own;
        while (at < n && (term_[at].polarity != in.polarity || term_[at].curve != in.curve)) ++at;
        if (at == n) term_[n++] = {r.source, in.polarity, in.curve, 0, 0, 0};
        if (in.polarity == Polarity::Control) term_[at].a += k * in.lo, term_[at].b += k * (in.hi - in.lo), term_[at].w += k;
        else term_[at].a += k * in.depth;
      }
    }
    s.count = n - s.first;
    s.per_note &= s.per_voice;
    s.told = false;
  }
}

void Mapping::eval(const Slot& s, const double* v, double& add, double& keep) const {   // MS-20
  double sum = 0, control = 0;
  for (int i = s.first; i < s.first + s.count; ++i) {
    const Term& t = term_[i];
    if (t.polarity == Polarity::Control) sum += t.a + t.b * curved(t.curve, v[t.source]), control += t.w;
    else sum += t.a * shaped(t.polarity, t.curve, v[t.source]);
  }
  for (int q = 0; s.wired && q < s.routes; ++q) {
    const int i = order_[s.first_route + q];
    if (!wired_[i]) continue;
    const Route& r = routes_[i];
    for (int c = 0; c < kCorners; ++c) {
      const Instance& in = r.corner[c];
      const double k = s.mix.k[c];
      if (!in.on || k == 0) continue;
      if (in.polarity == Polarity::Control) {
        sum += k * (in.lo + (in.hi - in.lo) * curved(in.curve, v[r.source])), control += k;
        continue;
      }
      double depth = in.depth;
      for (int j = 0; j < routes_.size(); ++j) {
        const Instance& w = routes_[j].corner[c];
        if (parent_[j] == i && w.on) depth += w.depth * shaped(w.polarity, w.curve, v[routes_[j].source]);
      }
      sum += k * std::clamp(depth, 0.0, 1.0) * shaped(in.polarity, in.curve, v[r.source]);   // MS-17: it stops at 0
    }
  }
  add = sum, keep = 1 - std::min(1.0, control);
}

// ---- notes and voices -----------------------------------------------------------------------------------------------------------
int Mapping::note_of(std::int32_t id) const {
  for (int i = 0; id >= 0 && i < kNotes; ++i)
    if (notes_[std::size_t(i)].live && notes_[std::size_t(i)].id == id) return i;
  return -1;
}
int Mapping::make_note(std::int32_t id, std::uint64_t at) {
  int pick = 0;
  auto worth = [](const Note& n) { return !n.live ? 0 : n.held ? 2 : 1; };   // an empty one, else a released one, else a held one
  for (int i = 1; i < kNotes; ++i) {
    const Note &a = notes_[std::size_t(i)], &b = notes_[std::size_t(pick)];
    if (worth(a) < worth(b) || (worth(a) == worth(b) && a.at < b.at)) pick = i;
  }
  Note& n = notes_[std::size_t(pick)];
  for (Body& b : bodies_)
    if (b.live && b.note == pick) b.note = -1;   // its voice keeps the values it last read
  if (n.held) ++counts_.dropped_notes;
  n = Note{};
  n.live = true, n.id = id, n.at = at;
  return pick;
}
int Mapping::make_body() {
  int pick = -1;
  for (int i = 0; i < kBodies; ++i) {
    const Body& b = bodies_[std::size_t(i)];
    if (!b.live) return i;
    if (b.voice < 0 && (pick < 0 || b.n < bodies_[std::size_t(pick)].n)) pick = i;   // 64 voices leave 32: one is waiting
  }
  ++counts_.dropped_notes;
  return pick;
}

void Mapping::read_inputs(Body& b, bool jump) {
  if (b.note >= 0) {
    const Note& n = notes_[std::size_t(b.note)];
    const double to[kSmoothed] = {n.velocity, (std::clamp((n.key - 60) / 48.0, -1.0, 1.0) + 1) / 2, channel_pressure_[n.channel & 15], n.pressure,
                                  n.slide, std::clamp(0.5 + n.tuning / (2 * mpe_range_), 0.0, 1.0), n.lift};
    for (int i = 0; i < kSmoothed; ++i)
      if (jump) b.in[i].set(to[i]);
      else if (to[i] != b.in[i].target) b.in[i].to(to[i]);
  }
  for (int i = 0; i < kSmoothed; ++i) {
    if (!jump) b.in[i].step(pole_, span_);
    b.s[kVelocity + i] = b.in[i].value();
  }
}

void Mapping::start_body(Body& b, int note, std::uint64_t at, Start how) {
  double env[4] = {};   // a fresh start's envelopes are at 0; a re-run's go on from where they are (MS-42)
  if (how == Start::Rerun) {
    const Body* from = nullptr;
    for (const Body& o : bodies_)
      if (o.live && o.voice >= 0 && &o != &b && (!from || o.n > from->n)) from = &o;
    if (from) std::copy(from->s + kEnv1, from->s + kEnv1 + 4, env);
  }
  b.live = true, b.held = true, b.fresh = b.seen = false, b.voice = -1;
  b.id = notes_[std::size_t(note)].id, b.note = note, b.counter = 0, b.n = starts_, b.start = at;
  for (int k = 0; k < kSlots; ++k) b.add[k] = b.res_add[k] = b.res_keep[k] = 0, b.keep[k] = 1;
  std::copy(s_, s_ + kSources, b.s);
  std::copy(env, env + 4, b.s + kEnv1);
  read_inputs(b, true);
  b.s[kRandom] = draw(fnv_word(random_seed_, fnv_word(std::uint32_t(b.n), fnv("mod/random/note"))), 0);
  for (int n = 0; n < kLfos; ++n) {
    b.run[n].started = false;
    if (!lfo_[n].used) continue;
    if (lfo_[n].per_note) begin_note(n, b, at);
    Run& r = lfo_[n].per_note ? b.run[n] : run_[n];
    b.s[kLfo1 + n] = r.edge.read(level(r), kSteepest);
  }
}
void Mapping::start_values(Body& b) {
  for (int k = 0; n_slots_ && k < kSlots; ++k) {
    Slot& s = slot_[k];
    if (!s.live || !s.per_voice) continue;
    double add, keep;
    eval(s, b.s, add, keep);
    if (add == b.add[k] && keep == b.keep[k]) continue;
    b.add[k] = add, b.keep[k] = keep;
    emit(s, b.id, add, keep);
  }
}

void Mapping::emit(const Slot& s, std::int32_t id, double add, double keep) {
  if (s.t.kind != Kind::Engine && s.t.kind != Kind::Fx) return;
  if (out_.size() == out_.capacity()) ++counts_.dropped_offsets;
  else out_.push_back({s.t.kind, id, s.t.id, add, keep});
}

const Offsets& Mapping::note_on(std::uint64_t at, std::int32_t id, int channel, int key, double velocity, Start how) {
  out_.clear();
  channel = std::clamp(channel, 0, 15);
  int i = note_of(id);
  if (i < 0 || notes_[std::size_t(i)].begun) {   // not one an early expression has already opened
    i = make_note(id, at);
    Note& n = notes_[std::size_t(i)];
    n.tuning = channel_[channel][0], n.pressure = channel_[channel][1], n.slide = channel_[channel][2];
  }
  Note& n = notes_[std::size_t(i)];
  n.channel = channel, n.key = key, n.velocity = std::isfinite(velocity) ? std::clamp(velocity, 0.0, 1.0) : 0, n.held = n.begun = true, n.at = at;
  if (how != Start::Continue) ++starts_;
  if (n_slots_ == 0) return out_;
  advance_shared(at);
  for (int l = 0; l < kLfos; ++l)
    if (lfo_[l].used && !lfo_[l].per_note && lfo_[l].struck && (how != Start::Continue || lfo_[l].env)) {
      strike(lfo_[l], run_[l], live(lfo_[l], nullptr), at);
      if (sounding_ == 0) run_[l].edge.jump(level(run_[l]));   // nothing hears it jump
    }
  if (how == Start::Continue) return out_;   // the voice sounds on: its next tick reads the new note
  Body& b = bodies_[std::size_t(make_body())];
  start_body(b, i, at, how);
  start_values(b);
  return out_;
}

void Mapping::note_off(std::uint64_t at, std::int32_t id, int channel, int key, double velocity) {
  for (Note& n : notes_) {
    if (!n.live || !n.held || (id >= 0 && n.id != id) || (channel >= 0 && n.channel != channel) || (key >= 0 && n.key != key)) continue;
    n.held = false;
    n.at = at;
    n.lift = std::isfinite(velocity) ? std::clamp(velocity, 0.0, 1.0) : 0;
  }
}

const Offsets& Mapping::expression(std::uint64_t at, std::int32_t id, int channel, int key, Expression e, double value) {
  out_.clear();
  if (!std::isfinite(value)) {
    ++counts_.refused;
    return out_;
  }
  if (e != Expression::Tuning) value = std::clamp(value, 0.0, 1.0);
  auto put = [&](Note& n) { (e == Expression::Tuning ? n.tuning : e == Expression::Pressure ? n.pressure : n.slide) = value; };
  if (id < 0 && key < 0 && channel >= 0 && channel < 16) channel_[channel][int(e)] = value;
  if (id >= 0 && note_of(id) < 0) make_note(id, at);   // it can come before its note-on, at the same sample
  for (int i = 0; i < kNotes; ++i) {
    Note& n = notes_[std::size_t(i)];
    if (!n.live || (id >= 0 && n.id != id) || (channel >= 0 && n.begun && n.channel != channel) || (key >= 0 && n.begun && n.key != key)) continue;
    put(n);
    for (Body& b : bodies_)
      if (b.live && b.voice < 0 && b.note == i && b.start == at) {   // at its note's own start: where the note starts (IF-1)
        read_inputs(b, true);
        start_values(b);
      }
  }
  return out_;
}

void Mapping::pressure(int channel, double v) {
  if (std::isfinite(v) && channel >= 0 && channel < 16) channel_pressure_[channel] = std::clamp(v, 0.0, 1.0);
  else ++counts_.refused;
}
void Mapping::wheel(double v) { std::isfinite(v) ? in_[0].to(std::clamp(v, 0.0, 1.0)) : void(++counts_.refused); }
void Mapping::bend(double v) { std::isfinite(v) ? in_[1].to((std::clamp(v, -1.0, 1.0) + 1) / 2) : void(++counts_.refused); }
void Mapping::set_macro(int i, double v) {
  if (std::isfinite(v) && i >= 0 && i < kMacros) in_[2 + i].to(std::clamp(v, 0.0, 1.0));
  else ++counts_.refused;
}

void Mapping::transport(std::uint64_t at, const Transport& t) {
  if (!(t.tempo > 0) || !std::isfinite(t.tempo) || !std::isfinite(t.quarters) || t.num < 1 || t.den < 1) {
    ++counts_.refused;
    return;
  }
  // A host repeats what it said at every block. Only news moves the song's anchor, or its rounding would depend on the
  // block size. 1e-6 of a quarter note is 0.02 samples at 120 bpm.
  const bool moved = t.playing && std::abs(t.quarters - song(at)) > 1e-6;
  const bool meter = t.num != transport_.num || t.den != transport_.den;
  if (!moved && !meter && t.tempo == transport_.tempo) return;
  advance_all(at);
  song_ = moved ? t.quarters : song(at);
  song_at_ = at;
  transport_ = t;
  quarters_ = t.tempo / (60 * rate_);
  resolve_ |= meter;
}

Mapping::Body* Mapping::bind(const VoiceIn& v, std::uint64_t at) {
  if (v.voice < 0 || v.voice >= kVoices) return nullptr;
  int& mine = of_voice_[v.voice];
  Body* b = mine >= 0 ? &bodies_[std::size_t(mine)] : nullptr;
  auto known = [&] {   // the note it sounds, from the voice itself if its record is gone
    int i = note_of(v.note_id);
    if (i < 0) {
      i = make_note(v.note_id, at);
      Note& n = notes_[std::size_t(i)];
      n.channel = std::clamp(v.channel, 0, 15), n.key = v.key, n.velocity = v.velocity, n.held = v.held, n.begun = true;
    }
    return i;
  };
  if (b && b->live && b->counter == v.counter) {
    if (b->id != v.note_id) b->id = v.note_id, b->note = known();   // mono or legato: the voice sounds on, its LFOs with it (VO-6)
  } else {
    if (b) b->live = false;
    b = nullptr;
    for (Body& o : bodies_)
      if (o.live && o.voice < 0 && o.id == v.note_id && (!b || o.n > b->n)) b = &o;
    if (!b) {   // no note-on announced it
      const int note = known(), i = make_body();
      b = &bodies_[std::size_t(i)];
      ++starts_;
      start_body(*b, note, at, Start::Fresh);
    }
    mine = int(b - bodies_.data());
    b->voice = v.voice, b->counter = v.counter, b->fresh = true;
  }
  b->seen = true;
  std::copy(v.env, v.env + 4, b->s + kEnv1);
  if (b->held && !v.held)
    for (int n = 0; n < kLfos; ++n)
      if (lfo_[n].used && lfo_[n].per_note && lfo_[n].env && b->run[n].started && !b->run[n].released) {
        b->run[n].from = level(b->run[n]);
        b->run[n].released = true, b->run[n].released_at = at;
      }
  b->held = v.held;
  return b;
}

// ---- the tick --------------------------------------------------------------------------------------------------------------------
const Offsets& Mapping::tick(std::uint64_t at, const VoiceIn* voices, int count) {
  out_.clear();
  if (!active()) return out_;
  // 1. Every LFO moves to here under the settings held since the last tick; then the settings for the next one (MS-2).
  advance_all(at);
  if (dirty_) rebuild();
  step_morph(false);
  if (resolve_) resolve_lfos(at);
  if (edit_) advance_all(at);   // no time passes: the outputs under the new settings, for step 3 to measure the edit from
  for (int i = 0; i < n_cut_; ++i) out_.push_back({cut_[i].kind, -1, cut_[i].id, 0, 1});
  n_cut_ = 0;

  // 2. The sources.
  int held = 0;
  for (int i = 0; i < count; ++i) held += voices[i].held;
  for (int i = 0; i < 2 + kMacros; ++i) in_[i].step(pole_, span_), s_[kWheel + i] = in_[i].value();
  for (int n = 0; n < kLfos; ++n) {
    if (!lfo_[n].used || lfo_[n].per_note) continue;
    if (lfo_[n].env && held_ > 0 && held == 0 && !run_[n].released) run_[n].from = level(run_[n]), run_[n].released = true, run_[n].released_at = at;
    run_[n].edge.step(span_);
    s_[kLfo1 + n] = run_[n].edge.read(level(run_[n]), kSteepest);
  }
  held_ = held;
  for (Body& b : bodies_) b.seen = b.fresh = false;
  const Body* newest = nullptr;
  for (int i = 0; i < count; ++i) {
    Body* b = bind(voices[i], at);
    if (!b) continue;
    read_inputs(*b, false);
    std::copy(s_ + kWheel, s_ + kSources, b->s + kWheel);
    for (int n = 0; n < kLfos; ++n) {
      if (!lfo_[n].used) continue;
      if (lfo_[n].per_note && !b->run[n].started) begin_note(n, *b, at);
      b->run[n].edge.step(span_);
      b->s[kLfo1 + n] = lfo_[n].per_note ? b->run[n].edge.read(level(b->run[n]), kSteepest) : s_[kLfo1 + n];
    }
    if (b->held && (!newest || b->n > newest->n)) newest = b;
  }
  for (Body& b : bodies_)
    if (b.live && !b.seen && (b.voice >= 0 || double(at - b.start) > 0.25 * rate_)) {   // its voice ended, or never came
      if (b.voice >= 0) of_voice_[b.voice] = -1;
      b.live = false;
    }
  // MS-46; with no note held, the last one's values stay. From one note's to another's is a jump, unless all was silent.
  for (Edge& e : lead_) e.step(span_);
  if (newest) {
    const bool passed = newest->n != leader_ && sounding_ > 0;
    leader_ = newest->n;
    for (int i = 0; i < kSources; ++i) {
      if (!per_note(i)) continue;
      Edge& e = i < kLfo1 ? lead_[i] : run_[i - kLfo1].edge;   // a per-note LFO leaves the shared run's idle
      if (i >= kLfo1) e.step(span_);
      if (sounding_ == 0) e.jump(newest->s[i]);
      s_[i] = e.read(newest->s[i], passed ? 0 : 2);
    }
  }
  sounding_ = count;

  // 3. The targets. An edit leaves each where it is heard and lets the difference die away (PA-1's law).
  const bool capture = edit_;
  if (edit_) edit_ = false, settle_ = 0;
  else if (settle_ <= kSettled) settle_ += span_;
  const bool settling = settle_ <= kSettled;
  const double left = settling ? (1 + settle_) * std::exp(-settle_) : 0;
  auto settle = [&](double raw, double heard, double& res, double rest) {
    if (capture) return res = heard - raw, heard;
    if (left == 0) return res = 0, raw;
    (void)rest;
    return raw + left * res;
  };
  for (int k = 0; k < kSlots; ++k) {
    Slot& s = slot_[k];
    if (!s.live) continue;
    double add, keep;
    if (!s.per_voice) {
      eval(s, s_, add, keep);
      add = settle(add, s.add, s.res_add, 0), keep = settle(keep, s.keep, s.res_keep, 1);
      if (add != s.add || keep != s.keep) s.add = add, s.keep = keep, emit(s, -1, add, keep);
      continue;
    }
    if (!s.per_note && !settling) {   // every voice hears the same: one event for all of them
      eval(s, s_, add, keep);
      const bool changed = !s.told ? add != 0 || keep != 1 : add != s.add || keep != s.keep;
      bool differs = false;
      for (Body& b : bodies_)
        if (b.live) {
          differs |= b.add[k] != add || b.keep[k] != keep || b.fresh;
          b.add[k] = add, b.keep[k] = keep;
        }
      if (changed || (differs && !s.told)) emit(s, -1, add, keep);
      else if (differs && (add != 0 || keep != 1))
        for (const Body& b : bodies_)
          if (b.live && b.fresh) emit(s, b.id, add, keep);
      s.add = add, s.keep = keep, s.told = true;
      continue;
    }
    s.told = false;
    for (Body& b : bodies_) {
      if (!b.live || b.voice < 0) continue;
      eval(s, b.s, add, keep);
      add = settle(add, b.add[k], b.res_add[k], 0), keep = settle(keep, b.keep[k], b.res_keep[k], 1);
      // A fresh voice is told again: one that waited for a taken voice lost what its note-on sent (PA-2)
      if (add != b.add[k] || keep != b.keep[k] || (b.fresh && (add != 0 || keep != 1))) b.add[k] = add, b.keep[k] = keep, emit(s, b.id, add, keep);
    }
  }
  if (!settling && !gliding_)
    for (int k = 0; k < kSlots; ++k)
      if (slot_[k].live && slot_[k].dying) clear_slot(k);
  return out_;
}

void Mapping::skip(std::uint64_t from, std::uint64_t frames) {
  const std::uint64_t ci = std::uint64_t(ci_);
  for (std::uint64_t at = (from + ci - 1) / ci * ci; active() && at < from + frames; at += ci) tick(at, nullptr, 0);
}

// ---- settings ------------------------------------------------------------------------------------------------------------------------
Mapping::Mapping() {
  for (int n = 0; n < kLfos; ++n) {
    Lfo& l = lfo_[n];
    l.seed = std::uint32_t(n + 1);
    l.shape = sine_shape();
    for (int& s : l.slot) s = -1;
    for (int p = 0; p < kLfoParams; ++p) {
      l.mix[p].purpose = fnv(row(n * kLfoParams + p).key, fnv("morph/key/"));
      for (double& v : l.v[p]) v = to_v(kLfoRow[p], kLfoRow[p].def);
    }
    set_shape(n, l.shape);
  }
  for (unsigned& o : on_) o = 15;
  for (int& v : of_voice_) v = -1;
  in_[1].set(0.5);
}

void Mapping::prepare(double sample_rate) {
  rate_ = sample_rate;
  ci_ = int(std::max(1L, std::lround(rate_ / 1500)));   // PA-3
  span_ = ci_ / (0.006 * rate_);
  pole_ = std::exp(-span_);
  quarters_ = transport_.tempo / (60 * rate_);
  notes_.assign(kNotes, {});
  bodies_.assign(kBodies, {});
  out_.reserve(kSlots * (kBodies + 2));
  reset();
}

void Mapping::reset(std::uint64_t at) {
  if (notes_.empty()) return;   // before prepare()
  song_ = song(std::max(at, song_at_));
  song_at_ = at;
  for (Note& n : notes_) n = Note{};
  for (Body& b : bodies_) b.live = false, b.voice = -1;
  for (int& v : of_voice_) v = -1;
  for (Slot& s : slot_) s = Slot{};
  n_slots_ = n_cut_ = 0;
  for (Lfo& l : lfo_) {
    l.used = false;
    for (int& s : l.slot) s = -1;
  }
  for (Smooth& s : in_) s.set(s.target);
  for (auto& c : channel_) c[0] = c[1] = c[2] = 0;
  for (double& p : channel_pressure_) p = 0;
  starts_ = leader_ = 0, held_ = sounding_ = 0;
  for (Edge& e : lead_) e = Edge{};
  for (int i = 0; i < kSources; ++i) s_[i] = i == kKey || source_row(i).bipolar ? 0.5 : 0;   // MS-42's rest values
  for (int i = 0; i < 2 + kMacros; ++i) s_[kWheel + i] = in_[i].value();
  rebuild();
  step_morph(true);
  resolve_lfos(at);
  gliding_ = edit_ = false;
  settle_ = kSettled + 1;
  for (int n = 0; n < kLfos; ++n)
    if (lfo_[n].used && !lfo_[n].per_note) s_[kLfo1 + n] = level(run_[n]);
  for (Slot& s : slot_)   // a shared target starts at its value; the first tick says so
    if (s.live) s.told = false;
}

void Mapping::set_routes(const Routes& r) { routes_ = r, dirty_ = edit_ = true; }
bool Mapping::set_lfo(int lfo, int param, double value, int corner) {
  if (lfo < 0 || lfo >= kLfos || param < 0 || param >= kLfoParams || corner >= kCorners || !std::isfinite(value)) return ++counts_.refused, false;
  const Row& r = kLfoRow[param];
  const double v = to_v(r, r.stepped ? std::round(value) : value);
  for (int c = 0; c < kCorners; ++c)
    if ((corner < 0 || c == corner) && lfo_[lfo].v[param][c] != v) lfo_[lfo].v[param][c] = v, edit_ = resolve_ = true;
  return true;
}
double Mapping::lfo_value(int lfo, int param, int corner) const { return from_v(kLfoRow[param], lfo_[lfo].v[param][corner]); }
bool Mapping::set_shape(int lfo, const Shape& s) {
  bool ok = lfo >= 0 && lfo < kLfos && s.n >= 0 && s.n <= kPoints;
  for (int i = 0; ok && i < s.n; ++i)
    for (int c = 0; c < kCorners; ++c) ok = ok && std::isfinite(s.p[i].t[c]) && std::isfinite(s.p[i].y[c]) && std::isfinite(s.p[i].u[c]);
  if (!ok) return ++counts_.refused, false;
  Lfo& l = lfo_[lfo];
  l.shape = s;
  for (int i = 0; i < s.n; ++i) {
    Shape::Point& p = l.shape.p[i];
    l.point[i] = Mix{};
    l.point[i].purpose = fnv_number(p.id, fnv("/point/", fnv_number(std::uint32_t(lfo + 1), fnv("morph/lfo"))));
    if (l.used) retarget(l.point[i], false, true);
    for (int c = 0; c < kCorners; ++c)
      p.t[c] = std::clamp(p.t[c], 0.0, 1.0), p.y[c] = std::clamp(p.y[c], -1.0, 1.0), p.u[c] = std::clamp(p.u[c], -2.5, 2.5);
  }
  edit_ = resolve_ = true;
  return true;
}
void Mapping::set_seed(int lfo, std::uint32_t seed) {
  if (lfo == kLfos) random_seed_ = seed;
  if (lfo >= 0 && lfo < kLfos) lfo_[lfo].seed = seed;   // heard from the next reset or note
}
void Mapping::set_morph(const Morph& m) {
  morph_ = m;
  morph_.audible = std::clamp(m.audible, 0, kCorners - 1);
  morphed_ = true;
}
void Mapping::set_on_corners(int group, unsigned corners) {
  if (group >= 0 && group < 64) on_[group] = corners & 15, morphed_ = true;
}
void Mapping::set_release(double seconds, double curve) {
  if (std::isfinite(seconds) && std::isfinite(curve)) release_ = std::max(1e-4, seconds), release_curve_ = std::clamp(curve, -2.5, 2.5);
}

bool Mapping::voice_value(int voice, int source, double& s) const {
  if (voice < 0 || voice >= kVoices || of_voice_[voice] < 0 || source < 0 || source >= kSources) return false;
  s = bodies_[std::size_t(of_voice_[voice])].s[source];
  return true;
}
bool Mapping::heard(Kind kind, std::uint32_t id, double& add, double& keep) const {
  add = 0, keep = 1;
  for (const Slot& s : slot_)
    if (s.live && !s.per_voice && s.t.kind == kind && s.t.id == id) return add = s.add, keep = s.keep, true;
  return false;
}

}  // namespace mapping
