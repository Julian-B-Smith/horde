// The rack (ROADMAP B714). See rack.h for the rules; the plants below are the must-fail builds of tools/rack/tests and
// the test plug-in's smoke, each one fault alone.
#include "rack/rack.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <thread>
#include <vector>

#include "flush_to_zero.h"
#include "module.h"

namespace rack {

namespace {
// A silent slot asks its module whether its tail is over every this many samples of silence, counted from the last sound
// and not from the caller's blocks: a module may answer from its state (ADR-413), and that state is at the same sample
// whatever the blocks are.
constexpr std::uint64_t kAskEvery = 512;
constexpr std::uint64_t kRungOut = std::numeric_limits<std::uint64_t>::max() / 2;   // nothing in it: cleared
// 0 dBFS. A clip is a sample past full scale: the meter's threshold.
constexpr float kClipThreshold = 1.0f;
#ifdef HORDE_RACK_PLANT_LEVEL_CUT
// A slot that stops on its OUTPUT level, whatever its module declares. The level is the pre-B714 shell's for its first
// module, which ADR-413 restores inside that module's adapter, as its declared tail; here, in the rack, it ignores the
// declaration, and tools/rack/tests' delay probe (quiet out for whole blocks, then its input again) is what it cuts short.
constexpr double kOldLevelThreshold = 1e-7;
#endif
double gain_of_db(double db) { return std::pow(10.0, db / 20.0); }
}  // namespace

struct Rack::Slot {
  std::unique_ptr<admission::Module> mod;
  bool usable = false;
  int n_keys = 0;
  int handle[kMaxKeys] = {};
  bool is_param[kMaxKeys] = {};          // false: the slot's own I/O gain, never sent to the module
  KeyLaw law[kMaxKeys] = {};
  int n_const = 0;
  int const_handle[kMaxKeys] = {};
  double const_value[kMaxKeys] = {};
  std::atomic<double> value[kMaxKeys];   // units
  // The host value that set it, so the host reads back exactly what it wrote (host -> units -> host needn't round-trip
  // bit for bit); a value set in units (a load) stores its own host form here.
  std::atomic<double> host[kMaxKeys];
  std::atomic<bool> on{false};
  double sent[kMaxKeys] = {};
  bool routable[kMaxKeys] = {};          // a route may move it
  double add[kMaxKeys] = {}, keep[kMaxKeys];
  int master_handle = -1;                // the master stage's switch key; -1 for a slot
  bool master_sent = false;
  std::uint32_t fade = 0;                // samples of the switch done: 0 off, to fade_n its input opens, to 2 fade_n its output comes in
  std::vector<double> ring;              // a master stage's input, latency_ long, stereo: what it plays when off
  std::uint32_t ring_at = 0, off_for = 0;
  bool was_on = false;
  std::atomic<bool> fresh{true};
  bool cut = false, ask = true;         // skipped until its input sounds; ask before the next silent sample
  std::uint64_t quiet = kRungOut;        // samples of zero input since the input last sounded
  int io[2] = {-1, -1};                  // supplied gains: key indices, or -1 where the module owns them
  int io_owned[2] = {-1, -1};            // the module's own io keys (the off-keeps-gains plant reads them)
  double g_cur[2] = {1, 1}, g_target[2] = {1, 1}, g_step[2] = {0, 0};
  std::uint32_t g_left[2] = {0, 0};
  std::size_t budget = 0;
  std::atomic<float> in_peak{0}, out_peak{0};
  std::atomic<bool> in_clip{false}, out_clip{false};
  std::atomic<std::uint64_t> nonfinite{0};
  std::atomic<bool> tail_lost{false};    // its properties() lost the tail it declared at prepare: latched, reported
  std::atomic<std::uint64_t> starts{0};  // times the slot started cleared (switched on, or the host's reset)
  std::atomic<std::uint64_t> unflushed{0};   // blocks its module ran with flush-to-zero off: latched, reported
  float acc_in = 0, acc_out = 0;
  double last_out = 0;                   // the last block's output peak (the level-cut plant reads it)
  bool acc_in_clip = false, acc_out_clip = false;
  Slot() { std::fill_n(keep, kMaxKeys, 1.0); }
};

Rack::Rack() : slot_(std::make_unique<Slot[]>(kMaxSlots)) {
  for (int s = 0; s < kMaxSlots; ++s)
    for (int k = 0; k < kMaxKeys; ++k) {
      slot_[std::size_t(s)].value[k].store(0, std::memory_order_relaxed);
      slot_[std::size_t(s)].host[k].store(0, std::memory_order_relaxed);
    }
}
Rack::~Rack() = default;

Staged::Patch::Patch() = default;
Staged::Patch::Patch(Patch&&) noexcept = default;
Staged::Patch::~Patch() = default;
Staged::Patch::Patch(const Patch& from) {
  if (!from.seat) return;
  seat = std::make_unique<PatchSeat>();
  seat->text = from.seat->text;
}
void Staged::drop_modules() {
  for (Patch& p : patch) p.module.reset(), p.seat.reset();
}

void Rack::attach(const SlotTable& table) {
  table_ = &table;
  n_ids_ = n_order_ = 0;
  master_ = -1;
  for (int s = 0; s < slots(); ++s) {
    const SlotRow& row = table.slots[std::size_t(s)];
    Slot& sl = slot_[std::size_t(s)];
    sl.n_keys = int(row.keys.size());
    if (row.master) master_ = s;
    else order_[n_order_++] = s;
    for (int k = 0; k < sl.n_keys; ++k) {
      sl.routable[k] = takes_route(row.keys[std::size_t(k)]);
      sl.law[k] = row.keys[std::size_t(k)].law;
      sl.is_param[k] = !row.keys[std::size_t(k)].slot_io;
      sl.value[k].store(row.keys[std::size_t(k)].def, std::memory_order_relaxed);
      sl.host[k].store(host_of_units(sl.law[k], row.keys[std::size_t(k)].def), std::memory_order_relaxed);
    }
    sl.on.store(row.on_def, std::memory_order_relaxed);
    ids_[n_ids_++] = {row.on_id, std::int16_t(s), -1};
    for (int k = 0; k < sl.n_keys; ++k) ids_[n_ids_++] = {row.keys[std::size_t(k)].host_id, std::int16_t(s), std::int16_t(k)};
  }
  std::sort(ids_, ids_ + n_ids_, [](const IdEntry& a, const IdEntry& b) { return a.id < b.id; });
  std::stable_sort(order_, order_ + n_order_, [&](int a, int b) { return table.slots[std::size_t(a)].chain < table.slots[std::size_t(b)].chain; });
}

bool Rack::prepare(double sample_rate) {
  if (!table_) return false;
  const SlotTable& table = *table_;
  sample_rate_ = sample_rate;
  latency_ = 0;
  transport_moved_ = true;
  errors_.clear();
  notes_.clear();
  for (auto& b : buf_)
    if (!b) b = std::make_unique<double[]>(kMaxBlock);
  for (int s = 0; s < slots(); ++s) {
    const SlotRow& row = table.slots[std::size_t(s)];
    Slot& sl = slot_[std::size_t(s)];
    const auto fail = [&](const std::string& why) { errors_.push_back(row.key + ": " + why + "; the slot stays out of the chain"); sl.usable = false; };
    if (!sl.mod && row.make) sl.mod = row.make();
    if (!sl.mod) { fail("its factory made no module"); continue; }
    if (!sl.mod->prepare(sample_rate, kMaxBlock)) { fail("prepare refused the rate"); continue; }
    const foundations::OperatorProperties props = sl.mod->properties();
    if (!props.validate()) { fail("its declared properties do not validate: an undeclared latency, tail or min_block (RS-2.3)"); continue; }
    bool resolved = true;
    sl.n_const = 0;
    for (int k = 0; k < sl.n_keys && resolved; ++k) {
      const KeyRow& key = row.keys[std::size_t(k)];
      if (key.slot_io) continue;
      sl.handle[k] = sl.mod->resolve(key.address);
      if (sl.handle[k] < 0) { fail("its module does not resolve " + key.address); resolved = false; }
    }
    for (const KeyRow& c : row.constants) {
      if (!resolved) break;
      if (sl.n_const >= kMaxKeys) { fail("more constants than kMaxKeys"); resolved = false; break; }   // the table refuses it first
      sl.const_handle[sl.n_const] = sl.mod->resolve(c.address);
      sl.const_value[sl.n_const] = c.def;
      if (sl.const_handle[sl.n_const++] < 0) { fail("its module does not resolve " + c.address); resolved = false; }
    }
    if (resolved && row.master) {
      sl.master_handle = sl.mod->resolve(row.master_switch);
      if (sl.master_handle < 0) { fail("its module does not resolve " + row.master_switch); resolved = false; }
      else latency_ = props.latency->samples, sl.ring.assign(2 * std::size_t(latency_), 0.0);
    }
    if (!resolved) continue;
    sl.io[0] = sl.io[1] = sl.io_owned[0] = sl.io_owned[1] = -1;
    for (int side = 0; side < 2; ++side) {
      const int k = side == 0 ? row.io_in : row.io_out;
      if (k < 0) continue;
      (row.keys[std::size_t(k)].slot_io ? sl.io : sl.io_owned)[side] = k;
    }
    sl.budget = row.budget_row;
    sl.usable = true;
    sl.was_on = false;
    sl.fade = 0;
    sl.fresh.store(true, std::memory_order_relaxed);
    if (auto* host = dynamic_cast<PatchHost*>(sl.mod.get())) {
      int pick = -1;
      for (int k = 0; k < sl.n_keys; ++k)
        if (row.keys[std::size_t(k)].address == host->patch_key()) pick = k;
      if (pick < 0) { fail("its patch key " + std::string(host->patch_key()) + " is not in the table"); continue; }
      patches_.bind(s, host, pick);
    }
  }
  patches_.service(*this, notes_);   // a slot it speaks of is in the chain and plays, so never an error
  return errors_.empty();
}

bool Rack::usable(int slot) const { return slot >= 0 && slot < slots() && slot_[std::size_t(slot)].usable; }
std::size_t Rack::effective_budget(int slot) const { return usable(slot) ? slot_[std::size_t(slot)].budget : 0; }

double host_for(const KeyLaw& law, double units, double host) {
  return !std::isfinite(host) ? host_of_units(law, units) : stepped(law) ? std::round(std::clamp(host, 0.0, host_max(law))) : std::clamp(host, 0.0, 1.0);
}

void Rack::set_units(int slot, int key, double u, double host) {
  if (slot < 0 || slot >= slots() || key < 0 || key >= slot_[std::size_t(slot)].n_keys || !std::isfinite(u)) return;
  Slot& s = slot_[std::size_t(slot)];
  const KeyLaw& law = s.law[key];
  const double units = clamp_units(law, u);
  s.value[key].store(units, std::memory_order_relaxed);
  s.host[key].store(host_for(law, units, host), std::memory_order_relaxed);
}
double Rack::host(int slot, int key) const {
  if (slot < 0 || slot >= slots() || key < 0 || key >= slot_[std::size_t(slot)].n_keys) return 0;
  return slot_[std::size_t(slot)].host[key].load(std::memory_order_relaxed);
}
double Rack::units(int slot, int key) const {
  if (slot < 0 || slot >= slots() || key < 0 || key >= slot_[std::size_t(slot)].n_keys) return 0;
  return slot_[std::size_t(slot)].value[key].load(std::memory_order_relaxed);
}
void Rack::set_on(int slot, bool on) {
  // Release, with the audio thread's acquire: a switch it sees on comes with every value stored before it (chunk.cpp's
  // apply stores a slot's values first and its switch last), so a slot never starts cleared on stale values.
  if (slot >= 0 && slot < slots()) slot_[std::size_t(slot)].on.store(on, std::memory_order_release);
}
bool Rack::on(int slot) const { return slot >= 0 && slot < slots() && slot_[std::size_t(slot)].on.load(std::memory_order_relaxed); }

void Rack::set_dry() {
  for (int s = 0; s < slots(); ++s) {
    set_on(s, table_->slots[std::size_t(s)].on_def);
    for (int k = 0; k < slot_[std::size_t(s)].n_keys; ++k) set_units(s, k, table_->slots[std::size_t(s)].keys[std::size_t(k)].def);
  }
}

void Rack::build_patches(const Staged& load, std::vector<std::string>& report) const {
  for (int s = 0; s < slots(); ++s) {
    Staged::Patch& p = load.patch[s];
    const int key = patches_.key(s);
    if (key < 0 || !load.on[s] || !p.seat || !usable(s)) continue;
    auto module = table_->slots[std::size_t(s)].make();
    if (!module || !module->prepare(sample_rate_, kMaxBlock)) continue;
    p.seat->host = dynamic_cast<PatchHost*>(module.get());
    if (!patches_.build(*this, s, int(std::lround(load.units[s][key])), *p.seat, report)) {
      p.seat->host = nullptr;
      p.seat->built.store(-1, std::memory_order_relaxed);
      continue;
    }
    p.module = std::move(module);
    p.rate = sample_rate_;
  }
}

bool Rack::adopt(const Staged& load, void (*between)(void*), void* ctx, void (*after)(void*), void* after_ctx) {
  // The mark first, then the check, each sequentially consistent: the order begin_restore's argument needs (rack.h).
  adopting_.store(true, std::memory_order_seq_cst);
#ifndef HORDE_RACK_PLANT_ADOPT_STALE   // must-fail: a load staged before a restore still lands over it
  if (load.epoch != restores_.load(std::memory_order_seq_cst)) {
    adopting_.store(false, std::memory_order_release);
    return false;
  }
#endif
  for (int s = 0; s < slots(); ++s) {
    if (s == master_) continue;   // the device's, not the patch's
    Slot& sl = slot_[std::size_t(s)];
    for (int k = 0; k < sl.n_keys; ++k) {
      if (load.keep[s][k]) continue;
      sl.value[k].store(load.units[s][k], std::memory_order_relaxed);
      sl.host[k].store(load.host[s][k], std::memory_order_relaxed);
    }
    if (s == 0 && between) between(ctx);
#ifndef HORDE_RACK_PLANT_PATCH_STAYS   // must-fail: a load keeps the module and the text of the patch before
    if (Staged::Patch& p = load.patch[s]; p.seat) {
      if (p.module && p.rate == sample_rate_ && sl.usable) {
        sl.mod.swap(p.module);
        sl.mod->setTransport(bpm_, num_, den_);   // it missed every change; its values come with the start below
      } else {
        p.seat->host = nullptr;   // not built, or for another rate: the slot's own module takes the patch at the next service
        p.seat->built.store(-1, std::memory_order_relaxed);
      }
      p.seat.reset(patches_.take(s, p.seat.release()));
    }
#endif
    // Release, as set_on's: the thread that next reads the switch on reads the values stored before it.
    sl.on.store(load.on[s], std::memory_order_release);
#ifndef HORDE_RACK_PLANT_ADOPT_NO_RESTART   // must-fail: a slot the load keeps on carries on from before it (its tail, a gliding gain)
    sl.fresh.store(true, std::memory_order_relaxed);
#endif
  }
#ifdef HORDE_RACK_PLANT_AFTER_OUTSIDE   // must-fail: the caller's part of the load runs after the mark is cleared
  adopting_.store(false, std::memory_order_release);
  if (after) after(after_ctx);
#else
  // Inside the mark, as the stores are: a restore that races the caller's part waits for it too.
  if (after) after(after_ctx);
  // Release: a restore that waited for this reads every store above as done before its own.
  adopting_.store(false, std::memory_order_release);
#endif
  return true;
}

void Rack::begin_restore() {
  restores_.fetch_add(1, std::memory_order_seq_cst);
#ifndef HORDE_RACK_PLANT_RESTORE_NO_WAIT   // must-fail: a restore writes while an adoption it raced is still storing
  // The main thread, never the audio thread: an adoption that passed its check is bounded (a few hundred stores) and
  // never waits itself, so this ends. yield, not a sleep: it is microseconds.
  if (adopting_.load(std::memory_order_seq_cst)) {
    restores_waiting_.fetch_add(1, std::memory_order_seq_cst);
    while (adopting_.load(std::memory_order_seq_cst)) std::this_thread::yield();
    restores_waiting_.fetch_sub(1, std::memory_order_seq_cst);
  }
#endif
}

bool Rack::owns(std::uint32_t id) const {
  const IdEntry* e = std::lower_bound(ids_, ids_ + n_ids_, id, [](const IdEntry& a, std::uint32_t i) { return a.id < i; });
  return e != ids_ + n_ids_ && e->id == id;
}
int Rack::id_index(std::uint32_t id) const {
  const IdEntry* e = std::lower_bound(ids_, ids_ + n_ids_, id, [](const IdEntry& a, std::uint32_t i) { return a.id < i; });
  return e != ids_ + n_ids_ && e->id == id ? int(e - ids_) : -1;
}
bool Rack::set_host(std::uint32_t id, double host) {
  const IdEntry* e = std::lower_bound(ids_, ids_ + n_ids_, id, [](const IdEntry& a, std::uint32_t i) { return a.id < i; });
  if (e == ids_ + n_ids_ || e->id != id || !std::isfinite(host)) return false;
  if (e->key < 0) {
    set_on(e->slot, std::lround(std::clamp(host, 0.0, 1.0)) != 0);
    return true;
  }
  Slot& s = slot_[std::size_t(e->slot)];
  const KeyLaw& law = s.law[e->key];
  const double h = stepped(law) ? std::round(std::clamp(host, 0.0, host_max(law))) : std::clamp(host, 0.0, 1.0);
  s.value[e->key].store(units_of_host(law, h), std::memory_order_relaxed);
  s.host[e->key].store(h, std::memory_order_relaxed);
  return true;
}
bool Rack::get_host(std::uint32_t id, double& host) const {
  const IdEntry* e = std::lower_bound(ids_, ids_ + n_ids_, id, [](const IdEntry& a, std::uint32_t i) { return a.id < i; });
  if (e == ids_ + n_ids_ || e->id != id) return false;
  host = e->key < 0 ? (on(e->slot) ? 1.0 : 0.0) : slot_[std::size_t(e->slot)].host[e->key].load(std::memory_order_relaxed);
  return true;
}

void Rack::reset() {
  for (int s = 0; s < slots(); ++s) slot_[std::size_t(s)].fresh.store(true, std::memory_order_relaxed);
}

bool Rack::set_mod(std::uint32_t id, double add, double keep) {
  const IdEntry* e = std::lower_bound(ids_, ids_ + n_ids_, id, [](const IdEntry& a, std::uint32_t i) { return a.id < i; });
  if (e == ids_ + n_ids_ || e->id != id || e->key < 0 || !std::isfinite(add) || !std::isfinite(keep)) return false;
  Slot& s = slot_[std::size_t(e->slot)];
  if (!s.routable[e->key]) return false;
  s.add[e->key] = add;
  s.keep[e->key] = keep;
  return true;
}
void Rack::clear_mods() {
  for (int s = 0; s < slots(); ++s) {
    std::fill_n(slot_[std::size_t(s)].add, kMaxKeys, 0.0);
    std::fill_n(slot_[std::size_t(s)].keep, kMaxKeys, 1.0);
  }
}

void Rack::set_transport(double bpm, int num, int den) {
  if (!(bpm > 0) || !std::isfinite(bpm) || num < 1 || den < 1 || (bpm == bpm_ && num == num_ && den == den_)) return;
  bpm_ = bpm;
  num_ = num;
  den_ = den;
  transport_moved_ = true;
}

namespace {
std::uint32_t fade_samples(double rate) { return std::uint32_t(std::max(1.0, std::round(kSwitchFadeS * rate))); }
double smoothstep(double t) { return t * t * (3 - 2 * t); }
}  // namespace

void Rack::send_values(Slot& s, int slot, bool all) {
  if (slot == master_) {
    // The module may start holding the sound down in one sample when it is switched on: a step, so the rack fades from the
    // delayed input it was playing (run()). It leaves its hold over a fade of its own, which an on waits out.
    const std::uint32_t fade_n = fade_samples(sample_rate_);
    const bool on = s.on.load(std::memory_order_acquire);
    if (all) s.off_for = fade_n;
    if (all || (on != s.master_sent && (!on || s.off_for >= fade_n))) {
      s.mod->setParam(s.master_handle, on ? 1 : 0);
      if (!all) (on ? s.fade : s.off_for) = on ? fade_n : 0;
      s.master_sent = on;
    }
  }
  for (int k = 0; k < s.n_keys; ++k) {
    double u = s.value[k].load(std::memory_order_relaxed);
#ifndef HORDE_RACK_PLANT_NO_MOD   // must-fail: a route's values never reach the module
    // Over the host's form, which is v for every key a route may move; with no route the stored units go out untouched.
    if (s.add[k] != 0 || s.keep[k] != 1) u = units_of_v(s.law[k], s.keep[k] * s.host[k].load(std::memory_order_relaxed) + s.add[k]);
#endif
    if (!all && u == s.sent[k]) continue;
    s.sent[k] = u;
#ifndef HORDE_RACK_PLANT_NO_VALUES   // must-fail: the host's values never reach the module (it plays its own defaults)
    if (s.is_param[k]) s.mod->setParam(s.handle[k], u);
#endif
  }
  if (all)
    for (int c = 0; c < s.n_const; ++c) s.mod->setParam(s.const_handle[c], s.const_value[c]);
}

bool Rack::process(float* left, float* right, std::uint32_t frames, bool idle) {
  if (!table_) return false;
#ifdef HORDE_RACK_PLANT_ALLOC   // must-fail of the real-time gate (tools/rack_check.py): one allocation on the audio path
  {
    std::vector<double> scratch(frames + 1);
    sample_rate_ += scratch[0];   // used, so the allocation can't be optimised away; adds 0
  }
#endif
#ifdef HORDE_RACK_PLANT_IDLE_CUT   // must-fail: the shell's idle path cuts every slot, tails and all
  if (idle) return false;
#else
  (void)idle;
#endif
  if (meter_reset_.exchange(false, std::memory_order_relaxed))
    for (int s = 0; s < slots(); ++s) {
      Slot& sl = slot_[std::size_t(s)];
      sl.acc_in = sl.acc_out = 0;
      sl.acc_in_clip = sl.acc_out_clip = false;
    }
  return run(order_, n_order_, left, right, frames);
}

void Rack::process_master(float* left, float* right, std::uint32_t frames) {
  if (master_ >= 0) run(&master_, 1, left, right, frames);
}
bool Rack::master_due() const {
  if (master_ < 0) return false;
  const Slot& s = slot_[std::size_t(master_)];
  return s.usable && !s.cut && s.quiet < kRungOut;
}

bool Rack::run(const int* order, int count, float* left, float* right, std::uint32_t frames) {
  if (transport_moved_) {
    for (int s = 0; s < slots(); ++s)
      if (slot_[std::size_t(s)].usable) slot_[std::size_t(s)].mod->setTransport(bpm_, num_, den_);
    transport_moved_ = false;
  }
#ifdef HORDE_RACK_PLANT_NEVER_CUT   // must-fail: no slot is ever skipped for its tail, so an idle instance runs forever
  const bool never_cut = true;
#else
  const bool never_cut = never_cut_.load(std::memory_order_relaxed);
#endif
  // Read once: the caller's FP control word, whose flush bits must be on (rack.h, FLUSH-TO-ZERO).
  const bool flushing = (horde2::fpControlWord() & horde2::flush_detail::kFlushBits) == horde2::flush_detail::kFlushBits;
  bool ran = false;
  for (std::uint32_t done = 0; done < frames;) {
    const std::uint32_t n = std::min(frames - done, kMaxBlock);
    float* l = left + done;
    float* r = right + done;
    double* x[2] = {buf_[0].get(), buf_[1].get()};
    double* y[2] = {buf_[2].get(), buf_[3].get()};
    double* const dry[2] = {buf_[4].get(), buf_[5].get()};
    const std::uint32_t fade_n = fade_samples(sample_rate_);
    bool converted = false;   // whether the signal is in x (double), or still in l and r (float)
    for (int c = 0; c < count; ++c) {
      const int s = order[c];
      Slot& sl = slot_[std::size_t(s)];
      if (!sl.usable) continue;
      const bool want = s == master_ || sl.on.load(std::memory_order_acquire);
      const bool fresh = sl.fresh.exchange(false, std::memory_order_relaxed);
#ifdef HORDE_RACK_PLANT_HARD_SWITCH   // must-fail (RC-5.2): a slot's switch steps between its input and its output
      if (!want) sl.fade = 0;
#endif
      if (!want && (sl.fade <= fade_n || fresh)) {
        sl.was_on = false;
        sl.fade = 0;
#ifdef HORDE_RACK_PLANT_OFF_KEEPS_GAINS   // must-fail (RS-4.8 as it stood): an off slot keeps its I/O gains in the path
        double db = 0;
        for (int side = 0; side < 2; ++side) {
          const int k = sl.io[side] >= 0 ? sl.io[side] : sl.io_owned[side];
          if (k >= 0) db += sl.value[k].load(std::memory_order_relaxed);
        }
        if (db != 0) {
          if (!converted)
            for (std::uint32_t i = 0; i < n; ++i) x[0][i] = l[i], x[1][i] = r[i];
          converted = true;
          const double g = gain_of_db(db);
          for (std::uint32_t i = 0; i < n; ++i) x[0][i] *= g, x[1][i] *= g;
        }
#endif
        continue;   // true bypass: nothing of the slot is in the path, not even a read of the buffers
      }
#ifdef HORDE_RACK_PLANT_DEAF   // must-fail: the slot passes its input and never runs its module
      continue;
#endif
      // The master stage switched while it holds nothing. A silent shell doesn't run it then, so the switch is first seen here,
      // on the next sound: its fade would let a loud attack through 20 ms long, which the caller's guard mutes the synth for.
      const bool at_rest = s == master_ && sl.was_on && (sl.cut || sl.quiet >= kRungOut) && sl.on.load(std::memory_order_acquire) != sl.master_sent;
      if (at_rest) std::fill(sl.ring.begin(), sl.ring.end(), 0.0);
      if (!sl.was_on || fresh || at_rest) {
#ifdef HORDE_RACK_PLANT_HARD_SWITCH
        sl.fade = 2 * fade_n;
#else
        // Switched on over silence it has nothing to step from, and a note played next keeps its attack.
        const bool silent = converted ? x[0][0] == 0 && x[1][0] == 0 : l[0] == 0 && r[0] == 0;
        sl.fade = fresh || silent || at_rest ? 2 * fade_n : 0;
#endif
        // Every value, then the reset, which snaps each to its target: the module starts cleared and lands at once.
        send_values(sl, s, true);
        sl.mod->reset();
        sl.starts.fetch_add(1, std::memory_order_relaxed);
        sl.quiet = kRungOut;
        sl.cut = false, sl.ask = true;
        for (int side = 0; side < 2; ++side) {   // RS-4.6: a supplied gain opens at its saved value, unglided
          if (sl.io[side] < 0) continue;
          sl.g_cur[side] = sl.g_target[side] = gain_of_db(sl.value[sl.io[side]].load(std::memory_order_relaxed));
          sl.g_left[side] = 0;
        }
        sl.was_on = true;
      } else {
        send_values(sl, s, false);
      }
      const std::uint32_t fade_from = sl.fade;
      const bool fading = want ? fade_from < 2 * fade_n : true;
      sl.fade = want ? std::min(2 * fade_n, fade_from + n) : std::max(fade_n, fade_from - std::min(fade_from, n));   // by the sample, whether or not the module runs
      if (!want && sl.fade == fade_n) sl.was_on = false, sl.fade = 0;
      if (s == master_ && !sl.master_sent) sl.off_for = std::min(fade_n, sl.off_for + n);
      const auto zero = [&](std::uint32_t i) { return converted ? x[0][i] == 0 && x[1][i] == 0 : l[i] == 0 && r[i] == 0; };
      // Whether the slot runs sample i. A silent one is skipped once the module's tail is over.
      const auto runs = [&](std::uint32_t i) {
        if (!zero(i)) {
          sl.quiet = 0;
          sl.cut = sl.ask = false;
          return true;
        }
        if (sl.ask && !never_cut) {
          sl.ask = false;
          const foundations::OperatorProperties props = sl.mod->properties();   // re-queried: a tail may change
          // kInfiniteTail is FOUNDATIONS' sentinel for "never decays to silence", never a count of samples, so a slot
          // that declares it is never cut. A tail the module stops declaring after prepare is not read as 0 either
          // (RS-2.3): the slot runs on, and the loss is latched and reported in its meters.
          bool infinite = props.tail && props.tail->samples == foundations::kInfiniteTail;
#ifdef HORDE_RACK_PLANT_INFINITE_AS_FINITE   // must-fail: the sentinel read as 2^32 - 1 samples
          infinite = false;
#endif
          if (!props.tail) sl.tail_lost.store(true, std::memory_order_relaxed);
          sl.cut = props.tail && !infinite && sl.quiet >= std::uint64_t(props.tail->samples);   // its output would be the zeros already there
#ifdef HORDE_RACK_PLANT_LEVEL_CUT   // must-fail: the slot stops once its output is quiet, not when its tail is over
          sl.cut = sl.last_out < kOldLevelThreshold;
#endif
        }
        if (sl.cut && !never_cut) return false;
        if (sl.quiet < kRungOut) ++sl.quiet;
        return true;
      };
      float po = sl.acc_out;
      double block_peak = 0;
      std::uint64_t bad = 0;
      bool ran_here = false;
      for (std::uint32_t i = 0; i < n;) {
        // [a, b) runs; what lies between two runs is zeros in and zeros out. A run ends where the module must be asked.
        while (i < n && !runs(i)) ++i;
        if (i == n) break;
        const std::uint32_t a = i++;
        const auto asking = [&] { return sl.quiet > 0 && sl.quiet < kRungOut && sl.quiet % kAskEvery == 0; };
        while (i < n && !asking() && runs(i)) ++i;
        if (asking()) sl.ask = true;
        const std::uint32_t b = i, m = b - a;
        if (!converted) {
          for (std::uint32_t k = 0; k < n; ++k) x[0][k] = l[k], x[1][k] = r[k];
          converted = true;
        }
        if (!ran_here) {
          std::fill_n(y[0], n, 0.0), std::fill_n(y[1], n, 0.0);
          // What the output fades from, before the slot's gain writes over it: the input, and for a master stage the input
          // as it plays it when off, late by its latency and at its own two gains.
          if (s == master_) {
            if (latency_ && (fading || !sl.master_sent)) {
              double g = 1;
              for (int k : sl.io_owned)
                if (k >= 0) g *= gain_of_db(sl.value[k].load(std::memory_order_relaxed));
              for (std::uint32_t k = 0; k < n; ++k) {
                double* const late = &sl.ring[2 * std::size_t(sl.ring_at)];
                dry[0][k] = g * late[0], dry[1][k] = g * late[1];
                late[0] = x[0][k], late[1] = x[1][k];
                if (++sl.ring_at == latency_) sl.ring_at = 0;
              }
            } else if (fading) {
              std::copy_n(x[0], n, dry[0]), std::copy_n(x[1], n, dry[1]);
            }
          } else if (fading) {
            std::copy_n(x[0], n, dry[0]), std::copy_n(x[1], n, dry[1]);
            // A module switched on in the middle of a sound would hear it start on a step, and a delay or a reflection plays
            // that step back later, long after any fade of its output: its input opens first.
            for (std::uint32_t k = 0; want && k < n && fade_from + k + 1 < fade_n; ++k) {
              const double g = smoothstep(double(fade_from + k + 1) / double(fade_n));
              x[0][k] *= g, x[1][k] *= g;
            }
          }
          // The slot's own I/O gains, where the module declares none (RS-4.7): in before the module, out after it.
          for (int side = 0; side < 2; ++side) {
            if (sl.io[side] < 0) continue;
            const double target = gain_of_db(sl.value[sl.io[side]].load(std::memory_order_relaxed));
            if (target != sl.g_target[side]) {
              const double glide = std::max(1.0, std::round(kGainGlideBoundS * sample_rate_));
              sl.g_target[side] = target;
              sl.g_step[side] = (target - sl.g_cur[side]) / glide;
              sl.g_left[side] = std::uint32_t(glide);
            }
          }
          if (!flushing) sl.unflushed.fetch_add(1, std::memory_order_relaxed);
          ran_here = true;
        }
        double* in[2] = {x[0] + a, x[1] + a};
        double* out[2] = {y[0] + a, y[1] + a};
        float pk = sl.acc_in;
        for (std::uint32_t k = 0; k < m; ++k) pk = std::max({pk, float(std::fabs(in[0][k])), float(std::fabs(in[1][k]))});
        sl.acc_in = pk;
        const auto apply_gain = [&](int side, double* const* io) {
          if (sl.io[side] < 0 || (sl.g_left[side] == 0 && sl.g_cur[side] == 1)) return;
          for (std::uint32_t k = 0; k < m; ++k) {
            if (sl.g_left[side]) {
              sl.g_cur[side] = --sl.g_left[side] ? sl.g_cur[side] + sl.g_step[side] : sl.g_target[side];
            }
            io[0][k] *= sl.g_cur[side];
            io[1][k] *= sl.g_cur[side];
          }
        };
        apply_gain(0, in);
        sl.mod->process(in[0], in[1], out[0], out[1], m);
        apply_gain(1, out);
        for (std::uint32_t k = 0; k < m; ++k) {
          for (int c = 0; c < 2; ++c)
            if (!std::isfinite(out[c][k])) {
              out[c][k] = 0;
#ifndef HORDE_RACK_PLANT_GUARD_NO_LATCH   // must-fail: the guard zeroes the sample and says nothing
              ++bad;
#endif
            }
          block_peak = std::max({block_peak, std::fabs(out[0][k]), std::fabs(out[1][k])});
        }
      }
      if (!ran_here) continue;
      if (fading)
        for (std::uint32_t i = 0; i < n; ++i) {
          const std::uint32_t at = want ? std::min(2 * fade_n, fade_from + i + 1) : fade_from - std::min(fade_from, i + 1);
          if (at == 2 * fade_n) break;   // only while rising: from here the output is the module's, untouched
          const double g = at <= fade_n ? 0 : smoothstep(double(at - fade_n) / double(fade_n));
          y[0][i] = dry[0][i] + g * (y[0][i] - dry[0][i]);
          y[1][i] = dry[1][i] + g * (y[1][i] - dry[1][i]);
        }
      sl.acc_in_clip = sl.acc_in_clip || sl.acc_in > kClipThreshold;
      po = std::max(po, float(block_peak));
      sl.last_out = block_peak;
      sl.acc_out_clip = sl.acc_out_clip || po > kClipThreshold;
      sl.acc_out = po;
      if (bad) sl.nonfinite.fetch_add(bad, std::memory_order_relaxed);
      std::swap(x[0], y[0]);
      std::swap(x[1], y[1]);
      ran = true;
    }
    if (converted)
      for (std::uint32_t i = 0; i < n; ++i) l[i] = float(x[0][i]), r[i] = float(x[1][i]);
    done += n;
  }
  for (int s = 0; s < slots(); ++s) {
    Slot& sl = slot_[std::size_t(s)];
    sl.in_peak.store(sl.acc_in, std::memory_order_relaxed);
    sl.out_peak.store(sl.acc_out, std::memory_order_relaxed);
    sl.in_clip.store(sl.acc_in_clip, std::memory_order_relaxed);
    sl.out_clip.store(sl.acc_out_clip, std::memory_order_relaxed);
  }
  return ran;
}

SlotMeters Rack::meters(int slot) const {
  SlotMeters m;
  if (slot < 0 || slot >= slots()) return m;
  const Slot& sl = slot_[std::size_t(slot)];
  m.in_peak = sl.in_peak.load(std::memory_order_relaxed);
  m.out_peak = sl.out_peak.load(std::memory_order_relaxed);
  m.in_clip = sl.in_clip.load(std::memory_order_relaxed);
  m.out_clip = sl.out_clip.load(std::memory_order_relaxed);
  m.nonfinite = sl.nonfinite.load(std::memory_order_relaxed);
  m.tail_lost = sl.tail_lost.load(std::memory_order_relaxed);
  m.starts = sl.starts.load(std::memory_order_relaxed);
  m.unflushed = sl.unflushed.load(std::memory_order_relaxed);
  return m;
}
void Rack::clear_meters() { meter_reset_.store(true, std::memory_order_relaxed); }
void Rack::test_set_quiet(int slot, std::uint64_t samples) {
  if (slot >= 0 && slot < slots()) slot_[std::size_t(slot)].quiet = samples;
}

}  // namespace rack
