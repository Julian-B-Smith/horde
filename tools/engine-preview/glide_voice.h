#pragma once
// horde's glide for the test plug-in (B504): every held note's travelling pitch, as the per-note Hz the engine takes
// (IF-2). Host-free: no plug-in types, no allocation after prepare. The travel laws and the snap are GlideCore's
// (src/glide_core.h, held to its reference by glide_check); this file decides only WHERE a glide starts, WHEN it runs
// and how its pitch reaches the engine. tools/glide_voice_check.cpp is its test.
//
// THE RULES, and the rulings they come from (latest first where they conflict).
// - Laws: off, constant time, constant rate, lag, spring (ADR-232, ADR-290). Evaluated every 16 samples counted from
//   the note's own start, straight lines between in semitones, so the host's blocks can't move a glide.
// - Poly: each new note glides from the nearest note of the note group before it, at that note's own pitch, note-ons
//   within 30 ms being one group (GUI-92, RC-3, B504). Whether the group glides is From's answer at its FIRST note: held
//   (a key is down; in mono and legato the sustain pedal counts, VO-12), ringing (a note still sounds, tail included),
//   always (ADR-103).
// - A chord with nothing to glide from: its first note starts on pitch and each later one glides from the note struck
//   just before it, at the pitch that note then sounds (ADR-348, "keep the scoop"). CONFLICT, settled here: ADR-348
//   (2026-11-01) has every chord note glide from the one before it, GUI-92 (2026-12-16) from the chord before. GUI-92 is
//   later and leads (chord 0); ADR-348 still answers what GUI-92 leaves open, and chord 1 is ADR-348 and SPEC-ENGINE
//   10.3 exactly, for the bank presets that were voiced with it.
//   OPEN, for the human (review, 2026-12-29): under From = held a chord struck with nothing held counts as one with
//   nothing to glide from, so its later notes glide from each other. The demo asks From at every note instead: the
//   chord's own first note is a held key by then, so its later notes glide from the chord before. C E G released, then
//   F A C: starts F F F here, F G G in the demo. To follow the demo: `gate()` for `group_glides_` in start_of's chord 0.
// - Mono and legato: one travelling pitch, which carries on from where it is, momentum included (GUI-92). The two differ
//   only in the envelopes, the engine's (VO-6). Between notes with different bends or tunings the heard pitch still
//   carries on, at the cost of the momentum. Releasing the sounding key travels back to the newest key still held,
//   under any From: that key is down and the voice is sounding (ADR-026).
// - Snap: off, chromatic or scale, on the EMITTED pitch while the law runs underneath. The note being glided to is
//   always admitted, in every octave, so a played note outside the scale is never retuned (ADR-111's pitch class).
// - Bend (per channel, times its range) and the note's tuning expression are added on top, unsnapped, at their sample.
//
// WIRED into preview_plugin.cpp (2026-12-29). What the shell owes this class: every span ends at the next note-on past
// its first sample and follow_voices runs after every span, because where a glide starts reads which voices live; skip()
// while the silent engine is skipped, or the 30 ms note groups stand still; every note-on under an id of the shell's own,
// so a host that reuses an id can't strand a glide; reset() at a slot's swap, which keeps the wheel. A gliding note's
// stream is a straight line in pitch between ticks 16 samples apart: at most 0.14 cents from 10.3's
// exponential, at the bank's fastest glide (35 ms).
// A bank preset's glide (glide_s) is law lag at glide_s / 3, 10.3's "95 % in the glide time" being three time constants,
// with chord 1, the rule those presets were voiced with.
//
// NOT HERE: a tuning that arrives after its own note-on in mono (it moves the pitch at once), the bend lane's own laws
// and quantize (B397), movable-do (ADR-112, the bend lane's), snap on modulation routes (B554), MTS-ESP (B431),
// tempo-synced step time, the mono sub's own glide (SN-7), MPE zones' master channels.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "glide_core.h"

namespace preview {

enum GlideParam : int {
  kMode, kLaw, kTimeMs, kRate, kLagMs, kSpringHz, kDamping, kDistance, kFrom, kChord, kQuantize, kScale, kRoot, kStick,
  kStepMs, kBendRange, kGlideParams
};
struct GlideRow {
  const char* key;
  const char* label;
  double lo, hi, def;
  bool stepped, log;   // stepped: whole numbers, option indexes
  const char* unit;
  const char* options;   // a stepped row's, comma separated; "" when the number is the option
};
const GlideRow& glide_row(int param);

// A row's host value: 0 to 1 by its taper, or a stepped row's option index, and back. The text is the option's name, or
// the number in the row's unit; the way back reads either.
double glide_host_max(int param);
double glide_host_of(int param, double units);
double glide_units_of(int param, double host);
void glide_text(int param, double host, char* out, std::size_t size);
bool glide_from_text(int param, const char* text, double& host);
std::string glide_option(int param, int index);   // "" past the last

constexpr int kGlideScales = 18;   // the legacy list, gui2.html's SCALES in its order
const char* glide_scale_name(int scale);
bool glide_scale_has(int scale, int root, int key);

struct PitchEvent { std::uint32_t sample; std::int32_t id; double hz; };
struct PitchStream { std::int32_t id; const float* hz; };   // one value per sample; NaN where the note has none

class GlideVoices {
 public:
  GlideVoices();   // every setting at its default
  static constexpr int kNotes = 64;      // followed at once; past it the oldest released note, else the oldest, stops
  static constexpr int kStreams = 64;    // note ids moving in one span
  static constexpr int kTick = 16;       // samples between evaluations (GlideCore's control rate)

  void prepare(double sample_rate, int max_block);   // allocates; everything below does not
  void reset();   // forgets every note and the pedals (a fresh engine's are up), keeps the settings and the bends

  // A span: begin, its events in time order, finish. Between spans only set(), voice_taken, voice_freed, skip and reset().
  void begin();
  void finish(std::uint32_t frames);
  void skip(std::uint64_t frames);   // a stretch the silent engine skips: only time passes, and there is no output
  bool set(int param, double value, std::uint32_t sample = 0);   // false: not a parameter, or not finite
  double get(int param) const { return param >= 0 && param < kGlideParams ? values_[param] : 0; }
  void note_on(std::uint32_t sample, std::int32_t id, int channel, int key);
  void note_off(std::uint32_t sample, std::int32_t id, int channel, int key);   // -1 matches any, as CLAP's do
  void tuning(std::uint32_t sample, std::int32_t id, int channel, int key, double semitones);
  void bend(std::uint32_t sample, int channel, double amount);   // -1 to 1, times the range
  void pedal(std::uint32_t sample, int channel, bool down);
  void all_notes_off(std::uint32_t sample);
  void all_sound_off(std::uint32_t sample);
  // The engine's lifecycle (VO-10), between spans.
  void voice_taken(std::int32_t id);   // its fade still sounds: it keeps travelling, but no longer rings
  void voice_freed(std::int32_t id);

  // The finished span's output, valid until the next begin().
  const std::vector<PitchEvent>& events() const { return events_; }
  const std::vector<PitchStream>& streams() const { return streams_; }

  // Read by the test: what was computed, and anything refused for want of room (never silent).
  struct Counts { std::uint64_t ticks = 0, pows = 0, samples = 0, dropped = 0; };
  const Counts& counts() const { return counts_; }

 private:
  struct Travel {
    explicit Travel(double rate) : law(rate, false), snap(rate, false) {}
    hypersaw::GlideCore law, snap;   // two: the snap reads the law's output, whose value GlideCore hides once snapped
    double target = 0, y = 0;        // y: the law's pitch at `to`
    double from = 0, to = 0;         // the emitted pitch at this interval's ends, semitones
    double hz = 0, hz_to = 0, ratio = 1;
    int phase = 0;
    bool moving = false, done = false, snapped = false;
  };
  struct Note {
    explicit Note(double rate) : travel(rate) {}
    Travel travel;
    std::int32_t id = -1;
    int key = 0, channel = 0, stream = -1;
    double tuning = 0, factor = 1, sent = 0;
    bool live = false, held = false, taken = false;   // taken: the engine has had a pitch from us
    std::uint64_t born = 0, ends = ~std::uint64_t(0);
  };
  struct Key { std::int32_t id; int channel, key; double tuning; bool taken; };

  void to_sample(std::uint32_t sample);
  void render(Note& n, std::uint32_t at, std::uint32_t count);
  void tick(Travel& t);
  double snapped(Travel& t, double y);
  void place(Travel& t, double at, double target);
  void rest(Travel& t, double at);
  double now(const Travel& t) const;
  double bend_of(const Note& n) const;
  double on_top(const Note& n) const;   // bend and tuning, semitones
  double rest_hz(const Note& n) const;
  void refactor(Note& n);
  void settle(Note& n, std::uint32_t at);
  void announce(Note& n, std::uint32_t at);
  void emit(std::uint32_t at, std::int32_t id, double hz);
  Note* slot();
  bool gate() const;
  static bool sounds(const Note& n) { return n.live && n.ends == ~std::uint64_t(0); }   // not a stolen note's fade
  bool strike();
  bool start_of(int key, bool leads, double& from) const;
  void struck(int key);
  void poly_on(std::uint32_t sample, std::int32_t id, int channel, int key);
  void mono_on(std::uint32_t sample, std::int32_t id, int channel, int key);
  void mono_sound(std::uint32_t sample, const Key& k);
  void mono_back(std::uint32_t sample);
  void retarget(Travel& t, double target, double shift);
  void apply_settings();
  bool is_mono() const { return values_[kMode] > 0; }
  bool travels() const { return values_[kLaw] > 0; }

  double rate_ = 48000, control_ = 3000;
  std::uint32_t max_block_ = 0, cursor_ = 0;
  bool open_ = false, resettle_ = false;   // resettle_: a bend range set between spans is heard at the next one's start
  std::uint64_t clock_ = 0;      // samples since reset
  double values_[kGlideParams] = {};
  hypersaw::GlideCore::Params law_, snap_;
  std::vector<Note> notes_, mono_;   // mono_: one, a vector only because GlideCore needs its rate to exist
  Key keys_[kNotes];
  int n_keys_ = 0;
  double bend_[16] = {};
  bool pedal_[16] = {};
  // GUI-92's note groups
  static constexpr int kGroup = 16;
  int before_[kGroup] = {}, group_[kGroup] = {}, n_before_ = 0, n_group_ = 0;
  std::uint64_t last_on_ = 0, born_ = 0;
  bool any_yet_ = false, group_glides_ = false;
  int last_key_ = 60, last_note_ = -1;
  std::vector<PitchEvent> events_;
  std::vector<PitchStream> streams_;
  std::vector<float> buffer_;
  Counts counts_;
};

}  // namespace preview
