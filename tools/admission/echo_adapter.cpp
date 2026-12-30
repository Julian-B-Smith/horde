// echo_adapter.cpp — Echo (echo/engine.h, header-only) behind admission::Module. Everything Echo-specific the rack and the
// admission rows need lives here and nowhere else (ADR-295).
//
// Echo takes the tempo and the meter with every process() call (ADR-420). setTransport() keeps the last ones the rack
// sent; until one comes it plays at 120 in 4/4, Echo's own reading of a host that says nothing.
#include "module.h"

#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "echo/engine.h"
#include "echo/presets.h"
#include "echo/state.h"

namespace admission {
namespace {

Cls classOf(echo::Morph m) {
  switch (m) {
    case echo::Morph::Continuous: return Cls::Morph;
    case echo::Morph::Jump: return Cls::Flip;
    case echo::Morph::Device: return Cls::Device;
  }
  return Cls::None;
}

// Echo's C++ table carries no switch methods; these are spec/params.json's at the pin (the rack reads that file itself).
// time.mode and time.div go by time.change: a repitch is a seeded jump, the other two are crossfades.
Switch switchOf(int k) {
  switch (k) {
    case echo::kTimeMode: case echo::kDiv: case echo::kModShape: case echo::kModSeed: return Switch::SeededJump;
    case echo::kChange: case echo::kLaw: case echo::kTempoMode: return Switch::Silent;
    default: return Switch::EqualGainCrossfade;
  }
}

class EchoAdapter final : public Module {
 public:
  std::vector<ParamSpec> manifest() const override {
    std::vector<ParamSpec> v;
    for (int k = 0; k < echo::kNumParams; ++k) {
      const echo::ParamDef& d = echo::kParams[std::size_t(k)];
      ParamSpec p;
      p.address = std::string(d.key);
      p.unit = std::string(d.unit);
      p.unitDeclared = true;
      p.cls = classOf(d.morph);
      p.rateDeclared = !d.rate.empty();
      p.min = d.min;
      p.max = d.max;
      p.def = d.def;
      p.transitionS = 0.02;
      if (d.stepped) p.steps = d.labels.empty() ? int(d.max - d.min) + 1 : int(d.labels.size());
      if (p.cls == Cls::Flip) {
        p.sw = switchOf(k);
        p.switchSource = "spec/params.json's switch declaration";
        p.transitionS = p.sw == Switch::EqualGainCrossfade ? 0.02 : k == echo::kModShape ? 0.25 : 0;
      }
      v.push_back(std::move(p));
    }
    return v;
  }
  std::string manifestJson() const override { return transcribedManifest("echo"); }   // Echo ships spec/params.json, in a shape of its own
  Declared declared() const override { return {true, true, false, false}; }   // SPEC 16: ping-pong and mid/side move the image

  bool prepare(double sr, std::uint32_t mb) override {
    if (!(sr > 0) || mb < 1) return false;
    m_.prepare(sr, int(mb));
    return true;
  }
  void reset() override { m_.reset(); }
  foundations::OperatorProperties properties() const override { return m_.properties(); }

  int resolve(std::string_view a) const override { return m_.resolve(a).value_or(-1); }
  // A stepped key's value goes to the nearest step here: Echo's three filter switches read 0.5 as half on. The rack sends
  // whole steps only.
  bool setParam(int h, double v) override {
    return h >= 0 && h < echo::kNumParams && m_.setParam(h, echo::kParams[std::size_t(h)].stepped ? std::round(v) : v);
  }
  double getParam(int h) const override { return m_.getParam(h); }

  void setTransport(double bpm, int num, int den) override { bpm_ = bpm, num_ = num, den_ = den; }
  void process(const Sample* a, const Sample* b, Sample* c, Sample* d, std::uint32_t n) override {
    m_.process(a, b, c, d, int(n), bpm_, num_, den_);
  }

  std::size_t stateBudget() const override { return echo::state::kMaxBytes; }
  std::size_t saveState(char* out, std::size_t cap) const override { return m_.saveState(out, cap); }
  bool stageState(std::string_view text) override { return m_.stageState(text); }
  bool adoptStaged() override { return m_.adoptStaged(); }

  // A patch is Echo's state text without its device block, and has no macros (Echo offers none, its D-050).
  bool parsePatch(std::string_view text, Patch& out, std::string* error) const override {
    if (text.find(echo::state::kDeviceHeader) != std::string_view::npos) return no(error, "a patch carries no device keys");
    echo::state::Values v{};
    const char* why = "";
    if (!echo::state::parse(std::string(text) + device(), v, &why)) return no(error, why);
    out = Patch{};
    for (int k = 0; k < echo::kNumParams; ++k)
      if (echo::kParams[std::size_t(k)].morph != echo::Morph::Device) out.values.emplace_back(std::string(echo::kParams[std::size_t(k)].key), v[std::size_t(k)]);
    return true;
  }
  std::string writePatch(const Patch& p) const override {
    const std::optional<echo::state::Values> v = valuesOf(p);
    char text[echo::state::kMaxBytes];
    const std::size_t n = v ? echo::state::write(*v, text, sizeof text) : 0;
    const std::string s(text, n);
    return s.substr(0, s.find(echo::state::kDeviceHeader));
  }
  bool stagePatch(const Patch& p) override {
    const std::string text = writePatch(p);
    if (text.empty()) return false;
    // The device keys are the instance's: a patch load leaves them where they are.
    echo::state::Values v{};
    if (!echo::state::parse(text + device(), v)) return false;
    v[echo::kInGain] = m_.getParam(echo::kInGain);
    v[echo::kOutGain] = m_.getParam(echo::kOutGain);
    char whole[echo::state::kMaxBytes];
    return m_.stageState(std::string_view(whole, echo::state::write(v, whole, sizeof whole)));
  }
  double macroValue(const Bind&, double) const override { return 0; }

  Meters meters() const override {
    const auto i = m_.inputMeter(), o = m_.outputMeter();
    return {i.peak, o.peak, i.clip, o.clip};
  }
  void clearMeters() override { m_.clearMeters(); }
  std::uint64_t nonFiniteCount() const override { return m_.nonFiniteCount(); }
  bool nonFiniteLatched() const override { return m_.nonFiniteLatched(); }
  void clearNonFiniteLatch() override { m_.clearLatches(); }

  bool plantNonFiniteState() override { return false; }   // Echo has no seam for it: A9 says NOT RUN
  Settings dryProbe() const override { return {{"mix", 0}}; }
  bool dryExact() const override { return true; }
  Settings stressProbe() const override {
    return {{"mix", 60}, {"time.mode", 0}, {"time.ms", 40}, {"fb.amount", 90}, {"filt.in.on", 1}, {"filt.out.on", 1}, {"mod.depthMs", 4}, {"mod.spread", 100}};
  }

 private:
  static bool no(std::string* error, const char* why) {
    if (error) *error = why;
    return false;
  }
  static std::string device() {
    echo::state::Values v{};
    for (int k = 0; k < echo::kNumParams; ++k) v[std::size_t(k)] = echo::kParams[std::size_t(k)].def;
    char text[echo::state::kMaxBytes];
    const std::string s(text, echo::state::write(v, text, sizeof text));
    return s.substr(s.find(echo::state::kDeviceHeader));
  }
  std::optional<echo::state::Values> valuesOf(const Patch& p) const {
    if (!p.macros.empty()) return std::nullopt;
    echo::state::Values v{};
    for (int k = 0; k < echo::kNumParams; ++k) v[std::size_t(k)] = echo::kParams[std::size_t(k)].def;
    for (const auto& [key, x] : p.values) {
      const int k = resolve(key);
      if (k < 0) return std::nullopt;
      const echo::ParamDef& d = echo::kParams[std::size_t(k)];
      if (d.morph == echo::Morph::Device || !(x >= d.min && x <= d.max) || (d.stepped && x != std::floor(x))) return std::nullopt;
      v[std::size_t(k)] = x;
    }
    return v;
  }

  echo::Echo m_;
  double bpm_ = 120;
  int num_ = 4, den_ = 4;
};

}  // namespace

ModuleInfo echoModule(const std::string&) {
  ModuleInfo info;
  info.name = "Echo";
  info.make = [] { return std::make_unique<EchoAdapter>(); };
  const EchoAdapter writer;
  for (const auto& p : echo::presets::factory()) {
    Patch q;
    q.name = p.id;
    for (const auto& kv : echo::presets::patchOf(p.defaults)) q.values.emplace_back(std::string(kv.key), kv.value);
    info.presets.emplace_back(p.id, writer.writePatch(q));
  }
  return info;
}

}  // namespace admission
