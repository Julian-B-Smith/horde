// echo_abi.cpp: a flat C surface over Echo's shipping engine (echo::Echo, header-only) for the job demo's FX chain
// (GUI-78). Echo's repo treats this C++ as the reference and its lab's JavaScript as a listening twin, so the demo
// plays the C++. Compiled by docs/design/demo/build.py against Echo's core/include from its origin/main. Same surface
// as kiln_abi.cpp (one slot, 0), plus fx_tempo: Echo reads the host tempo per block (its process(…, bpm)).
#include <cstring>
#include <string_view>
#include "echo/engine.h"

namespace {
constexpr int kBlock = 128;
double io[4 * kBlock];
char key[96];
double bpm = 120.0;
echo::Echo* eng = nullptr;
}  // namespace

extern "C" {
double* fx_io() { return io; }
char* fx_key() { return key; }
int fx_block() { return kBlock; }
// prepare() sizes the delay line at the running rate: it allocates, once, here, before the first block.
int fx_init(int s, double sr) {
  if (s != 0) return 0;
  static echo::Echo inst;
  eng = &inst;
  eng->prepare(sr, kBlock);
  return 1;
}
int fx_set(int s, double v) { return s == 0 && eng && eng->setParam(std::string_view(key, std::strlen(key)), v) ? 1 : 0; }
void fx_tempo(double b) { bpm = b; }
void fx_proc(int s, int n) { if (s == 0 && eng && n > 0 && n <= kBlock) eng->process(io, io + kBlock, io + 2 * kBlock, io + 3 * kBlock, n, bpm); }
void fx_reset(int) { if (eng) eng->reset(); }
}
