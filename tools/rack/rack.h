#pragma once
// The rack (ROADMAP B714; SPEC-ENGINE RC-5; the rack-slot contract's RS-3 to RS-4): every slot of a SlotTable as a
// live module on one serial chain, in -> fx/1 -> fx/2 -> ... -> out, in the table's order. One instance per shell
// instance. S3 replaces the fixed chain with routing_core.h's crosspoint; nothing here assumes a module.
// The order is the table's `chain`, lowest first, never the slot numbers.
//
// What it does, and the rule behind each:
// - TRUE BYPASS (RC-5.2, ADR-411 r2). A slot whose switch is off is not touched at all: not its module, not its I/O
//   gains, not even a read of the buffers. Settled off is bit-identical to no module.
// - I/O GAINS (RS-4.6, RS-4.7). A module that declares io.inGain and io.outGain owns them (they are its parameters);
//   for any other the slot applies an identical pair, +-24 dB, gliding linearly over kGainGlideBoundS and opening at
//   the saved gain. Never both.
// - SWITCH ON, SWITCH OFF (RC-5.2). A slot turned on sends every value, then resets its module, so it starts cleared with
//   every value landed; its input opens over kSwitchFadeS (so nothing it echoes later starts on a step), then its output
//   takes its input's place over as long again, an equal-gain crossfade. Turned off it gives it back the same way, its
//   module running until the fade is over. A slot that starts at a host's reset, at a patch load or over silence has no
//   fade: the caller's own crossfade, or the silence, covers that boundary.
// - A PATCH LOAD (S2; RS-6.6, RS-6.7, RS-6.15). Staged off the audio thread (chunk.h's stage: parsed, validated and
//   clamped into a fixed-size Staged), then adopted by ONE call at one block boundary (adopt): every switch and key at
//   once, and every slot on after it starts cleared, as a switch-on does. So a load never leaves the rack half-loaded
//   across a boundary, and its values land with no ramp; what a slot had rings no further (X115 (a): the levels reset
//   at a load; a load's old audio ends in place). A DAW's state restore is not a patch load: chunk.h's apply.
// - IDLE CUT (critic finding 4, one rule for every module). An on slot runs while the time since its input last held a
//   non-zero sample is under its DECLARED tail, asked again every 512 samples of silence (a tail may change,
//   TailDecl::may_change), counted from the sound and not from the caller's blocks, so their size changes nothing. After it, the slot is skipped and passes its input, which is zeros, so its output is exact zero; a module whose
//   tail is honest loses nothing. The rule is the same on the shell's idle path and its sounding path.
// - VALUES. Every key is stored in its module's units (law.h). The audio thread sends a key to setParam only when it
//   changed, once a process call; the module's own smoothing is the only smoothing (RS-4.2).
// - MODULATION (set_mod). A pair (add, keep) per key, laid over the stored value as it is sent: v = keep x v + add. It is
//   never stored, so a save, the host and the page see the user's own value. process() may be called on spans of any
//   length: a caller that modulates ends its spans where the values change, and its spans change nothing else.
// - THE MASTER STAGE (B438; SPEC-ENGINE OU-1). At most one row, after every slot and outside them: process() never runs
//   it, process_master() does, so the caller can judge the sound before it is held down. It always runs, so its latency
//   never changes under a host; its switch is its module's own key. It belongs to the device, not to the sound: a patch
//   load leaves it as it is, and only a state restore sets it.
// - GUARD (RS-7.9, Blind-Spot Armor: latch and report, never clamp silently). A non-finite sample out of a module is
//   counted, latched on its slot and replaced by 0 before the next slot hears it; the counts are readable.
// - FLUSH-TO-ZERO (B660's subnormal rule, now the caller's). process() must run under horde2::underFlushToZero, as the
//   engine's render does: a module's long silent tail otherwise decays through subnormals. The rack can't see a
//   subnormal its modules hold, so it checks the cause instead: each block a slot runs its module with the FP control
//   word's flush bits off is counted and latched on the slot (SlotMeters::unflushed), and the test plug-in's smoke holds
//   the count at 0 against a build that calls the rack outside the scope.
// Real time: process() allocates nothing, takes no lock and makes no call into the system; everything it touches is
// sized at prepare(), which runs on the main thread (a module may allocate there: tens of MiB, for a reverb).
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "rack/patch_host.h"
#include "rack/slot_table.h"

namespace admission { class Module; }

namespace rack {

constexpr std::uint32_t kMaxBlock = 4096;          // the engine's (DT-2): process() runs longer blocks in pieces
constexpr double kGainGlideBoundS = 0.020;         // RS-4.6's slot gain ramp, in seconds (ADR-009)
constexpr double kSwitchFadeS = 0.020;             // each of RC-5.2's two fades at a slot's switch, in seconds

// A patch load's FX, staged (RS-6.6): every slot's switch, and every key in its module's units with the host value that
// names them, already clamped, or `keep`: left at whatever it holds when the load is adopted (a Device key, RS-4.5), so
// a host's automation of it between the staging and the boundary is not undone. Plain data of a fixed size, built on
// the main thread, so the audio thread adopts it whole with no allocation. Slots and keys are the table's indices.
// But for `patch`: a slot whose module plays a whole patch of its own changes to another module, already playing the
// load's (patch_host.h). The adoption leaves the one before here, and the main thread deletes it with the load, or
// sooner by drop_modules. A copy has the texts alone: it is for a save. Adopted once; a second time moves the values only.
struct Staged {
  struct Patch {
    std::unique_ptr<admission::Module> module;   // null: not built (build_patches), the slot's own plays it after a service
    double rate = 0;
    std::unique_ptr<PatchSeat> seat;             // null once adopted
    Patch();
    Patch(const Patch& from);
    Patch(Patch&&) noexcept;
    ~Patch();
  };
  mutable Patch patch[kMaxSlots];
  void drop_modules();   // main thread, once the audio thread has adopted it or never will
  bool on[kMaxSlots] = {};
  double units[kMaxSlots][kMaxKeys] = {};
  double host[kMaxSlots][kMaxKeys] = {};
  bool keep[kMaxSlots][kMaxKeys] = {};
  // The rack's count of state restores when this was staged (chunk.h's stage sets it): a restore after the staging
  // makes the load stale, and adopt refuses it, so an older patch never lands over a newer restore (Rack::adopt).
  std::uint64_t epoch = 0;
};

// The host value a key stores beside `units` (already clamped): `host` where it is given and finite, snapped to the
// key's host form, else derived from the units. One rule for set_units and a staged load.
double host_for(const KeyLaw& law, double units, double host);

struct SlotMeters {
  float in_peak = 0, out_peak = 0;
  bool in_clip = false, out_clip = false;
  std::uint64_t nonfinite = 0;   // samples zeroed since the slot was prepared: the latch is "not zero"
  bool tail_lost = false;        // properties() stopped declaring a tail after prepare (latched): the slot was not cut
  std::uint64_t starts = 0;      // times the slot started cleared
  std::uint64_t unflushed = 0;   // blocks its module ran without flush-to-zero in force (latched): the caller's fault
};

class Rack {
 public:
  Rack();
  ~Rack();
  Rack(const Rack&) = delete;
  Rack& operator=(const Rack&) = delete;

  // Main thread, once, before anything else (a shell's init): the table, every key at its default, every switch off.
  // From here the values and the host ids work; no module exists yet. Allocates nothing on the audio side.
  void attach(const SlotTable& table);
  // Main thread, at activation: makes each slot's module (once per Rack), prepares it at the rate, resolves every key
  // and checks its declared properties (RS-2.3: an undeclared latency, tail or min_block is refused, never read as
  // 0). A slot that fails is unusable and stays out of the chain; errors() says why. Allocates. Values survive.
  bool prepare(double sample_rate);
  const std::vector<std::string>& errors() const { return errors_; }
  // What the last prepare had to say of slots that play all the same (a saved patch this build can't read).
  const std::vector<std::string>& notes() const { return notes_; }
  const SlotTable* table() const { return table_; }
  int slots() const { return table_ ? int(table_->slots.size()) : 0; }
  bool usable(int slot) const;
  // RS-6.12's ruled figure per corner. Never the module's own smaller one: that counts the module's text, and a record
  // here is horde's, longer for the same values, so a saved sound would load with the slot dry.
  std::size_t effective_budget(int slot) const;

  // Values, any thread (atomics). Keys by the slot row's index; units are the module's, clamped to its range. `host`,
  // where given and finite, is the host value that names those units (a reloaded key keeps the host value it was set
  // by); otherwise it is derived from the units.
  void set_units(int slot, int key, double units, double host = std::numeric_limits<double>::quiet_NaN());
  double units(int slot, int key) const;
  double host(int slot, int key) const;   // the key's host value: v, or a stepped key's option index
  void set_on(int slot, bool on);
  bool on(int slot) const;
  // Every switch and every key at its default: what a state with no `fx` holds (MO-31's dry state).
  void set_dry();
  // A staged patch load, adopted at one block boundary: on the audio thread between process calls, or on the main
  // thread while nothing processes (a shell that is not active). Every switch and key as staged (a kept key as it is),
  // then every slot that is on starts cleared at its next block (rack.h, A PATCH LOAD). Allocates nothing, takes no lock,
  // never waits. False, and nothing stored, when a state restore began after `load` was staged (its epoch is stale).
  // `between` is a test seam (null in a shell): called once, inside the adoption, after the first slot's values and
  // before its switch, where a test starts a restore on another thread. `after` (S2 round 7) is the caller's part of
  // the same load, called once after every store and still inside the adoption, so the one-writer rule covers it too:
  // the test plug-in sets its late sets again there (a value set after a preset change survives its load), and a
  // restore that races it waits for it, as for the stores (rack.h, the one-writer rule). Called only when adopted.
  bool adopt(const Staged& load, void (*between)(void*) = nullptr, void* ctx = nullptr, void (*after)(void*) = nullptr, void* after_ctx = nullptr);
  // Main thread, after stage: builds the whole patch of every slot the load leaves on that plays one, each in a module of
  // its own. Without it an adopted load is still right, but such a slot starts on the patch before.
  void build_patches(const Staged& load, std::vector<std::string>& report) const;
  // THE ONE-WRITER RULE between a restore and an adoption (S2 round 3). A state restore (chunk.h's apply) writes the
  // rack on the main thread while the audio thread may be adopting a patch staged before it; interleaved, the two would
  // leave a mix of both, and the next save would write it. So apply calls begin_restore first: it counts the restore
  // (every load staged before it is now stale) and then waits, on the MAIN thread, while an adoption that already
  // passed its check finishes (a few hundred stores). The audio thread only ever tests and never waits: adopt marks
  // itself adopting, then compares the epoch; begin_restore counts, then reads the mark. Both sequentially consistent,
  // so at least one of them sees the other (Dekker's argument): either adopt sees the newer count and stores nothing,
  // or begin_restore sees the mark and waits until the adoption is done, so the restore's stores come after all of it.
  void begin_restore();
  std::uint64_t restores() const { return restores_.load(std::memory_order_seq_cst); }
  // Tests only: restores that found an adoption under way and are waiting for it inside begin_restore (S2 round 6), so a
  // test holding an adoption open learns that the restore it raced is blocked, by an event, not by a deadline.
  int test_restores_waiting() const { return restores_waiting_.load(std::memory_order_seq_cst); }

  // By host id (the ledger's), audio-thread safe: a binary search over a fixed array. False: not a rack id, or (set)
  // a value that is not finite.
  bool owns(std::uint32_t id) const;
  // The id's place in the rack's id table, 0 to kMaxIds - 1, or -1 when the rack does not own it: a fixed index a shell
  // can key a fixed-size per-id record by (the test plug-in's late sets, S2 round 6). Audio-thread safe, as owns is.
  static constexpr int kMaxIds = kMaxSlots * (kMaxKeys + 1);
  int id_index(std::uint32_t id) const;
  bool set_host(std::uint32_t id, double host);
  bool get_host(std::uint32_t id, double& host) const;

  // The slots whose module plays whole patches of its own (patch_host.h). prepare() builds each one's; after that the
  // shell calls service() on the main thread whenever due() says so on the audio thread.
  PatchSlots& patches() { return patches_; }
  const PatchSlots& patches() const { return patches_; }

  // Audio thread. A key's modulation (rack.h, MODULATION), by its host id, from the next process call on: add 0, keep 1
  // is none. False: not a key a route may move, or a value that is not finite.
  bool set_mod(std::uint32_t id, double add, double keep);
  void clear_mods();

  // Audio thread. The host's tempo and meter, for every module that follows them (ADR-420); 120 and 4/4 until told.
  void set_transport(double bpm, int num, int den);

  // Audio thread. reset(): the host's reset; each slot that is on starts cleared at its next block.
  void reset();
  // In place, on the engine's float output. True when any slot ran its module, so the caller guards and meters the
  // block even on its idle path. `idle`: the shell's idle path called it (zeros in); the rule is the same there.
  bool process(float* left, float* right, std::uint32_t frames, bool idle);
  // The master stage, on what process() left (no-op without one). Its latency is constant at a rate, whatever its
  // switch says, and is the device's: 0 without one. master_due(): it still holds sound, so a silent block must run it.
  void process_master(float* left, float* right, std::uint32_t frames);
  bool master_due() const;
  std::uint32_t latency() const { return latency_; }
  int master() const { return master_; }   // its slot index, or -1

  // Meters, read on the main thread; clear_meters() asks the audio thread to start them again.
  SlotMeters meters(int slot) const;
  void clear_meters();

  // Tests only: never skip a slot for its tail, so a render can be held against one that does.
  void set_never_cut(bool on) { never_cut_.store(on, std::memory_order_relaxed); }
  // Tests only, between process calls: the slot's count of silent samples since its input last sounded.
  void test_set_quiet(int slot, std::uint64_t samples);

 private:
  struct Slot;
  void send_values(Slot& s, int slot, bool all);
  bool run(const int* order, int count, float* left, float* right, std::uint32_t frames);
  const SlotTable* table_ = nullptr;
  std::vector<std::string> errors_, notes_;
  std::unique_ptr<Slot[]> slot_;
  PatchSlots patches_;
  struct IdEntry { std::uint32_t id; std::int16_t slot, key; };
  IdEntry ids_[kMaxIds] = {};
  int n_ids_ = 0;
  int order_[kMaxSlots] = {}, n_order_ = 0, master_ = -1;   // the chain, the master stage apart
  std::uint32_t latency_ = 0;
  double bpm_ = 120;
  int num_ = 4, den_ = 4;
  bool transport_moved_ = false;
  std::unique_ptr<double[]> buf_[6];   // the signal, a module's output, and a fading slot's input
  double sample_rate_ = 44100;
  std::atomic<bool> never_cut_{false};
  std::atomic<bool> meter_reset_{false};
  // The one-writer rule's two words (Dekker's order, every access sequentially consistent). adopt STORES adopting_ and
  // only then LOADS restores_; begin_restore INCREMENTS restores_ and only then LOADS adopting_. Whichever goes second
  // sees the first: either adopt reads the new count and stores nothing, or begin_restore reads the mark and waits for
  // the adoption to finish. Reordering either pair (the check before the mark, or the read before the count) is the
  // race the rule exists to close.
  std::atomic<std::uint64_t> restores_{0};   // state restores begun (begin_restore); a Staged's epoch is one of these
  std::atomic<bool> adopting_{false};         // the audio thread is inside adopt: set before its epoch check, cleared after its stores
  std::atomic<int> restores_waiting_{0};      // begin_restore calls inside their wait (test_restores_waiting)
};

}  // namespace rack
