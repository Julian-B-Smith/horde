// bulwark_adapter.cpp — Bulwark's two faces (its limiter and its compressor) behind admission::Module. Everything
// Bulwark-specific the rack and the admission rows need lives here and nowhere else (ADR-295).
//
// ONE FILE FOR BOTH FACES: one class, bulwark::Bulwark, built with a Face. What differs is read from Bulwark's own tables.
//
// Bulwark is header-only and its header set carries its own copy of FOUNDATIONS' registry.h, not byte-identical to the
// rack's pin. Its include directories must come first for this file, and no other file of a build may see both (the
// recipe and tools/admission/CMakeLists.txt do both); fx_operator.h, the one header the rack shares, is identical.
#include "module.h"

#include <array>
#include <atomic>
#include <cmath>
#include <span>
#include <string>
#include <vector>

#include "bulwark/abi.h"
#include "bulwark/presetfile.h"
#include "bulwark/switches.h"

namespace admission {
namespace {

using bulwark::Face;

Cls classOf(bulwark::Morph m) {
  switch (m) {
    case bulwark::Morph::Continuous: return Cls::Morph;
    case bulwark::Morph::Jump: return Cls::Flip;
    case bulwark::Morph::Device: return Cls::Device;
    default: break;
  }
  return Cls::None;
}
double linearPeak(double db) { return db <= -120 ? 0.0 : std::pow(10.0, db / 20); }

class BulwarkAdapter final : public Module {
 public:
  explicit BulwarkAdapter(Face face) : face_(face), m_(face), table_(bulwark::state::table(face)) {
    for (const auto& d : table_) handle_.push_back(*m_.resolve(d.address.path()));
  }

  std::vector<ParamSpec> manifest() const override {
    std::vector<ParamSpec> v;
    for (std::size_t i = 0; i < table_.size(); ++i) {
      const auto& d = table_[i];
      ParamSpec p;
      p.address = std::string(d.address.path());
      p.unit = std::string(face_ == Face::Limiter ? bulwark::kLimUnits[i] : bulwark::kUnits[i]);
      if (p.unit == "bool" || p.unit == "enum") p.unit.clear();
      p.unitDeclared = true;
      p.cls = classOf(face_ == Face::Limiter ? bulwark::kLimMorph[i] : bulwark::kMorph[i]);
      p.rateDeclared = true;
      p.min = d.min_value;
      p.max = d.max_value;
      p.def = d.default_value;
      p.transitionS = bulwark::kRampSec;
      p.steps = stepsOf(i);
      if (const bulwark::SwitchRow* s = p.cls == Cls::Flip ? bulwark::switchRowFor(p.address) : nullptr) {
        p.sw = s->method == bulwark::SwitchMethod::Crossfade ? Switch::EqualGainCrossfade : Switch::SeededJump;
        p.switchSource = "Bulwark's switch declaration (switches.h): " + bulwark::contractSwitchJson(*s);
        p.transitionS = s->lengthMs / 1000;
      }
      v.push_back(std::move(p));
    }
    return v;
  }
  std::string manifestJson() const override { return transcribedManifest(face_ == Face::Limiter ? "limiter" : "compressor"); }   // Bulwark's lock holds both faces
  Declared declared() const override {
    const auto c = m_.contract();
    return {c.changes_image, c.changes_level, false, face_ != Face::Limiter};
  }

  bool prepare(double sr, std::uint32_t mb) override {
    if (!(sr > 0) || mb < 1) return false;   // Bulwark's own prepare throws here
    m_.prepare(sr, int(mb));
    return true;
  }
  void reset() override { m_.reset(); }
  foundations::OperatorProperties properties() const override { return m_.properties(); }

  int resolve(std::string_view a) const override {
    for (std::size_t i = 0; i < table_.size(); ++i)
      if (table_[i].address.path() == a) return int(i);
    return -1;
  }
  // A patch's stepped key goes to its nearest step here; Bulwark reads its switches by a half. The rack sends whole steps only.
  bool setParam(int h, double v) override {
    if (!known(h)) return false;
    const auto& d = table_[std::size_t(h)];
    if (const int gaps = stepsOf(std::size_t(h)) - 1; gaps > 0 && !bulwark::state::isDevice(face_, std::size_t(h))) {
      const double gap = (d.max_value - d.min_value) / gaps;
      v = d.min_value + gap * std::round((v - d.min_value) / gap);
    }
    return m_.setParam(handle_[std::size_t(h)], v);
  }
  double getParam(int h) const override { return known(h) ? m_.getParam(table_[std::size_t(h)].address.path()).value_or(0) : 0; }

  void process(const Sample* a, const Sample* b, Sample* c, Sample* d, std::uint32_t n) override { m_.process(a, b, c, d, int(n)); }

  std::size_t stateBudget() const override { return bulwark::state::kMaxCornerStateBytes; }
  std::size_t saveState(char* out, std::size_t cap) const override {
    const std::string s = m_.saveState();
    if (s.size() > cap) return 0;
    s.copy(out, s.size());
    return s.size();
  }
  // Two steps, as RS-6.6 asks: parse here (no allocation; the instance untouched), land the values on the audio thread.
  bool stageState(std::string_view text) override {
    if (ready_.load(std::memory_order_acquire)) return false;
    if (text.size() > stateBudget() || bulwark::state::parse(face_, text, staged_)) return false;
    ready_.store(true, std::memory_order_release);
    return true;
  }
  bool adoptStaged() override {
    if (!ready_.load(std::memory_order_acquire)) return false;
    // Bulwark's own patch load, not setParam: a load lands at once, a move ramps.
    std::array<bulwark::StateEntry, bulwark::state::kMaxKeys> given{};
    std::size_t n = 0;
    for (std::size_t i = 0; i < table_.size(); ++i)
      if (staged_.has[i]) given[n++] = {table_[i].address.path(), staged_.v[i]};
    const bool ok = m_.loadState(std::span<const bulwark::StateEntry>(given.data(), n));
    ready_.store(false, std::memory_order_release);
    return ok;
  }

  // A patch is the module's corner text, the values alone. The macros Bulwark's compressor offers (its `slots` blob) stay
  // in its preset file until the rack hosts macros: a patch with any is refused here, never dropped.
  bool parsePatch(std::string_view text, Patch& out, std::string* error) const override {
    bulwark::state::Parsed p;
    if (const char* why = bulwark::state::parse(face_, text, p, /*cornerOnly=*/true)) {
      if (error) *error = why;
      return false;
    }
    out = Patch{};
    for (std::size_t i = 0; i < table_.size(); ++i)
      if (p.has[i]) out.values.emplace_back(std::string(table_[i].address.path()), p.v[i]);
    return true;
  }
  std::string writePatch(const Patch& p) const override {
    if (!p.macros.empty()) return "";
    const std::string text = bulwark::state::write(face_, valuesOf(p));
    return text.substr(0, text.find(bulwark::state::kDeviceMarker));
  }
  bool stagePatch(const Patch& p) override {
    if (ready_.load(std::memory_order_acquire) || !p.macros.empty()) return false;
    bulwark::state::Parsed s;
    for (const auto& [k, v] : p.values) {
      const int i = resolve(k);
      if (i < 0 || !bulwark::state::acceptable(face_, table_[std::size_t(i)], v)) return false;
      if (bulwark::state::isDevice(face_, std::size_t(i))) return false;
      s.v[std::size_t(i)] = v;
      s.has[std::size_t(i)] = true;
    }
    staged_ = s;
    ready_.store(true, std::memory_order_release);
    return true;
  }
  double macroValue(const Bind& b, double v) const override {
    const auto c = b.curve == "exp" ? bulwark::Curve::Exp : b.curve == "log" ? bulwark::Curve::Log : bulwark::Curve::Lin;
    return bulwark::evalBinding({b.address, b.lo, b.hi, c}, v);
  }

  // Bulwark's meters read and clear in one call, so what a read takes is kept here until the caller clears it.
  Meters meters() const override {
    take();
    return {inPeak_, outPeak_, inClip_, outClip_};
  }
  void clearMeters() override {
    take();
    m_.clearLatches();
    inPeak_ = outPeak_ = 0;
    inClip_ = outClip_ = false;
  }
  std::uint64_t nonFiniteCount() const override {
    take();
    return bad_;
  }
  bool nonFiniteLatched() const override { return nonFiniteCount() != badCleared_; }
  void clearNonFiniteLatch() override { badCleared_ = nonFiniteCount(); }

  bool plantNonFiniteState() override {
    if (face_ == Face::Limiter) return false;   // its state seam is compiled out of a product build: A9 says NOT RUN
    m_.poisonAudioStateForTest(0, 0);
    return true;
  }
  // The limiter below its ceiling is its input, delayed; the compressor's own bypass at unity is its input.
  Settings dryProbe() const override { return face_ == Face::Limiter ? Settings{{"lim.on", 0}} : Settings{{"comp.bypass", 1}}; }
  bool dryExact() const override { return face_ != Face::Limiter; }
  Settings stressProbe() const override {
    if (face_ == Face::Limiter) return {{"io.inGain", 18}, {"lim.ceiling", -6}, {"lim.autoRel", 1}, {"lim.relShort", 5}};
    return {{"comp.thr", -30}, {"comp.ratio", 10}, {"comp.atk", 1}, {"comp.rel", 50}, {"comp.regen", 0.5}, {"comp.makeup", 6}, {"comp.bands", 3}};
  }

 private:
  bool known(int h) const { return h >= 0 && std::size_t(h) < table_.size(); }
  std::vector<double> valuesOf(const Patch& p) const {
    std::vector<double> v;
    for (const auto& d : table_) v.push_back(d.default_value);
    for (const auto& [k, x] : p.values)
      if (const int i = resolve(k); i >= 0) v[std::size_t(i)] = x;
    return v;
  }
  void take() const {
    const bulwark::Meters r = m_.meters();
    inPeak_ = std::max(inPeak_, linearPeak(r.inPeak));
    outPeak_ = std::max(outPeak_, linearPeak(r.outPeak));
    inClip_ = inClip_ || r.clipIn;
    outClip_ = outClip_ || r.clipOut;
    bad_ = r.nonfinite;
  }

  int stepsOf(std::size_t i) const {   // 0 where the key is continuous
    int n = 0;
    if (table_[i].type == foundations::ValueType::kScalar) return n;
    for (const auto& label : (face_ == Face::Limiter ? bulwark::kLimMeta[i] : bulwark::kMeta[i]).labels) n += !std::string_view(label).empty();
    return n;
  }

  Face face_;
  mutable bulwark::Bulwark m_;   // meters() is a read-and-clear, so not const in Bulwark
  std::span<const foundations::ParamDesc> table_;
  std::vector<bulwark::ParamHandle> handle_;
  bulwark::state::Parsed staged_;
  std::atomic<bool> ready_{false};
  mutable double inPeak_ = 0, outPeak_ = 0;
  mutable bool inClip_ = false, outClip_ = false;
  mutable std::uint64_t bad_ = 0;
  std::uint64_t badCleared_ = 0;
};

// Bulwark's count of a corner (ADR-401; its state.h, checkCornerSize): the corner block and the slots blob beside it.
std::size_t cornerBytes(const std::string& corner, const std::string& slots) {
  return corner.size() - corner.find(bulwark::state::kCornerMarker) + slots.size();
}

}  // namespace

ModuleInfo bulwarkLimiterModule(const std::string&) {
  ModuleInfo info;
  info.name = "Bulwark limiter";
  info.make = [] { return std::make_unique<BulwarkAdapter>(Face::Limiter); };
  // Bulwark ships no limiter presets, so its count is of the longest corner it can write.
  Patch worst;
  for (const auto& p : info.make()->manifest())
    if (p.cls != Cls::Device) worst.values.emplace_back(p.address, p.steps ? p.max : p.min + (p.max - p.min) * 0.123456789012345678);
  info.own.emplace_back("worst-case", cornerBytes(info.make()->writePatch(worst), ""));
  return info;
}
ModuleInfo bulwarkCompModule(const std::string&) {
  ModuleInfo info;
  info.name = "Bulwark compressor";
  info.make = [] { return std::make_unique<BulwarkAdapter>(Face::Compressor); };
  for (const auto& p : bulwark::factorySet()) {
    const std::string corner = bulwark::presetfile::cornerTextAtHome(p);
    info.presets.emplace_back(std::string(p.id), corner);
    info.own.emplace_back(std::string(p.id), cornerBytes(corner, bulwark::presetfile::slotsText(p)));
  }
  return info;
}

}  // namespace admission
