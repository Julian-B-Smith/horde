// mangle_abi.cpp: a flat C surface over Mangle's shipping module (mangle::MangleModule, six crush modes) for the job
// demo's FX chain (GUI-78). Compiled by docs/design/demo/build.py against Mangle's core/ from its origin/main; every
// call goes to its Module interface (core/include/mangle/mangle_module.h). Same surface as kiln_abi.cpp, one slot (0).
#include <cstring>
#include <string_view>
#include "mangle/mangle_module.h"
#include <string>

namespace {
constexpr int kBlock = 128;
double io[4 * kBlock];
char key[96];
mangle::MangleModule mod;
}  // namespace

extern "C" {
double* fx_io() { return io; }
char* fx_key() { return key; }
int fx_block() { return kBlock; }
int fx_init(int s, double sr) { return s == 0 && mod.prepare(sr, kBlock) ? 1 : 0; }
int fx_set(int s, double v) {
  if (s != 0) return 0;
  const auto h = mod.resolve(std::string_view(key, std::strlen(key)));
  return h && mod.setParam(*h, v) ? 1 : 0;
}
double fx_get(int s) {
  const auto h = mod.resolve(std::string_view(key, std::strlen(key)));
  return s == 0 && h ? mod.getParam(*h) : -1e300;
}
void fx_proc(int s, int n) { if (s == 0 && n > 0 && n <= kBlock) mod.process(io, io + kBlock, io + 2 * kBlock, io + 3 * kBlock, n); }
void fx_reset(int) { mod.reset(); }
// The manifest text horde's admission reads (mangle::moduleManifestJson); the build reads it once for the rack rows.
const char* fx_manifest(int) {
  static std::string text;
  text = mangle::moduleManifestJson();
  return text.c_str();
}
}
