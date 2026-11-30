// mangle_adapter.cpp — Mangle's hosted module (mangle::MangleModule) behind admission::Module
// (ROADMAP B726; Mangle seq 8, integrations/mangle/brief-admission-adapter.md). Everything
// Mangle-specific the admission rows need lives here and nowhere else (ADR-295): the handle type,
// the manifest's mapping onto contract §4.1, the declared switch methods, the test seam for row
// A9 and the probe settings.
//
// Mangle's interface (mangle/module.h) is a port of Kiln's, so this file has kiln_adapter.cpp's
// shape. Mangle's reference adapter (integrations/mangle/reference-adapters/mangle_adapter.cpp.txt)
// was read as reference only. Differences from it, on purpose:
//   - an enum crosses the boundary by an explicit switch, never a chain of ternaries that ends in a
//     default (a renumbering on either side then fails to compile or reads Undeclared);
//   - the latency's residual and sign are carried across, not just its samples;
//   - dryExact() is declared (module.h made it pure after the reference was written): Mangle's dry
//     probe is exact, out = in x the I/O gains sample for sample (mangle_module.h, kDryProbe).
//
// WHAT IS READ FROM MANGLE, NEVER COPIED (B726's acceptance). The probes are mangle::kDryProbe and
// mangle::kStressProbe; A9's seam is mangle::plantNonFiniteState; the manifest text, with its
// memory_bytes, is mangle::moduleManifestJson(); a flip key's transitionS is the manifest's own
// transition_s (Mangle's brief §3: it repeats the switch length by Mangle's own declaration, so
// unlike Kiln's adapter this does not substitute sw.length_s). When Phase 2 restates the tail or
// the memory figure, nothing here changes.
//
// Built against a Mangle tree that tools/admission_check.py locates ($HORDE_MANGLE_DIR); mangle_core
// is built by Mangle's own CMake (tools/admission/CMakeLists.txt), so its arithmetic flags are
// Mangle's own (-ffp-contract=off, PRIVATE). Nothing here, and nothing the build writes, touches
// that tree.
#include "module.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "mangle/mangle_module.h"
#include "mangle/patch.h"

namespace admission {
namespace {

Cls classOf(mangle::ParamClass c) {
  switch (c) {
    case mangle::ParamClass::Morph: return Cls::Morph;
    case mangle::ParamClass::Flip: return Cls::Flip;
    case mangle::ParamClass::Device: return Cls::Device;
    case mangle::ParamClass::Undeclared: break;
  }
  return Cls::None;
}

// THE SWITCH METHODS, as Mangle's manifest states them (`switch` object). "crossfade" maps to the
// contract's equal-gain crossfade only with law "equal-gain" (§12.1 admits no other law), so any
// other law reads Undeclared and A11 refuses it.
Switch switchOf(const mangle::SwitchDecl& d) {
  switch (d.method) {
    case mangle::SwitchMethod::Crossfade: return d.law == "equal-gain" ? Switch::EqualGainCrossfade : Switch::Undeclared;
    case mangle::SwitchMethod::Gate: return Switch::Gate;
    case mangle::SwitchMethod::SeededJump: return Switch::SeededJump;
    case mangle::SwitchMethod::Silent: return Switch::Silent;
    case mangle::SwitchMethod::Undeclared: break;
  }
  return Switch::Undeclared;
}
const char* methodName(mangle::SwitchMethod m) {
  switch (m) {
    case mangle::SwitchMethod::Crossfade: return "crossfade";
    case mangle::SwitchMethod::Gate: return "gate";
    case mangle::SwitchMethod::SeededJump: return "seeded-jump";
    case mangle::SwitchMethod::Silent: return "silent";
    case mangle::SwitchMethod::Undeclared: break;
  }
  return "undeclared";
}

mangle::Curve curveOf(const std::string& s) { return s == "exp" ? mangle::Curve::Exp : s == "log" ? mangle::Curve::Log : mangle::Curve::Lin; }
std::string curveName(mangle::Curve c) { return c == mangle::Curve::Exp ? "exp" : c == mangle::Curve::Log ? "log" : "lin"; }

mangle::Patch toMangle(const Patch& p) {
  mangle::Patch q;
  q.name = p.name;
  q.values = p.values;
  for (const auto& m : p.macros) {
    mangle::Macro qm;
    qm.label = m.label;
    qm.home = m.home;
    for (const auto& b : m.bind) qm.bind.push_back({b.address, b.lo, b.hi, curveOf(b.curve)});
    q.macros.push_back(std::move(qm));
  }
  return q;
}
Patch fromMangle(const mangle::Patch& q) {
  Patch p;
  p.name = q.name;
  p.values = q.values;
  for (const auto& m : q.macros) {
    Macro am;
    am.label = m.label;
    am.home = m.home;
    for (const auto& b : m.bind) am.bind.push_back({b.address, b.lo, b.hi, curveName(b.curve)});
    p.macros.push_back(std::move(am));
  }
  return p;
}

foundations::ResidualSign signOf(mangle::ResidualSign s) {
  switch (s) {
    case mangle::ResidualSign::kNone: return foundations::ResidualSign::kNone;
    case mangle::ResidualSign::kEarly: return foundations::ResidualSign::kEarly;
    case mangle::ResidualSign::kLate: return foundations::ResidualSign::kLate;
  }
  return foundations::ResidualSign::kNone;
}
foundations::OperatorProperties propertiesOf(const mangle::OperatorProperties& o) {
  foundations::OperatorProperties f;
  if (o.latency) f.latency = foundations::LatencyDecl{o.latency->samples, o.latency->residual, signOf(o.latency->sign)};
  if (o.tail) f.tail = foundations::TailDecl{o.tail->samples, o.tail->may_change};
  f.min_block = o.min_block;
  if (o.load) f.load = foundations::LoadDecl{o.load->transition_samples};
  return f;
}

// Mangle's probe constants (mangle_module.h), read at run time so they cannot drift from Mangle's.
template <std::size_t N>
Settings settingsOf(const std::array<mangle::ProbeSetting, N>& v) {
  Settings s;
  for (const auto& p : v) s.emplace_back(std::string(p.key), p.value);
  return s;
}

class MangleAdapter final : public Module {
 public:
  std::vector<ParamSpec> manifest() const override {
    std::vector<ParamSpec> v;
    for (const auto& s : m_.manifest()) {
      ParamSpec p;
      p.address = std::string(s.key);
      p.unit = s.unit ? std::string(*s.unit) : "";
      p.unitDeclared = s.unit.has_value();
      p.cls = classOf(s.cls);
      p.rateDeclared = s.rate != mangle::RateClass::Undeclared;
      p.min = s.min;
      p.max = s.max;
      p.def = s.def;
      p.steps = s.steps;
      p.transitionS = s.transition_s;
      if (p.cls == Cls::Flip) {
        p.sw = switchOf(s.sw);
        p.switchSource = std::string("Mangle manifest switch.method \"") + methodName(s.sw.method) + "\" law \"" + std::string(s.sw.law) + "\"";
      }
      v.push_back(std::move(p));
    }
    return v;
  }
  // As it ships: the shell's manifest text plus memory_bytes, what `--manifest-json` prints.
  std::string manifestJson() const override { return mangle::moduleManifestJson(); }
  Declared declared() const override {
    const auto d = m_.declared();
    return {d.changes_image, d.changes_level, false};   // Mangle declares no morph position
  }
  bool prepare(double sr, std::uint32_t mb) override { return m_.prepare(sr, mb); }
  void reset() override { m_.reset(); }
  foundations::OperatorProperties properties() const override { return propertiesOf(m_.properties()); }
  int resolve(std::string_view a) const override {
    const auto h = m_.resolve(a);
    return h ? h->row : -1;
  }
  bool setParam(int h, double v) override { return m_.setParam(mangle::ParamHandle{h}, v); }
  double getParam(int h) const override { return m_.getParam(mangle::ParamHandle{h}); }
  void process(const Sample* a, const Sample* b, Sample* c, Sample* d, std::uint32_t n) override { m_.process(a, b, c, d, n); }
  std::size_t stateBudget() const override { return m_.stateBudget(); }
  std::size_t saveState(char* o, std::size_t cap) const override { return m_.saveState(o, cap); }
  bool stageState(std::string_view t) override { return m_.stageState(t); }
  bool adoptStaged() override { return m_.adoptStaged(); }
  bool parsePatch(std::string_view t, Patch& o, std::string* e) const override {
    mangle::Patch q;
    if (!m_.parsePatch(t, q, e)) return false;
    o = fromMangle(q);
    return true;
  }
  std::string writePatch(const Patch& p) const override { return m_.writePatch(toMangle(p)); }
  bool stagePatch(const Patch& p) override { return m_.stagePatch(toMangle(p)); }
  double macroValue(const Bind& b, double v) const override { return mangle::macroValue(mangle::Bind{b.address, b.lo, b.hi, curveOf(b.curve)}, v); }
  Meters meters() const override {
    const auto x = m_.meters();
    return {x.inPeak, x.outPeak, x.inClip, x.outClip};
  }
  void clearMeters() override { m_.clearMeters(); }
  std::uint64_t nonFiniteCount() const override { return m_.nonFiniteCount(); }
  bool nonFiniteLatched() const override { return m_.nonFiniteLatched(); }
  void clearNonFiniteLatch() override { m_.clearNonFiniteLatch(); }
  // Mangle's own seam: a NaN in the running mode's level matcher, both channels. Always true.
  bool plantNonFiniteState() override { return mangle::plantNonFiniteState(m_); }
  Settings dryProbe() const override { return settingsOf(mangle::kDryProbe); }
  Settings stressProbe() const override { return settingsOf(mangle::kStressProbe); }
  bool dryExact() const override { return true; }

 private:
  mangle::MangleModule m_;
};

}  // namespace

// Mangle's factory presets: every regular, non-dot file under presets/factory/ (today one,
// "Classic", with no extension), sorted by name. A file that cannot be read is skipped, not an
// empty preset: the row then judges the presets that exist.
ModuleInfo mangleModule(const std::string& tree) {
  ModuleInfo info;
  info.name = "Mangle";
  info.make = [] { return std::make_unique<MangleAdapter>(); };
  namespace fs = std::filesystem;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(fs::path(tree) / "presets" / "factory", ec)) {
    if (!e.is_regular_file() || e.path().filename().string().front() == '.') continue;
    std::ifstream f(e.path(), std::ios::binary);
    if (!f) continue;
    std::stringstream ss;
    ss << f.rdbuf();
    info.presets.emplace_back(e.path().filename().string(), ss.str());
  }
  std::sort(info.presets.begin(), info.presets.end());
  return info;
}

}  // namespace admission
