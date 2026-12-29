#pragma once
// The levelled bank gen_bank writes, shared by the plug-in and its smoke test so both play the same states.
struct PresetRoute { int env; const char* key; double octaves; };
// B645's demo bank, after the factory presets: four corners and the morph's settings and modes. A setting is D.2's key
// and its v (morph_core.h); a mode the page's names (`modes` message).
struct DemoSetting { const char* key; double v; };
struct DemoMode { const char* key; const char* mode; int count; };
struct EmbeddedMorph {
  const char* description;
  const char* const* corners;   // A to D, each the engine's version-1 state text; corners[0] is the preset's own state
  const DemoSetting* settings; int n_settings;
  const DemoMode* modes; int n_modes;
};
// glide_s and glide_always: B.1's `glide` (in seconds) and `glideAlways`, which the plug-in plays as 10.3's glide (B632).
// morph: a demo's corners and settings (B645), null for a factory preset, which fills all four corners with one sound.
// fx (B714 S2): the patch's FX as the chunk's `fx` section writes them (tools/rack/chunk.h), which a load of this
// entry replaces the rack's with (RS-6.15); empty, as every entry is today, is the dry patch (ADR-410 ruling 2).
// moves: ENV 2 or 3 on oscN.tablePos, per note, `amount` of the table at full level: B.1's routes reach a blade alone, and
// the engine's own offline render refuses any other, so these ride beside them (played by the same code, play_routes).
struct TableMove { int env, osc; double amount; };
struct EmbeddedPreset {
  const char* name; const char* state; const PresetRoute* routes; int n_routes; double glide_s; bool glide_always;
  const EmbeddedMorph* morph = nullptr;
  const char* fx = "";
  const TableMove* moves = nullptr; int n_moves = 0;
};
#ifdef HORDE_BANK_WITHOUT_TESTS   // gen_tests alone, which writes the tests
#include "bank_embedded.inc"
#else
// The levelled bank, with the test patches (gen_tests, test_bank.json) in front of it in a build that has them.
#define kBank kLevelledBank
#define kFactorySize kLevelledFactorySize
#include "bank_embedded.inc"
#undef kBank
#undef kFactorySize
#include "test_embedded.inc"
struct Bank {
  const EmbeddedPreset& operator[](int i) const { return i < kTestSize ? kTests[i] : kLevelledBank[i - kTestSize]; }
};
inline constexpr Bank kBank;
// Every preset the plug-in offers: the test patches, the factory bank up to kFactorySize, then the demos.
inline constexpr int kFactorySize = kTestSize + kLevelledFactorySize;
inline constexpr int kBankSize = kTestSize + int(sizeof kLevelledBank / sizeof kLevelledBank[0]);
// A preset as a saved chunk numbers it. The tests come and go in front of the bank, so they take numbers of their own and
// a song saved on a factory preset finds it with or without them.
inline constexpr int kTestChunkBase = 1000;
inline int chunk_of_preset(int i) { return i < kTestSize ? kTestChunkBase + i : i - kTestSize; }
inline int preset_of_chunk(int n) { return n < kTestChunkBase ? n + kTestSize : n - kTestChunkBase < kTestSize ? n - kTestChunkBase : 0; }
#endif
