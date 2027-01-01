#pragma once
// The sounds the plug-in comes with, as gen_tests and gen_bank write them, shared by the plug-in and its smoke test so both
// play the same states: Init, the test patches (test_bank.json), then the demos (demo_bank.json).
// The morph: four corners and its settings and modes. A setting is D.2's key and its v (morph_core.h); a mode the page's
// names (`modes` message).
struct DemoSetting { const char* key; double v; };
struct DemoMode { const char* key; const char* mode; int count; };
struct EmbeddedMorph {
  const char* description;
  const char* const* corners;   // A to D, each the engine's version-1 state text; corners[0] is the preset's own state
  const DemoSetting* settings; int n_settings;
  const DemoMode* modes; int n_modes;
};
// glide_s and glide_always: B.1's `glide` (in seconds) and `glideAlways`, which the plug-in plays as 10.3's glide (B632).
// morph: its own corners and settings, or null for a sound that fills all four corners with one.
// fx (B714 S2): the patch's FX as the chunk's `fx` section writes them (tools/rack/chunk.h), which a load of this
// entry replaces the rack's with (RS-6.15); empty is the dry patch (ADR-410 ruling 2).
// moves: ENV 2 or 3 on oscN.tablePos, per note, `amount` of the table at full level. mod: a whole modulation in the
// document's form (mod_patch.h), which then stands instead of the moves.
struct TableMove { int env, osc; double amount; };
struct EmbeddedPreset {
  const char* name; const char* state; double glide_s; bool glide_always;
  const EmbeddedMorph* morph = nullptr;
  const char* fx = "";
  const TableMove* moves = nullptr; int n_moves = 0;
  const char* mod = "";
};
#include "bank_embedded.inc"
#include "test_embedded.inc"
struct Bank {
  const EmbeddedPreset& operator[](int i) const { return i < kTestSize ? kTests[i] : kDemos[i - kTestSize]; }
};
inline constexpr Bank kBank;
inline constexpr int kFirstDemo = kTestSize;
inline constexpr int kBankSize = kTestSize + int(sizeof kDemos / sizeof kDemos[0]);
// A preset as a saved chunk numbers it, which a number keeps for good: Init 999, the tests from 1000, the demos from 83.
// 0 to 82 were the blade engine's presets, which left with it: none of them, so such a chunk opens on Init and says so.
inline constexpr int kInitChunk = 999, kDemoChunk = 83;
inline int chunk_of_preset(int i) { return i < kTestSize ? kInitChunk + i : kDemoChunk + i - kTestSize; }
inline int preset_of_chunk(int n) {
  const int i = n >= kInitChunk ? n - kInitChunk : n >= kDemoChunk ? n - kDemoChunk + kTestSize : -1;
  return i < kBankSize && (n < kInitChunk || i < kTestSize) ? i : -1;
}
// A demo's number in a chunk of the older text, which names an entry and holds only what differs from it. All but two were
// given a new sound when the blades left (8c5d2d7e), and what they were can't be played: such a project sounds different.
inline bool revoiced_chunk(int n) { return n >= kDemoChunk && n < kDemoChunk + 16 && n != kDemoChunk + 9 && n != kDemoChunk + 11; }   // not Bamboo Flute and Rainglass
