#pragma once
// horde's mapping core: one table of routes from modulation sources to targets, with the four LFOs built in (ADR-425 R1,
// SPEC-ENGINE Appendix E, ADR-439). Host-free: no plug-in, engine or rack types, nothing allocated after prepare().
// tools/mapping_check.cpp is its test; tools/mapping/render.cpp plays it through the real engine.
//
// THE RULES, and where they come from.
// - A route is one (source, target) pair, at most 64 of them (MS-16, MS-18). Each morph corner holds its own instance of
//   it: a depth in [0, 1], a polarity (unipolar, bipolar, inverse, Control) and a curve (linear, exponential,
//   logarithmic), and a Control's two ends (MS-13 to MS-15, GUI-17, GUI-52). An absent instance adds nothing there.
// - An instance's weight is its corner's: the morph's four weights under Blend and Stepped, the target's own quantum pick
//   under Quantum, each through a one-pole of the morph's glide time (MS-24, MS-25). A target that belongs to a source or
//   an FX slot counts only the corners where that is on (MO-26, MO-29).
// - A target hears clamp(keep x its own value + add, 0, 1) in v (MS-20). keep is 1 unless a Control route acts.
// - Never the morph position (ADR-425 R2): add() refuses it.
// - A modulator's own settings are targets, read one control interval late, so a loop can't run away (MS-34, MS-35). A
//   route may also move another route's depth, one level deep (MS-17).
// - A route onto a start phase is read from the note's own starting sources when the note strikes the wave. A free wave
//   (neither synced nor retriggered) reads its start phase at a load only, so there such a route does nothing (LF-5).
// - A per-note source on a target the whole instrument shares reads the newest held note (MS-46).
//
// WHEN VALUES MOVE, and what smooths them (the "no clicks" answer).
// - Every value is read at the engine's control tick, round(rate / 1500) samples, and held until the next one. The engine
//   ramps each offset in a straight line across one tick (PA-3), so an LFO at its fastest 40 Hz is a 37-point polyline.
// - A stepped input (velocity in legato, key, the wheels, pressure, MPE, macros) glides to its value by PA-1's law, two
//   6 ms poles in series: a 7-bit wheel would otherwise step 1,500 times a second at most and zip.
// - An EDIT to the table adds what it moved a target by, at that tick, to a remainder that dies away by the same law. The
//   target goes on moving under it, so edits at every tick (a depth being dragged) lag by about 12 ms and freeze nothing.
//   An LFO setting that flips, and a shape redrawn or morphed, do the same to that LFO's own output. The continuous
//   settings (rate, travel, spring) need nothing: the wave carries on from where it is, so a host may automate them.
// - A new note starts AT its values: note_on() returns its offsets for its own first sample.
// - An LFO that jumps (two points drawn at one time, a last level that isn't the first, sample and hold with no travel, a
//   retrigger, a locate) glides over the jump by the same law, and so does a shared target passing from one newest note
//   to the next. In one tick (0.67 ms) those edges click on a level or a table position (render.cpp measures it). The
//   cost: a square's edges take about 15 ms, so above roughly 20 Hz it rounds off. SPEC-ENGINE E rules nothing here;
//   this is the brief's "no clicks".
// - A rise is played as drawn, or a plucked envelope would lose its attack. Only one over within a tick, which can't be
//   heard as drawn, counts as a step and glides; in envelope mode not even that. A rise of a tick or two can click on a
//   level, so a page that wants a square should put its two points at one time.
// - Left as it is: the default sine is the lab's five points, which have corners at its peaks. At 40 Hz on a level swung
//   over 26 dB the click detector hears those corners, ticks or no ticks; at 3 to 6 Hz it hears nothing.
// Block size never matters: nothing here knows it. Randomness is mulberry32, keyed by purpose and seed (MS-5).
//
// WIRING PLAN for preview_plugin.cpp (nothing there is changed by this file).
// 1. Build: tools/mapping/mapping.cpp in every target that compiles preview_plugin.cpp, tools/ on their include path.
// 2. Slot holds a mapping::Mapping. build_slot: prepare(sample_rate), then the patch: set_lfo, set_shape, set_seed,
//    set_routes, set_macro, set_morph, reset(). A slot's engine clock starts at 0 and so does this one.
// 3. Delete Target, octave_in_v, kMaxTargets, kMaxRouteKeys, Slot::targets/n_targets/key_id/n_keys/env_velocity/counter/
//    last and play_routes. A bank route becomes routes in the table: ENV 2 or 3 to its key at depth |octaves x
//    octave_in_v|, inverse when that is negative, in all four corners. Today's routes multiply by the envelope's velocity
//    row a (1 - a + a x velocity); the ruled source is the level before it (X58), so store depth x (1 - a) and add a
//    depth wire from velocity at depth x a: the same sound (mapping_check holds it).
// 4. render(): `routed` becomes map.active(), so a patch with no routes takes today's path, whole blocks and all. In
//    PA-3's order, as now: the span's first-sample events, then at clock % ci == 0 tick(clock, voices, n), then the rest.
//    voices: observe_voice of every sounding voice -> VoiceIn (held = held || sustained). The idle path calls skip() where
//    it calls engine->skip(), so an LFO keeps its place in silence whatever the block size.
// 5. Offsets -> events: Engine -> VoiceOffset {note_id (-1: every voice), param_id = target, value = add}. The engine has
//    no Control input yet, so until ENGINE NEEDS 2 send add - (1 - keep) x param_v(target). Fx -> the rack (needs 3).
//    A tick can send one a target and voice: 64 x 16 at the default polyphony, so kMaxEvents grows to 8,192.
// 6. translate(), each with clock + sample: NoteOn -> note_on, its offsets pushed right after the NoteOn event (right
//    before it once ENGINE NEEDS 1 is in); NoteOff -> note_off with its velocity; Tuning, Pressure, Brightness
//    expressions -> expression, whose offsets are pushed too; 0xD0 -> pressure; CC 1 -> wheel; 0xE0 -> bend (in MPE, the
//    master channel's only). How a note starts: poly Fresh; mono with Retrigger on Rerun when a voice sounds; every other
//    note in mono or legato over a sounding voice Continue. The process transport -> transport().
// 7. LFO rows marked `host`, and the macros, are host parameters: set_param -> set_lfo / set_macro at the span they fall
//    in. The routes, shapes and other rows change by page messages: the main thread edits a Routes, the audio thread
//    takes a copy with set_routes (13 KB, no allocation).
// 8. set_morph when the position or a D.2 setting moves, with the weights from corner_weights(x, y) until ENGINE NEEDS 4.
//    set_on_corners for the five sources' switches (Group) and each FX slot's when a corner's switch changes.
// 9. set_release: ENV 1's release and curve (or whichever envelope osc 1 follows), for an LFO in envelope mode.
//
// ENGINE NEEDS (engine 43e82e3; the numbers above). render.cpp measured 1, 5 and 6.
// 1. A note's offsets at its first sample (MS-42, PA-2). Today an offset sent with a note-on waits for the next control
//    tick and ramps in from 0, so a note sounds up to 2 ticks (1.3 ms) unmodulated, and one that takes a waiting voice
//    loses it. Smallest change: the Allocator keeps an offset sent before its note's voice starts, as it already keeps an
//    early pitch or pan, and start_voice puts it in place before Voice::start reads the settings. engine_first_sample.patch
//    is that change, tried: 59 lines in voice/allocator and voice/voice, 12 KB. A note's velocity on its table position
//    against the position set by hand: 13 dB down over the first 5 ms without it, 136 dB down with it.
// 2. A Control input per voice and key (PA-2's q): VoiceOffset with a second value `keep`, multiplying the glided value.
// 3. The rack: a per-key modulation pair (add, keep), laid over the stored value in send_values and never stored, and
//    process() called on spans that end at the control tick while a rack target is routed, or its rate is the host's block.
// 4. The resolver: a read of the weights it used at its last resolution (its w_, which holds Stepped's held position).
// 5. Cost: the first offset on a voice adds about 800 instructions a sample to it, half as much again as the voice itself.
//    with_own() rebuilds the voice's whole context at every visit in a tick; built once a tick and kept, as the shared one
//    now is, it should cost much less (not measured). Today's bank routes already pay it.
// 6. Cost: observe_voice fills the whole VoiceView, about 6,000 instructions a voice a tick, for the four envelope levels,
//    the counter and the flags. A read of just those would do.
//
// SAVED, in the shell's document as a `mod` member (MS-36), never the engine's:
//   routes: [{source: source_row().id, target: its key, or another route's "source>target", corners: {A..D: {depth,
//   polarity, curve, lo, hi}}}], lfo: [{every row() key: four corner values in the row's unit, points: [{id, t, y, u, four
//   each}], seed}], macro: eight values, randomSeed. Never saved: phases, draws, offsets.
// NEW PARAMETERS: row() below, the same shape as glide_row(): 17 rows per LFO, `host` marking the ones that are host
// parameters (MS-40), then the eight macros. triplet and dotted only choose which divisions the menu lists.
// Host ids: their own append-only block below 0xB00000.
//
// NOT HERE: the two refusing loop settings (MS-30; this is its default, allow one step late); Quantize on pitch routes
// (MS-22); the engine path's per-sample routes (MS-41: everything here is control rate); the swarm's R, psi, onset and
// gravity and CLAP's vibrato and expression as sources; the erosion flag (MS-44); per-key morph modes, count 2, pins and
// locks on an LFO's rows; a source's landing (MO-26 (4)). After 1.0 (ADR-439): the intent bus, ORBITAL, the Kuramoto LFO,
// the 2-D random.
#include <cmath>
#include <cstdint>
#include <vector>

namespace mapping {

constexpr int kRoutes = 64, kCorners = 4, kLfos = 4, kMacros = 8, kVoices = 64, kPoints = 32;

// ---- sources ------------------------------------------------------------------------------------------------------------
enum Source : std::uint8_t {
  kEnv1, kEnv2, kEnv3, kEnv4, kVelocity, kKey, kPressure, kMpePressure, kMpeSlide, kMpeBend, kMpeLift, kRandom,
  kLfo1, kLfo2, kLfo3, kLfo4, kWheel, kBend, kMacro1, kMacro8 = kMacro1 + kMacros - 1, kSources
};
// Not a source of its own: what velocity is to an envelope's route whose depth it moves. That is the envelope's velocity
// row (VO-8) as a route, so it keeps the strike's velocity through a legato change, as the envelope does; `vel` anywhere
// else follows the newest held note.
constexpr int kStruck = kSources, kRead = kSources + 1;
struct SourceRow {
  const char* id;
  const char* label;
  bool per_note;   // an LFO's is its Voice setting's
  bool bipolar;    // the polarity a new route starts at (MS-8)
};
const SourceRow& source_row(int source);

// ---- the parameters -----------------------------------------------------------------------------------------------------
enum LfoParam : int {
  kVoice, kShape, kSmooth, kTravel, kTravelTime, kTravelRate, kSpringHz, kSpringZeta, kStrike, kRate, kSync, kDivision,
  kTriplet, kDotted, kRetrig, kPhase, kEnvMode, kLfoParams
};
constexpr int kParams = kLfos * kLfoParams + kMacros;
struct Row {
  const char* key;
  const char* label;
  double lo, hi, def;
  bool stepped, log;
  const char* unit;
  const char* options;   // a stepped row's, comma separated
  bool host;             // a host parameter (MS-40)
  bool target;           // continuous: a route may move it, and the morph blends it; the others flip (MS-27)
};
const Row& row(int param);   // lfo * kLfoParams + LfoParam, then the macros
double to_v(const Row& r, double value);
double from_v(const Row& r, double v);

struct Shape {   // LF-6: a drawn cycle, one point list, each corner its own time (cycles, the first at 0), level and bend
  struct Point { std::uint32_t id = 0; double t[kCorners] = {}, y[kCorners] = {}, u[kCorners] = {}; };
  int n = 0;
  Point p[kPoints];
};
Shape sine_shape();   // the lab's five points

// ---- routes -------------------------------------------------------------------------------------------------------------
enum class Polarity : std::uint8_t { Unipolar, Bipolar, Inverse, Control };
enum class Curve : std::uint8_t { Linear, Exponential, Logarithmic };
enum class Kind : std::uint8_t { Engine, Fx, Lfo, Depth };
enum Group : std::int8_t { kNoGroup = -1, kOsc1, kOsc2, kOsc3, kSub, kNoise, kSlot1 };   // what an on switch belongs to; FX slots from kSlot1
struct Target {
  Kind kind = Kind::Engine;
  std::uint32_t id = 0;   // Engine: the manifest id. Fx: the rack's host id. Lfo: a row() index. Depth: a route's uid
  std::int8_t group = kNoGroup;   // for set_on_corners
  char key[48] = {};      // its stable key: names it in a save and keys its quantum pick
};
Target engine_target(std::uint32_t id, const char* key);   // the shell offers continuous per-voice rows only (MS-12)
Target fx_target(std::uint32_t host_id, const char* key, int slot);
Target lfo_target(int lfo, int param);
Target depth_target(std::uint32_t uid);

struct Instance {
  bool on = false;
  Polarity polarity = Polarity::Unipolar;
  Curve curve = Curve::Linear;
  double depth = 0.25;     // MS-13's new route
  double lo = 0, hi = 1;   // Control
};
struct Route {
  std::uint32_t uid = 0;
  std::uint8_t source = 0;
  Target target;
  Instance corner[kCorners];
};
enum class Refusal : std::uint8_t { None, Full, Exists, MorphPosition, BadSource, BadTarget, NestedDepth, SecondControl, BadValue, NoRoute };
const char* refusal_text(Refusal r);

// The table, edited on any one thread and handed to the audio thread as a copy. Plain data: no allocation, trivially copied.
class Routes {
 public:
  // A new route in the given corners (bits), at MS-13's defaults; a pair another corner already holds gains the corner.
  Refusal add(int source, const Target& target, unsigned corners = 15, std::uint32_t* uid = nullptr);
  Refusal set(std::uint32_t uid, int corner, const Instance& instance);   // corner -1: all four
  Refusal remove(std::uint32_t uid, int corner = -1);   // a route with no corner left goes, and its depth wires with it
  const Route* find(std::uint32_t uid) const;
  int size() const { return n_; }
  const Route& operator[](int i) const { return r_[i]; }

 private:
  int n_ = 0;
  std::uint32_t next_ = 1;
  Route r_[kRoutes];
};

// ---- the morph and the transport ----------------------------------------------------------------------------------------
enum class MorphLaw : std::uint8_t { Blend, Quantum, Stepped };
struct Morph {   // D.2; w is the corner weights the law reads (MO-4), at the held position under Stepped
  bool on = false;
  int audible = 0;
  MorphLaw law = MorphLaw::Quantum;
  double w[kCorners] = {1, 0, 0, 0};
  double temperature = 1, cohesion = 0.3;
  std::uint32_t seed = 1024;
  double glide = 0.008;
};
void corner_weights(double x, double y, double w[kCorners]);
int quantum_pick(const char* key, const Morph& m, unsigned corners = 15);   // MO-7, no latch

struct Transport { double tempo = 120; int num = 4, den = 4; double quarters = 0; bool playing = false; };

// ---- the core -----------------------------------------------------------------------------------------------------------
struct Offset {
  Kind kind;              // Engine or Fx
  std::int32_t note_id;   // -1: every voice
  std::uint32_t target;
  double add, keep;       // the target hears clamp(keep x its value + add) in v
};
using Offsets = std::vector<Offset>;
struct VoiceIn {   // one sounding engine voice, as it stands at the tick
  int voice = 0;
  std::int32_t note_id = -1;
  int channel = 0, key = 60;
  double velocity = 0;
  std::uint64_t counter = 0;   // the engine's note counter: a new one is a fresh start, which cleared its offsets (PA-2)
  bool held = false;           // key or pedal
  double env[4] = {};          // before velocity (X58)
};
enum class Start : std::uint8_t { Fresh, Rerun, Continue };   // Rerun: a fresh start whose envelopes go on from where they are
enum class Expression : std::uint8_t { Tuning, Pressure, Slide };

class Mapping {
 public:
  Mapping();
  void prepare(double sample_rate);   // allocates; everything below does not
  void reset(std::uint64_t at = 0);   // a load: every phase and note forgotten, every glide at its end; the settings stay
  int interval() const { return ci_; }
  // False: nothing is routed and nothing is dying away. The shell then skips tick() and its span splits altogether.
  bool active() const { return n_slots_ > 0 || dirty_; }

  // The patch. Between ticks; smoothed as the header says.
  void set_routes(const Routes& r);
  bool set_lfo(int lfo, int param, double value, int corner = -1);   // in the row's unit; clamped; false: refused
  double lfo_value(int lfo, int param, int corner) const;
  bool set_shape(int lfo, const Shape& s);
  void set_seed(int lfo, std::uint32_t seed);   // lfo kLfos: the per-note random's
  void set_macro(int i, double v);
  void set_morph(const Morph& m);
  void set_on_corners(int group, unsigned corners);   // bit c: the source or slot is on in corner c
  void set_release(double seconds, double curve);     // for envelope mode's note-off (LF-13)
  void set_mpe_range(double semitones) { mpe_range_ = semitones > 0 ? semitones : 48; }   // X75

  // Events, in time order, at the engine's absolute sample.
  const Offsets& note_on(std::uint64_t at, std::int32_t id, int channel, int key, double velocity, Start start = Start::Fresh);
  void note_off(std::uint64_t at, std::int32_t id, int channel, int key, double velocity);   // -1 matches any
  const Offsets& expression(std::uint64_t at, std::int32_t id, int channel, int key, Expression e, double value);
  void pressure(int channel, double v);
  void wheel(double v);
  void bend(double v);   // -1 to 1
  void transport(std::uint64_t at, const Transport& t);

  // A control tick: at % interval() == 0. The offsets that changed, for this sample.
  const Offsets& tick(std::uint64_t at, const VoiceIn* voices, int n);
  void skip(std::uint64_t from, std::uint64_t frames);   // a silent stretch: its ticks, with no voices; read heard() after it

  // Read by the page and the test.
  double shared_value(int source) const { return s_[source]; }
  bool voice_value(int voice, int source, double& s) const;
  double lfo_position(int lfo) const { return run_[lfo].p; }   // cycles
  bool heard(Kind kind, std::uint32_t id, double& add, double& keep) const;   // a shared target's
  struct Counts { std::uint64_t dropped_notes = 0, dropped_offsets = 0, cut_targets = 0, refused = 0; };
  const Counts& counts() const { return counts_; }

 private:
  static constexpr int kSlots = 128;     // targets live or dying away: a whole new table while the old one fades
  static constexpr int kBodies = 96;     // the engine's 64 voices, and notes whose voice hasn't been seen yet
  static constexpr int kNotes = 128;
  static constexpr int kMoved = 6;       // an LFO's continuous rows
  static constexpr int kSmoothed = 7;    // kVelocity to kMpeLift
  struct Rest {   // what is left of a jump: PA-1's two poles in series, and jumps add up
    double e1 = 0, e2 = 0;
    void jump(double by) { e1 += by, e2 += by; }
    void step(double p, double h);
    bool none() const { return e1 == 0 && e2 == 0; }
  };
  struct Smooth {
    double target = 0;
    Rest rest;
    double value() const { return target + rest.e2; }
    void set(double v) { target = v, rest = {}; }
    void to(double v) { rest.jump(target - v), target = v; }
  };
  struct Mix {   // one key's corner weights: its targets t, and k gliding to them (MS-25)
    std::uint32_t purpose = 0;   // the draw's hash before the seed
    double g[kCorners] = {};
    double t[kCorners] = {1, 0, 0, 0}, k[kCorners] = {1, 0, 0, 0};
    int held = -1, group = -1;
    std::uint32_t seed = 0;
    bool drawn = false;          // g holds the draws of `seed`
  };
  struct Live { double at[kMoved] = {}; };   // the continuous rows in their units, the phase in cycles
  struct Lfo {
    double v[kLfoParams][kCorners] = {};   // the patch, in v
    std::uint32_t seed = 0;
    Shape shape;
    Mix mix[kLfoParams], point[kPoints];
    // As resolved for the current interval
    bool used = false, per_note = false, sync = false, struck = false, env = false, fresh = true;
    int kind = 0, smooth = 0, travel = 0, strike = 0;
    double length = 1;            // a cycle, in quarter notes
    double base[kMoved] = {};     // v
    Live rest;                    // the same with no route on them
    int n = 0;                    // the shape as heard, in time order
    double t[kPoints] = {}, y[kPoints] = {}, c[kPoints] = {}, den[kPoints] = {};
    double turn = 0, quickest = 2;   // the step from its last level back to its first; its shortest rise that could be a step
    int slot[kMoved] = {};        // the target slot moving each row, or -1
  };
  struct Run {   // one playing LFO
    double p = 0, p0 = 0, inc = 0;   // cycles: now; at the anchor; per sample
    std::uint64_t at = 0, n0 = 0;    // now; the anchor
    std::int64_t k = 0, last = 0;    // the cycle; envelope mode's only one
    std::uint32_t base = 0, hash = 0;   // draw(k) = base + k of this stream
    double y = 0, y0 = 0, tau = 0, speed = 0;   // the output; where this cycle's travel began and how far along it is; the spring's speed
    bool released = false, on_song = false;
    double from = 0, tail = 0;       // envelope mode: the value at the note-off, and how far along the release is
  };
  struct Cycle {   // one cycle of a random wave: a + x (b + x (c + x d)), or a cosine from a to a + b
    double a = 0, b = 0, c = 0, d = 0;
    bool cosine = false, cubic = false;
    double at(double x) const;
  };
  struct Note {
    bool live = false, held = false, begun = false;
    std::int32_t id = -1;
    int channel = 0, key = 60;
    double velocity = 0, pressure = 0, slide = 0, tuning = 0, lift = 0;
    std::uint64_t at = 0;
  };
  struct Body {   // what one voice modulates
    bool live = false, held = false, fresh = false, seen = false;
    int voice = -1;
    std::int32_t id = -1;
    int note = -1;
    std::uint64_t counter = 0, n = 0, start = 0;
    double s[kRead] = {};
    Smooth in[kSmoothed];
    Run run[kLfos];
    Rest glide[kLfos];             // over its own LFOs' jumps, or from its own to the shared one
    double add[kSlots], keep[kSlots];
    Rest rest_add[kSlots], rest_keep[kSlots];
  };
  struct Slot {
    bool live = false, dying = false;
    bool per_voice = false, per_note = false;   // one value per voice; and one that differs between voices
    Target t;
    Mix mix;
    int first = 0, count = 0;           // its terms
    int first_route = 0, routes = 0;    // its routes, in order_
    bool wired = false;                 // one of them has depth wires
    double add = 0, keep = 1;           // a shared value, or the one last sent to every voice
    Rest rest_add, rest_keep;
    bool settling = false;              // an edit is still dying away, here or in some voice
    bool told = false;
  };
  struct Raw { double add = 0, keep = 1; };
  struct Term { std::uint8_t source; Polarity polarity; Curve curve; double a, b, w; };   // Control: w (a + b c(s))

  void rebuild();
  void collect_terms();
  int slot_for(const Target& t);
  void retarget(Mix& m, bool structural, bool snap);
  bool glide(Mix& m) const;   // false: at rest
  void retarget_lfo(Lfo& l, bool snap);
  void step_morph(bool snap);
  void resolve_lfos(std::uint64_t at);
  bool resolve_shape(Lfo& l);   // true: it changed
  Live live(const Lfo& l, const Body* b) const;
  bool on_song(const Lfo& l) const { return l.sync && !l.struck; }
  double song(std::uint64_t at) const { return song_ + double(at - song_at_) * quarters_; }
  double phase(const Lfo& l, const Run& r, const Live& v, std::uint64_t at) const;
  Cycle cycle(const Lfo& l, const Run& r, std::int64_t k) const;
  double raw(const Lfo& l, const Run& r, std::int64_t k, double x) const;
  double shape_at(const Lfo& l, double x) const;
  double stepped(const Lfo& l, double x, double least) const;
  void place(const Lfo& l, const Run& r, double p, std::int64_t& k, double& x) const;
  std::uint64_t first_past(const Lfo& l, const Run& r, const Live& v, std::int64_t k, std::uint64_t from, std::uint64_t to) const;
  void anchor(const Lfo& l, Run& r, const Live& v) const;
  double start_phase(const Lfo& l, const double* sources) const;
  void begin(const Lfo& l, Run& r, const Live& v, std::uint64_t at, double p, std::uint32_t hash) const;
  void begin_shared(int n, std::uint64_t at);
  void begin_note(int n, Body& b, std::uint64_t at) const;
  double advance(const Lfo& l, Run& r, const Live& v, std::uint64_t to) const;   // by how much the output jumped on the way
  void follow(const Lfo& l, Run& r, const Live& v, std::uint64_t to) const;
  void strike(const Lfo& l, Run& r, double phase, std::uint64_t at, bool again) const;
  void strike_shared(int n, double phase, std::uint64_t at, bool again);
  void relevel(const Lfo& l, Run& r, Rest& rest, const Live& v, std::uint64_t at) const;
  void relevel(int n, std::uint64_t at);
  double level(const Run& r) const;
  void advance_shared(std::uint64_t to);
  void advance_all(std::uint64_t to);
  bool per_note(int source) const;
  void eval(const Slot& s, const double* v, double& add, double& keep) const;
  void emit(const Slot& s, std::int32_t id, double add, double keep);
  void start_body(Body& b, int note, std::uint64_t at, Start start);
  void start_lfos(Body& b, std::uint64_t at, bool strikes, bool again);
  void note_inputs(const Note& n, double to[kSmoothed]) const;
  void read_inputs(Body& b, bool jump);
  void start_values(Body& b);
  int note_of(std::int32_t id) const;
  int make_note(std::int32_t id, std::uint64_t at);
  int make_body();
  Body* bind(const VoiceIn& v, std::uint64_t at);
  void clear_slot(int k);
  void keep_raw();

  double rate_ = 48000;
  int ci_ = 32;
  double pole_ = 0, span_ = 0;   // PA-1's coefficients over one tick
  Routes routes_, asked_;        // the table being played, and the next tick's
  Lfo lfo_[kLfos];
  Run run_[kLfos];
  std::uint32_t random_seed_ = 1;
  Smooth in_[2 + kMacros];       // the wheel, the bend, the macros
  double channel_pressure_[16] = {}, channel_[16][3] = {};   // the last expression sent to a whole channel, which its next note starts at
  Morph morph_;
  double log_w_[kCorners] = {}, shared_draw_[kCorners] = {};
  unsigned on_[64];              // per group, the corners it is on in
  double release_ = 0.28, release_curve_ = 1, mpe_range_ = 48;
  double song_ = 0, quarters_ = 0;
  std::uint64_t song_at_ = 0;
  Transport transport_;

  double s_[kRead] = {};      // the shared sources, and the newest held note's for the others
  double last_[kWheel] = {};     // the newest note's own, without lead_
  Rest lead_[kWheel];            // from one newest note to the next; a shared LFO's own jumps
  std::uint64_t leader_ = 0;     // whose values those are
  Slot slot_[kSlots];
  int n_slots_ = 0;              // live or dying
  Term term_[kRoutes * kCorners];
  std::int16_t slot_of_[kRoutes], order_[kRoutes], parent_[kRoutes];   // a route's slot, or -1; the routes by slot; a wire's route
  int n_ordered_ = 0;
  bool wired_[kRoutes] = {};     // a wire moves it
  bool gliding_ = false, morphed_ = false, dirty_ = true, resolve_ = true;
  unsigned begun_ = 0;           // the LFOs that began at this tick
  bool apart_ = false;           // some voice still glides from an LFO of its own to the shared one
  Target cut_[kSlots];
  int n_cut_ = 0;

  std::vector<Note> notes_;
  std::vector<Body> bodies_;
  std::vector<Raw> raw_;         // at an edit: what every body, then the instrument, was given just before it
  int of_voice_[kVoices];
  std::uint64_t starts_ = 0;
  int held_ = 0, sounding_ = 0;  // voices at the last tick
  Offsets out_;
  Counts counts_;
};

}  // namespace mapping
