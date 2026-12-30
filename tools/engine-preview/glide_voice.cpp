#include "glide_voice.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <limits>

namespace preview {
namespace {

using hypersaw::GlideCore;

// Ranges and defaults: the demo's rows (GUI-92, demo_data.py), which are the legacy core's. bendRange: SPEC-ENGINE Q7.
const GlideRow kRows[kGlideParams] = {
    {"voice.mode", "Voicing", 0, 2, 0, true, false, "", "poly,mono,legato"},
    {"glide.law", "Glide", 0, 4, 0, true, false, "", "off,time,rate,lag,spring"},
    {"glide.time", "Time", 5, 1500, 120, false, true, "ms", ""},
    {"glide.rate", "Rate", 0.5, 200, 24, false, true, "st/s", ""},
    {"glide.lag", "Lag", 1, 2000, 60, false, true, "ms", ""},
    {"glide.spring", "Spring", 0.5, 20, 4, false, true, "Hz", ""},
    {"glide.damping", "Damping", 0, 1, 0.6, false, false, "", ""},
    {"glide.distance", "Distance", 0, 2, 1, false, false, "", ""},
    {"glide.from", "From", 0, 2, 0, true, false, "", "held,ringing,always"},
    {"glide.chord", "Chords", 0, 1, 0, true, false, "", "from the chord before,from each other"},
    {"glide.quantize", "Quantize", 0, 2, 0, true, false, "", "off,chromatic,scale"},
    {"glide.scale", "Scale", 0, kGlideScales - 1, 1, true, false, "", ""},
    {"glide.root", "Root", 0, 11, 0, true, false, "", "C,C#,D,Eb,E,F,F#,G,Ab,A,Bb,B"},
    {"glide.hysteresis", "Stick", 0, 50, 8, false, false, "c", ""},
    {"glide.stepTime", "Step time", 0, 500, 0, false, false, "ms", ""},
    {"glide.bendRange", "Bend range", 0, 48, 2, false, false, "st", ""},
};

struct Scale { const char* name; std::uint16_t notes; };   // bit n: the note n semitones above the root
constexpr std::uint16_t bits(std::initializer_list<int> notes) {
  std::uint16_t b = 0;
  for (int n : notes) b = std::uint16_t(b | 1u << n);
  return b;
}
const Scale kScales[kGlideScales] = {
    {"chromatic", bits({0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11})},
    {"major (ionian)", bits({0, 2, 4, 5, 7, 9, 11})},
    {"natural minor", bits({0, 2, 3, 5, 7, 8, 10})},
    {"harmonic minor", bits({0, 2, 3, 5, 7, 8, 11})},
    {"melodic minor", bits({0, 2, 3, 5, 7, 9, 11})},
    {"dorian", bits({0, 2, 3, 5, 7, 9, 10})},
    {"phrygian", bits({0, 1, 3, 5, 7, 8, 10})},
    {"lydian", bits({0, 2, 4, 6, 7, 9, 11})},
    {"mixolydian", bits({0, 2, 4, 5, 7, 9, 10})},
    {"locrian", bits({0, 1, 3, 5, 6, 8, 10})},
    {"major pentatonic", bits({0, 2, 4, 7, 9})},
    {"minor pentatonic", bits({0, 3, 5, 7, 10})},
    {"blues", bits({0, 3, 5, 6, 7, 10})},
    {"whole tone", bits({0, 2, 4, 6, 8, 10})},
    {"diminished (h-w)", bits({0, 1, 3, 4, 6, 7, 9, 10})},
    {"phrygian dominant", bits({0, 1, 4, 5, 7, 8, 10})},
    {"hirajoshi", bits({0, 2, 3, 7, 8})},
    {"in-sen", bits({0, 1, 5, 7, 10})},
};

constexpr double kGroupSeconds = 0.030;   // GUI-92
constexpr double kFadeSeconds = 0.006;    // VO-3's 5 ms steal fade and a little over
// A lag never arrives and a spring arrives forever smaller, so a glide ends once it is a hundredth of a cent away and
// all but still. The last interval runs onto the note exactly, so nothing jumps.
constexpr double kNear = 1e-4, kStill = 0.01;   // semitones, semitones per second
constexpr double kNever = std::numeric_limits<double>::quiet_NaN();   // equal to no pitch: the next one is always sent
constexpr std::size_t kEvents = 4096;     // preview_plugin.cpp's kMaxEvents

// The engine's own Note::hz, written the same way, so a note we take over at rest doesn't move by a rounding.
double twelve_tet(int key, double tuning) { return 440 * std::pow(2.0, (key - 69) / 12.0 + tuning / 12); }
double hz_at(double semitones) { return 440 * std::pow(2.0, (semitones - 69) / 12); }
bool matches(std::int32_t want_id, int want_channel, int want_key, std::int32_t id, int channel, int key) {
  return want_id >= 0 ? want_id == id : (want_channel < 0 || want_channel == channel) && (want_key < 0 || want_key == key);
}

}  // namespace

const GlideRow& glide_row(int param) { return kRows[std::clamp(param, 0, kGlideParams - 1)]; }
const char* glide_scale_name(int scale) { return kScales[std::clamp(scale, 0, kGlideScales - 1)].name; }
bool glide_scale_has(int scale, int root, int key) {
  return kScales[std::clamp(scale, 0, kGlideScales - 1)].notes >> (((key - root) % 12 + 12) % 12) & 1;
}

// ---- a row as the host sees it --------------------------------------------------------------------------------------
double glide_host_max(int param) { return glide_row(param).stepped ? glide_row(param).hi - glide_row(param).lo : 1; }
double glide_host_of(int param, double units) {
  const GlideRow& row = glide_row(param);
  units = std::clamp(units, row.lo, row.hi);
  if (row.stepped) return std::round(units) - row.lo;
  return row.log ? std::log(units / row.lo) / std::log(row.hi / row.lo) : (units - row.lo) / (row.hi - row.lo);
}
double glide_units_of(int param, double host) {
  const GlideRow& row = glide_row(param);
  host = std::clamp(host, 0.0, glide_host_max(param));
  if (row.stepped) return row.lo + std::round(host);
  return std::clamp(row.log ? row.lo * std::pow(row.hi / row.lo, host) : row.lo + (row.hi - row.lo) * host, row.lo, row.hi);
}
std::string glide_option(int param, int index) {
  if (param == kScale) return index >= 0 && index < kGlideScales ? glide_scale_name(index) : "";
  const char* at = glide_row(param).options;
  for (; index > 0 && at; --index) at = std::strchr(at, ',') ? std::strchr(at, ',') + 1 : nullptr;
  return at ? std::string(at, std::strcspn(at, ",")) : "";
}
void glide_text(int param, double host, char* out, std::size_t size) {
  const GlideRow& row = glide_row(param);
  const double units = glide_units_of(param, host);
  if (row.stepped) std::snprintf(out, size, "%s", glide_option(param, int(units - row.lo)).c_str());
  else std::snprintf(out, size, !*row.unit ? "%.3g" : std::fabs(units) >= 1000 ? "%.0f %s" : "%.3g %s", units, row.unit);
}
bool glide_from_text(int param, const char* text, double& host) {
  const GlideRow& row = glide_row(param);
  if (row.stepped) {
    for (int i = 0; i <= int(row.hi - row.lo); ++i)
      if (!strcasecmp(glide_option(param, i).c_str(), text)) { host = i; return true; }
    return false;
  }
  char* end = nullptr;
  const double units = std::strtod(text, &end);
  if (end == text || !std::isfinite(units)) return false;
  host = glide_host_of(param, units);
  return true;
}

// ---- lifecycle and settings -----------------------------------------------------------------------------------------

GlideVoices::GlideVoices() : notes_(kNotes, Note(control_)), mono_(1, Note(control_)) {
  for (int i = 0; i < kGlideParams; ++i) values_[i] = kRows[i].def;
  apply_settings();
}

void GlideVoices::prepare(double sample_rate, int max_block) {
  rate_ = sample_rate;
  control_ = sample_rate / kTick;
  max_block_ = std::uint32_t(std::max(1, max_block));
  notes_.assign(kNotes, Note(control_));
  mono_.assign(1, Note(control_));
  events_.reserve(kEvents);
  streams_.reserve(kStreams);
  buffer_.assign(std::size_t(kStreams) * max_block_, 0.0f);
  reset();
}

void GlideVoices::reset() {
  for (auto& n : notes_) n.live = n.held = n.travel.moving = false;
  for (auto& n : mono_) n.live = n.held = n.travel.moving = false;
  std::fill(std::begin(pedal_), std::end(pedal_), false);
  n_keys_ = n_before_ = n_group_ = 0;
  any_yet_ = group_glides_ = false;
  last_note_ = -1;
  clock_ = last_on_ = born_ = 0;
  counts_ = Counts{};
  events_.clear();
  streams_.clear();
  cursor_ = 0;
  open_ = resettle_ = false;
}

bool GlideVoices::set(int param, double value, std::uint32_t sample) {
  if (param < 0 || param >= kGlideParams || !std::isfinite(value)) return false;
  const GlideRow& row = kRows[param];
  value = std::clamp(value, row.lo, row.hi);
  if (row.stepped) value = std::round(value);
  if (value == values_[param]) return true;
  to_sample(sample);
  values_[param] = value;
  if (param == kMode) {   // VO-14: every voice fades out; what fades keeps its pitch moving, and nothing is held
    for (auto& n : notes_) n.held = false;
    mono_[0].held = false;
    n_keys_ = 0;
  }
  apply_settings();
  if (param == kBendRange) {
    for (auto& n : notes_) if (n.live) { refactor(n); settle(n, cursor_); }
    if (mono_[0].live) { refactor(mono_[0]); settle(mono_[0], cursor_); }
  }
  return true;
}

void GlideVoices::apply_settings() {
  law_ = GlideCore::Params{};
  law_.model = values_[kLaw];
  law_.gtime = values_[kTimeMs];
  law_.rate = values_[kRate];
  law_.tau = values_[kLagMs];
  law_.springF = values_[kSpringHz];
  law_.damp = values_[kDamping];
  law_.distOver = values_[kDistance];
  snap_ = GlideCore::Params{};
  snap_.model = GlideCore::kOff;
  snap_.quant = values_[kQuantize];   // off, chromatic, scale: GlideCore::Quant's first three
  snap_.qhyst = values_[kStick];
  snap_.qTime = values_[kStepMs];
  snap_.scaleRoot = values_[kRoot];
  for (int i = 0; i < 12; ++i) snap_.scaleMask[i] = kScales[int(values_[kScale])].notes >> i & 1;
}

// ---- one travelling pitch -------------------------------------------------------------------------------------------

// The snapped pitch for the law's pitch y. ADR-111's "the note glided to is admitted" is put into the mask here, not
// asked of GlideCore's anchored mode: that anchors on its `base`, and moving the base re-arms the snap mid-glide.
double GlideVoices::snapped(Travel& t, double y) {
  const int cls = ((int(std::lround(t.target)) - int(values_[kRoot])) % 12 + 12) % 12;
  const int was = snap_.scaleMask[cls];
  snap_.scaleMask[cls] = 1;
  if (!t.snapped) t.snap.reset(y);
  t.snapped = true;
  const double out = t.snap.step(y, snap_);
  snap_.scaleMask[cls] = was;
  return out;
}

void GlideVoices::rest(Travel& t, double at) {
  t.law.reset(at);
  t.target = t.y = t.from = t.to = at;
  t.phase = 0;
  t.moving = t.done = t.snapped = false;
}

void GlideVoices::place(Travel& t, double at, double target) {
  rest(t, at);
  t.target = target;
  if (values_[kQuantize] > 0) t.to = snapped(t, at);   // the start is snapped too, or the first step would be one of its own
  t.hz_to = hz_at(t.to);
  ++counts_.pows;
  t.moving = true;
}

void GlideVoices::tick(Travel& t) {
  t.from = t.to;
  t.hz = t.hz_to;
  const double y = t.law.step(t.target, law_);
  const double speed = (y - t.y) * control_;
  t.y = y;
  if (values_[kQuantize] > 0) t.to = snapped(t, y);
  else { t.to = y; t.snapped = false; }
  t.done = std::fabs(y - t.target) < kNear && std::fabs(speed) < kStill && (!t.snapped || t.to == t.target);
  if (t.done) t.to = t.target;
  t.ratio = 1;
  if (t.to != t.from) {
    t.ratio = std::exp2((t.to - t.from) / (12.0 * kTick));
    t.hz_to = hz_at(t.to);
    counts_.pows += 2;
  }
  ++counts_.ticks;
}

double GlideVoices::now(const Travel& t) const {
  return t.moving ? t.phase ? t.from + (t.to - t.from) * t.phase / kTick : t.to : t.target;
}

// shift: what the bend and tuning on top lose when the voice changes note (another channel, another note's expression).
// The travelling pitch takes it up, so what is heard carries on; the momentum is given up then, GlideCore having no way
// to move without a reset.
void GlideVoices::retarget(Travel& t, double target, double shift) {
  if (!travels()) return rest(t, target);
  if (!t.moving || shift != 0) {
    const double at = now(t) + shift;
    place(t, at, target);
    t.to = at;   // a sounding pitch: it leaves for its first snapped step over a tick, never at once
    t.hz_to = hz_at(at);
    return;
  }
  t.target = target;
  t.done = false;
  // GlideCore times a constant-time glide by the longest distance since it last arrived; without this a new note struck
  // mid-glide would take the old glide's speed, not its own time. The other laws keep their momentum (GUI-92).
  if (int(values_[kLaw]) == GlideCore::kConstTime) t.law.reset(t.y);
}

// ---- output ---------------------------------------------------------------------------------------------------------

void GlideVoices::begin() {
  cursor_ = 0;
  events_.clear();
  streams_.clear();
  for (auto& n : notes_) n.stream = -1;
  for (auto& n : mono_) n.stream = -1;
  open_ = true;
  if (resettle_) {
    resettle_ = false;
    for (auto& n : notes_) if (n.live) settle(n, 0);
    if (mono_[0].live) settle(mono_[0], 0);
  }
}

void GlideVoices::finish(std::uint32_t frames) {
  to_sample(frames);
  open_ = false;
}

void GlideVoices::skip(std::uint64_t frames) {
  const std::uint32_t most = std::max(1u, max_block_);   // finish() takes no more at once
  while (frames > 0) {
    const std::uint32_t count = std::uint32_t(std::min<std::uint64_t>(frames, most));
    begin();
    finish(count);
    frames -= count;
  }
  begin();   // drops what the last stretch left in events() and streams()
  open_ = false;
}

void GlideVoices::to_sample(std::uint32_t sample) {
  sample = std::min(sample, max_block_);
  if (!open_ || sample <= cursor_) return;
  const std::uint32_t count = sample - cursor_;
  for (auto& n : notes_) if (n.live) render(n, cursor_, count);
  if (mono_[0].live) render(mono_[0], cursor_, count);
  cursor_ = sample;
  clock_ += count;
}

void GlideVoices::render(Note& n, std::uint32_t at, std::uint32_t count) {
  if (n.ends - clock_ <= count) {   // a stolen note's fade ends inside this stretch
    count = std::uint32_t(n.ends - clock_);
    n.live = false;
  }
  Travel& t = n.travel;
  if (!t.moving) return;
  float* out = nullptr;
  if (n.stream < 0) {
    for (std::size_t k = 0; k < streams_.size() && n.stream < 0; ++k)
      if (streams_[k].id == n.id) n.stream = int(k);   // mono: a key returned to within one span
    if (n.stream < 0 && streams_.size() < std::size_t(kStreams)) {
      n.stream = int(streams_.size());
      float* fresh = buffer_.data() + std::size_t(n.stream) * max_block_;
      std::fill_n(fresh, max_block_, std::numeric_limits<float>::quiet_NaN());
      streams_.push_back({n.id, fresh});
    }
    if (n.stream < 0) ++counts_.dropped;
  }
  if (n.stream >= 0) out = buffer_.data() + std::size_t(n.stream) * max_block_;
  for (std::uint32_t k = 0; k < count;) {
    if (t.phase == 0) {
      if (t.done) {   // there: one exact pitch, and the stream stops
        rest(t, t.target);
        n.sent = kNever;
        settle(n, at + k);
        return;
      }
      tick(t);
    }
    const std::uint32_t run = std::min(count - k, std::uint32_t(kTick - t.phase));
    for (std::uint32_t j = 0; j < run; ++j) {
      if (out) out[at + k + j] = float(t.hz * n.factor);
      t.hz *= t.ratio;
    }
    counts_.samples += run;
    k += run;
    t.phase = (t.phase + int(run)) % kTick;
  }
}

void GlideVoices::emit(std::uint32_t at, std::int32_t id, double hz) {
  if (events_.size() < kEvents) events_.push_back({at, id, hz});
  else ++counts_.dropped;
}

double GlideVoices::bend_of(const Note& n) const { return bend_[n.channel] * values_[kBendRange]; }
double GlideVoices::on_top(const Note& n) const { return bend_of(n) + n.tuning; }
double GlideVoices::rest_hz(const Note& n) const { return twelve_tet(n.key, n.tuning) * std::pow(2.0, bend_of(n) / 12); }
void GlideVoices::refactor(Note& n) { n.factor = std::pow(2.0, on_top(n) / 12); }

// A note at rest is sent only when its pitch differs from what the engine has. One we never touched has the engine's own
// 12-TET, its tuning expression included, so a patch with no glide and no bend sends nothing at all.
void GlideVoices::settle(Note& n, std::uint32_t at) {
  if (n.travel.moving) return;
  if (!open_) { resettle_ = true; return; }
  if (!n.taken && bend_[n.channel] * values_[kBendRange] == 0) return;
  const double hz = rest_hz(n);
  if (n.taken && hz == n.sent) return;
  n.taken = true;
  n.sent = hz;
  emit(at, n.id, hz);
}

// A pitch at the note's own first sample: as an event too, not only in the stream, because the engine sets a voice up
// from it (IF-2, "a glide begins at its start pitch"). The same float the stream carries there.
void GlideVoices::announce(Note& n, std::uint32_t at) {
  refactor(n);
  if (!n.travel.moving) return settle(n, at);
  n.taken = true;
  const Travel& t = n.travel;
  emit(at, n.id, double(float((t.phase ? t.hz : t.hz_to) * n.factor)));
}

// ---- where a glide starts -------------------------------------------------------------------------------------------

bool GlideVoices::gate() const {
  const int from = int(values_[kFrom]);
  if (from == 2) return any_yet_;
  if (is_mono()) {
    const Note& m = mono_[0];
    return from == 0 ? n_keys_ > 0 || (sounds(m) && pedal_[m.channel]) : sounds(m);
  }
  for (const auto& n : notes_)
    if (sounds(n) && (n.held || from == 1)) return true;
  return false;
}

// Opens a new note group when this note-on is one's first. True then.
bool GlideVoices::strike() {
  const bool leads = !any_yet_ || clock_ - last_on_ > std::uint64_t(std::llround(kGroupSeconds * rate_));
  if (leads) {
    std::copy(std::begin(group_), std::end(group_), std::begin(before_));
    n_before_ = n_group_;
    n_group_ = 0;
    group_glides_ = gate();
  }
  last_on_ = clock_;
  return leads;
}

void GlideVoices::struck(int key) {
  if (n_group_ < kGroup) group_[n_group_++] = key;
  last_key_ = key;
  any_yet_ = true;
}

bool GlideVoices::start_of(int key, bool leads, double& from) const {
  if (!travels()) return false;
  if (values_[kChord] == 0 && group_glides_ && n_before_ > 0) {   // GUI-92: the nearest of the chord before
    int best = before_[0];
    for (int i = 1; i < n_before_; ++i)
      if (std::abs(before_[i] - key) < std::abs(best - key)) best = before_[i];
    from = best;
    return best != key;
  }
  if (leads ? !group_glides_ : !gate()) return false;   // ADR-348: the note struck just before, where it sounds now
  const Note* last = last_note_ >= 0 && notes_[std::size_t(last_note_)].live ? &notes_[std::size_t(last_note_)] : nullptr;
  from = last ? now(last->travel) + last->tuning : last_key_;
  return from != key;
}

// ---- notes ----------------------------------------------------------------------------------------------------------

GlideVoices::Note* GlideVoices::slot() {
  Note* best = nullptr;
  for (auto& n : notes_) {
    if (!n.live) return &n;
    if (!best || (best->held && !n.held) || (best->held == n.held && n.born < best->born)) best = &n;
  }
  ++counts_.dropped;   // its last pitch stands: the engine holds what it was last sent
  return best;
}

void GlideVoices::note_on(std::uint32_t sample, std::int32_t id, int channel, int key) {
  to_sample(sample);
  channel = std::clamp(channel, 0, 15);
  if (is_mono()) mono_on(cursor_, id, channel, key);
  else poly_on(cursor_, id, channel, key);
}

void GlideVoices::poly_on(std::uint32_t sample, std::int32_t id, int channel, int key) {
  const bool leads = strike();
  double from = 0;
  const bool glides = start_of(key, leads, from);   // before slot(): an evicted note may be the one to start from
  for (auto& n : notes_) if (id >= 0 && n.id == id) n.live = false;   // a host's reused id: the newest note owns it
  Note& n = *slot();
  n.id = id;
  n.key = key;
  n.channel = channel;
  n.stream = -1;
  n.tuning = n.sent = 0;
  n.live = n.held = true;
  n.taken = false;
  n.born = ++born_;
  n.ends = ~std::uint64_t(0);
  if (glides) place(n.travel, from, key);
  else rest(n.travel, key);
  announce(n, sample);
  last_note_ = int(&n - notes_.data());
  struck(key);
}

void GlideVoices::mono_on(std::uint32_t sample, std::int32_t id, int channel, int key) {
  strike();   // keeps the groups running, so a switch to poly knows the last chord
  const bool glides = travels() && gate();   // before this key joins the held ones
  for (int i = 0; i < n_keys_; ++i)
    if (id >= 0 && keys_[i].id == id) {   // struck again with no note-off between
      std::copy(keys_ + i + 1, keys_ + n_keys_, keys_ + i);
      --n_keys_;
      break;
    }
  Note& n = mono_[0];
  if (!glides) rest(n.travel, key);
  else if (sounds(n)) retarget(n.travel, key, on_top(n) - bend_[channel] * values_[kBendRange]);
  else if (last_key_ != key) place(n.travel, last_key_, key);
  else rest(n.travel, key);
  if (n_keys_ == kNotes) {   // the oldest held key makes room
    std::copy(keys_ + 1, keys_ + n_keys_, keys_);
    --n_keys_;
    ++counts_.dropped;
  }
  keys_[n_keys_++] = {id, channel, key, 0, false};
  mono_sound(sample, keys_[n_keys_ - 1]);
  last_note_ = -1;
  struck(key);
}

void GlideVoices::mono_sound(std::uint32_t sample, const Key& k) {
  Note& n = mono_[0];
  n.id = k.id;
  n.key = k.key;
  n.channel = k.channel;
  n.tuning = k.tuning;
  n.taken = k.taken;
  n.sent = kNever;
  n.stream = -1;
  n.live = n.held = true;
  n.ends = ~std::uint64_t(0);
  announce(n, sample);
}

void GlideVoices::mono_back(std::uint32_t sample) {
  Key& k = keys_[n_keys_ - 1];
  k.taken = true;   // whatever the engine last had for it is from when it last sounded
  retarget(mono_[0].travel, k.key, on_top(mono_[0]) - bend_[k.channel] * values_[kBendRange] - k.tuning);
  mono_sound(sample, k);
  last_key_ = k.key;
}

void GlideVoices::note_off(std::uint32_t sample, std::int32_t id, int channel, int key) {
  to_sample(sample);
  for (auto& n : notes_)
    if (n.live && matches(id, channel, key, n.id, n.channel, n.key)) n.held = false;
  Note& m = mono_[0];
  int kept = 0;
  for (int i = 0; i < n_keys_; ++i) {
    if (!matches(id, channel, key, keys_[i].id, keys_[i].channel, keys_[i].key)) keys_[kept++] = keys_[i];
    else if (keys_[i].id == m.id) m.held = false;
  }
  n_keys_ = kept;
  // VO-12: under the pedal the note doesn't change
  if (m.live && !m.held && n_keys_ > 0 && !pedal_[m.channel]) mono_back(cursor_);
}

void GlideVoices::pedal(std::uint32_t sample, int channel, bool down) {
  to_sample(sample);
  channel = std::clamp(channel, 0, 15);
  pedal_[channel] = down;
  Note& m = mono_[0];
  if (!down && m.live && !m.held && m.channel == channel && n_keys_ > 0) mono_back(cursor_);
}

void GlideVoices::tuning(std::uint32_t sample, std::int32_t id, int channel, int key, double semitones) {
  if (!std::isfinite(semitones)) return;
  to_sample(sample);
  for (int i = 0; i < n_keys_; ++i)
    if (matches(id, channel, key, keys_[i].id, keys_[i].channel, keys_[i].key)) keys_[i].tuning = semitones;
  auto tune = [&](Note& n) {
    if (!n.live || !matches(id, channel, key, n.id, n.channel, n.key)) return;
    n.tuning = semitones;
    refactor(n);
    settle(n, cursor_);
  };
  for (auto& n : notes_) tune(n);
  tune(mono_[0]);
}

void GlideVoices::bend(std::uint32_t sample, int channel, double amount) {
  if (!std::isfinite(amount) || channel < 0 || channel > 15) return;
  to_sample(sample);
  bend_[channel] = std::clamp(amount, -1.0, 1.0);
  auto apply = [&](Note& n) {
    if (!n.live || n.channel != channel) return;
    refactor(n);
    settle(n, cursor_);
  };
  for (auto& n : notes_) apply(n);
  apply(mono_[0]);
}

void GlideVoices::all_notes_off(std::uint32_t sample) {
  to_sample(sample);
  std::fill(std::begin(pedal_), std::end(pedal_), false);   // as the engine's (VO-13), or mono never returns to a held key
  for (auto& n : notes_) n.held = false;
  mono_[0].held = false;
  n_keys_ = 0;
}

void GlideVoices::all_sound_off(std::uint32_t sample) {
  all_notes_off(sample);
  for (auto& n : notes_) if (n.live) voice_taken(n.id);
  if (mono_[0].live) voice_taken(mono_[0].id);
}

void GlideVoices::voice_taken(std::int32_t id) {
  auto end = [&](Note& n) {
    if (!n.live || n.id != id) return;
    n.held = false;
    n.ends = std::min(n.ends, clock_ + std::uint64_t(std::llround(kFadeSeconds * rate_)));
  };
  for (auto& n : notes_) end(n);
  end(mono_[0]);
}

void GlideVoices::voice_freed(std::int32_t id) {
  for (auto& n : notes_) if (n.id == id) n.live = false;
  if (mono_[0].id == id) mono_[0].live = false;
}

}  // namespace preview
