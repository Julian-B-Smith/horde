// Sluice (sluice::Node, header-only) behind admission::Module and rack::PatchHost. Sluice's code and patches are private:
// this file includes its headers from the path the build was given (sluice.cmake), and its factory patches and their
// names come from that same tree into the build folder. Nothing of them is written here.
//
// What horde decides, on purpose:
// - THE PICK is a position in Sluice's own append-only host list. A pick keeps the pad's X and Y and the fixed knobs where
//   the slot's keys have them (no factory patch sets either today; one that did would open at horde's values).
// - NO LATENCY. Sluice holds its post limiters' look-ahead from the patch it is prepared with. The rack adds no latency
//   to a slot (RS-7.1), so the Node is always prepared with a patch that has no post chain: every patch's limiter then plays
//   with no look-ahead (Sluice alone gives it about 1.5 ms), whatever was playing when the host activated.
// - A PATCH ARRIVES BY A CROSSFADE (Sluice's 20 ms), never a glide, so what plays depends on the patch alone.
//   A preset load brings its patch ready and has no fade (rack.h's build_patches).
// - A PICK DURING PLAYBACK (by hand or by the host's automation) lands when the host next runs its main thread, where the
//   patch is built, and not on the pick's own sample, as horde's own Preset row does. Two bounces that automate it can
//   differ there by that much; one that doesn't, can't.
#include "module.h"
#include "rack/patch_host.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "factory_lib.h"
#include "sluice/node.h"

#include "sluice_factory.inc"   // the build folder's: kSluicePatches, kSluiceOrder (sluice.cmake)

namespace admission {
namespace {

const sluice::FactoryLib& library() {
  static const sluice::FactoryLib lib = sluice::buildFactoryLib(kSluicePatches, kSluiceOrder);
  return lib;
}

struct Key {
  const char* address;
  const char* node;   // the Node's own; the slot's are headed with the module's name, since morph.x and morph.y are horde's
  Cls cls;
  double def;
  int steps;   // 0: continuous
};
constexpr int kPatchKey = 2;
constexpr double kTrimRange = 24;   // dB, each way: the pair's range and Sluice's own (Node::trimDb)
constexpr Key kKeys[] = {
    {"io.inGain", "io.inGain", Cls::Device, 0, 0},
    {"io.outGain", "io.outGain", Cls::Device, 0, 0},
    {"sluice.patch", "", Cls::Flip, 0, 0},
    {"sluice.x", "morph.x", Cls::Morph, 0, 0},
    {"sluice.y", "morph.y", Cls::Morph, 0, 0},
    {"sluice.dryWet", "global.dryWet", Cls::Morph, 0.5, 0},
    {"sluice.width", "global.width", Cls::Morph, 0.5, 0},
    {"sluice.time", "global.time", Cls::Morph, 0.5, 0},
    {"sluice.tune", "global.tune", Cls::Morph, 0.5, 0},
    {"sluice.sync", "global.sync", Cls::Flip, 0, 2},
    {"sluice.dotted", "global.dotted", Cls::Flip, 0, 2},
    {"sluice.triplet", "global.triplet", Cls::Flip, 0, 2},
    {"sluice.mixOverride", "global.mixOverride", Cls::Flip, 0, 2},
};
constexpr int kCount = int(std::size(kKeys));

class SluiceAdapter final : public Module, public rack::PatchHost {
 public:
  SluiceAdapter() : node_({this, [](void* self) { static_cast<SluiceAdapter*>(self)->returned_.store(true, std::memory_order_release); }}) {
    for (int k = 0; k < kCount; ++k) {
      value_[k].store(kKeys[k].def, std::memory_order_relaxed);
      id_[k] = k == kPatchKey ? 0 : sluice::Node::idOf(kKeys[k].node).value_or(0);
    }
  }

  std::vector<ParamSpec> manifest() const override {
    std::vector<ParamSpec> v;
    for (int i = 0; i < kCount; ++i) {
      const Key& k = kKeys[i];
      const bool pick = i == kPatchKey;
      ParamSpec p;
      const bool gain = k.cls == Cls::Device;
      p.address = k.address;
      p.unit = gain ? "dB" : "";
      p.unitDeclared = p.rateDeclared = true;
      p.cls = k.cls;
      p.steps = pick ? int(library().host.size()) : k.steps;
      p.min = gain ? -kTrimRange : 0;
      p.max = gain ? kTrimRange : p.steps ? p.steps - 1 : 1;
      p.def = k.def;
      p.transitionS = pick ? 0.02 : sluice::Node::kXYGlideMs / 1000;
      if (k.cls == Cls::Flip) p.sw = Switch::EqualGainCrossfade, p.switchSource = "Sluice's Node: a patch crossfades, a flag glides";
      v.push_back(std::move(p));
    }
    return v;
  }
  std::string manifestJson() const override { return ""; }
  Declared declared() const override { return {true, true, true, false}; }

  bool prepare(double sr, std::uint32_t mb) override {
    if (!(sr > 0) || mb < 1 || !library().error.empty()) return false;
    if (node_.active()) node_.release();
    sluice::Patch none = sluice::fzEmptyPatch();
    none.post.clear();   // its own limiter looks ahead
    node_.setPatch(std::move(none));
    node_.prepare(sr, mb);
    for (auto& b : buf_) b.assign(mb, 0.f);
    return node_.latency() == 0;
  }
  void reset() override { node_.reset(); }
  foundations::OperatorProperties properties() const override {
    foundations::OperatorProperties p;
    p.latency = foundations::LatencyDecl{};
    p.tail = foundations::TailDecl{node_.tail().samples, true};
    p.min_block = sluice::Node::minBlock();
    return p;
  }

  int resolve(std::string_view a) const override {
    for (int k = 0; k < kCount; ++k)
      if (a == kKeys[k].address) return k;
    return -1;
  }
  bool setParam(int h, double v) override {
    if (h < 0 || h >= kCount || !std::isfinite(v)) return false;
    value_[h].store(v, std::memory_order_relaxed);
    if (id_[h]) node_.setParam(id_[h], kKeys[h].cls == Cls::Device ? 0.5 + v / (2 * kTrimRange) : v);   // the pick is the main thread's (PatchSlots::service)
    return true;
  }
  double getParam(int h) const override { return h >= 0 && h < kCount ? value_[h].load(std::memory_order_relaxed) : 0; }
  void setTransport(double bpm, int, int) override { bpm_ = bpm; }

  void process(const Sample* a, const Sample* b, Sample* c, Sample* d, std::uint32_t n) override {
    for (std::uint32_t i = 0; i < n; ++i) buf_[0][i] = float(a[i]), buf_[1][i] = float(b[i]);
    node_.process(buf_[0].data(), buf_[1].data(), buf_[2].data(), buf_[3].data(), n, bpm_);
    for (std::uint32_t i = 0; i < n; ++i) c[i] = buf_[2][i], d[i] = buf_[3][i];
  }

  // ---- rack::PatchHost, main thread
  const char* patch_key() const override { return kKeys[kPatchKey].address; }
  bool select(int pick, std::string& why) override {
    const sluice::FactoryLib& lib = library();
    if (pick < 0 || pick >= int(lib.host.size())) { why = "there is no such patch"; return false; }
    const sluice::HostPreset& h = lib.host[std::size_t(pick)];
    const sluice::LibEntry& e = lib.entries[h.entry];
    const sluice::LibPreset* p = nullptr;
    for (const auto& q : e.presets)
      if (q.id == h.presetId) p = &q;
    if (!p || e.snaps.empty()) { why = "it holds no sound"; return false; }
    if (p->macros) { why = "it sets macros, which the slot does not carry yet"; return false; }   // the saved pad leaves them to its host
    std::array<sluice::Patch, 4> corners;
    for (std::size_t c = 0; c < 4; ++c) {   // a corner that names no snapshot plays the first, as Sluice opens it
      std::size_t at = 0;
      for (std::size_t s = 0; s < e.snaps.size(); ++s)
        if (p->corners[c] && e.snaps[s].id == *p->corners[c]) at = s;
      corners[c] = e.snaps[at].patch;
    }
    sluice::CornerFinish finish;
    finish.tailSet = true;
    finish.tail = p->tail;
    return hand_over(std::move(corners), std::move(finish), why);
  }
  // As Node::loadPad, but without X and Y: they are the slot's keys, which the audio thread may move meanwhile.
  bool load(std::string_view text, std::string& why) override {
    if (text.size() > sluice::kPadBudget) { why = "it is longer than Sluice reads"; return false; }
    sluice::Pad pad;
    if (!sluice::padRead(text, pad, why)) return false;
    sluice::CornerFinish finish;
    finish.tailSet = pad.tailSet;
    finish.tail = pad.tail;
    if (pad.held >= 0) {   // macros that stay put open at corner A's positions, as Node::loadPad opens them
      finish.macros.emplace();
      for (int m = 0; m < pad.held; ++m) finish.macros->push_back(std::size_t(m) < pad.c[0].macros.size() ? pad.c[0].macros[std::size_t(m)].value : 0.0);
    }
    return hand_over(std::move(pad.c), std::move(finish), why);
  }
  std::string bytes() override { return node_.savePad(); }
  void collect() override {
    if (returned_.exchange(false, std::memory_order_acq_rel)) (void)node_.collect();
  }
  bool wants_main() const override { return returned_.load(std::memory_order_acquire); }

  // ---- the admission harness's part. The slot keeps the patch (PatchHost), so the module's own state text is the same pad.
  std::size_t stateBudget() const override { return sluice::kPadBudget; }
  std::size_t saveState(char*, std::size_t) const override { return 0; }
  bool stageState(std::string_view) override { return false; }
  bool adoptStaged() override { return false; }
  bool parsePatch(std::string_view, Patch&, std::string* error) const override {
    if (error) *error = "a Sluice patch is its own text (rack::PatchHost)";
    return false;
  }
  std::string writePatch(const Patch&) const override { return ""; }
  bool stagePatch(const Patch&) override { return false; }
  double macroValue(const Bind&, double) const override { return 0; }
  Meters meters() const override { return {}; }   // the slot's
  void clearMeters() override {}
  std::uint64_t nonFiniteCount() const override { return node_.nonFinite().count; }
  bool nonFiniteLatched() const override { return node_.nonFinite().latched; }
  void clearNonFiniteLatch() override { node_.clearNonFinite(); }
  bool plantNonFiniteState() override { return false; }
  Settings dryProbe() const override { return {{"sluice.mixOverride", 1}, {"sluice.dryWet", 0}}; }
  bool dryExact() const override { return true; }
  Settings stressProbe() const override { return {{"sluice.mixOverride", 1}, {"sluice.dryWet", 1}, {"sluice.x", 0.4}, {"sluice.y", 0.7}}; }

 private:
  bool hand_over(std::array<sluice::Patch, 4> corners, sluice::CornerFinish finish, std::string& why) {
    node_.setCorners(std::move(corners), false, std::move(finish), std::nullopt);
    why = node_.refusal();
    return why.empty();
  }

  sluice::Node node_;
  std::uint32_t id_[kCount] = {};
  std::atomic<double> value_[kCount];
  std::atomic<bool> returned_{false};
  std::vector<float> buf_[4];
  double bpm_ = 120;
};

}  // namespace

ModuleInfo sluiceModule(const std::string&) {
  ModuleInfo info;
  info.name = "Sluice";
  info.make = [] { return std::make_unique<SluiceAdapter>(); };
  return info;
}

}  // namespace admission
