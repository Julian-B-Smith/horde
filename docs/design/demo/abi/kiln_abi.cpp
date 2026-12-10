// kiln_abi.cpp: a flat C surface over Kiln's two shipping modules (kiln::Eq, kiln::DriveModule) for the job demo's
// FX chain (GUI-78). Compiled by docs/design/demo/build.py against Kiln's own core/ from its origin/main; nothing here
// changes Kiln's DSP: every call goes to its Module interface (core/include/kiln/module.h).
// Slot 0 is the EQ, slot 1 the Drive. Keys cross through fx_key() (NUL-terminated), audio through fx_io(): four planar
// buffers of kBlock doubles, inL, inR, outL, outR, the AudioWorklet's render quantum. Nothing allocates after fx_init.
#include <cstring>
#include <string_view>
#include "kiln/drive.h"
#include "kiln/eq.h"
#include "kiln/manifest.h"
#include <string>

namespace {
constexpr int kBlock = 128;
double io[4 * kBlock];
char key[96];
kiln::Eq eq;
kiln::DriveModule drive;
kiln::Module* slot(int s) { return s == 0 ? static_cast<kiln::Module*>(&eq) : s == 1 ? static_cast<kiln::Module*>(&drive) : nullptr; }
}  // namespace

extern "C" {
double* fx_io() { return io; }
char* fx_key() { return key; }
int fx_block() { return kBlock; }
int fx_init(int s, double sr) { auto* m = slot(s); return m && m->prepare(sr, kBlock) ? 1 : 0; }
int fx_set(int s, double v) {
  auto* m = slot(s); if (!m) return 0;
  const auto h = m->resolve(std::string_view(key, std::strlen(key)));
  return h && m->setParam(*h, v) ? 1 : 0;
}
double fx_get(int s) {
  auto* m = slot(s); if (!m) return 0;
  const auto h = m->resolve(std::string_view(key, std::strlen(key)));
  return h ? m->getParam(*h) : -1e300;
}
void fx_proc(int s, int n) { if (auto* m = slot(s); m && n > 0 && n <= kBlock) m->process(io, io + kBlock, io + 2 * kBlock, io + 3 * kBlock, n); }
void fx_reset(int s) { if (auto* m = slot(s)) m->reset(); }
// The module's manifest text, as horde's admission reads it (kiln::manifestJson): the build reads it once, off the
// audio path, to generate the demo's rack rows from what the module declares today.
const char* fx_manifest(int s) {
  static std::string text;
  auto* m = slot(s); if (!m) return "";
  text = kiln::manifestJson(s == 0 ? "eq" : "drive", m->declared(), m->manifest());
  return text.c_str();
}
}
