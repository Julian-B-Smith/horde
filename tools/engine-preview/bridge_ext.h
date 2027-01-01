#pragma once
// The preview's private CLAP extension (B628): GUI 3's bridge, reachable through the plug-in's own interface, so the
// smoke test and the frames dumper drive exactly the path the window drives, from outside the binary. A host never
// asks for it. Every call is main-thread only.
#include <clap/clap.h>

#include <cstdint>

static constexpr const char kPreviewBridgeExt[] = "com.mindlathe.horde-engine-preview.bridge/1";

struct preview_bridge_ext {
  // One page message, as the page's hordeNativeSend passes it: JSON text.
  void (*receive)(const clap_plugin_t* plugin, const char* json);
  // The next snapshot, as the window's 30 fps timer would push it: JSON text, valid until the next call.
  const char* (*frame)(const clap_plugin_t* plugin);
  // Tests only, between process calls: the live engine's stored v for a row (NaN for an unknown id, or no engine).
  double (*engine_v)(const clap_plugin_t* plugin, std::uint32_t id);
  // Tests only, between process calls: a sounding note's pitch input (IF-2) and sounding pitch, in Hz, from the live
  // engine's observation view (IF-10). False when no voice sounds that note.
  bool (*note_pitch)(const clap_plugin_t* plugin, std::int32_t note_id, double* played, double* sounding);
  // Tests only (B642): a sounding block counts as an overrun once it takes `fraction` of its time (1 by default), so the
  // session log's per-overrun lines can be checked without a block that really overruns. 0 counts every sounding block.
  void (*overrun_at)(const clap_plugin_t* plugin, double fraction);
  // Tests only (B714): the rack never skips a slot for its tail (rack.h set_never_cut), so a render can be held
  // against the same instance's that does.
  void (*rack_never_cut)(const clap_plugin_t* plugin, bool on);
  // Tests only (B714 S2 round 6): the AppKit window's own edit call (preview::edit, which its preset menu, Prev and Next
  // make), so a test drives the window's path itself rather than an imitation of it; and the plug-in's count of rack
  // sets its late-set record had no entry for (preview_plugin.cpp, Plugin::late), latched: 0 unless the record broke.
  void (*edit)(const clap_plugin_t* plugin, std::uint32_t id, double host_value);
  std::uint64_t (*late_lost)(const clap_plugin_t* plugin);
  // Tests only (B714 S2 round 7): `seam` (null: none) is called with `ctx` first in every replay of the late sets, on the
  // thread that adopts the patch (the AUDIO thread at a swap), so a test can start a state restore there; and the rack's
  // count of state restores waiting inside begin_restore for an adoption (rack.h, the one-writer rule).
  void (*replay_seam)(const clap_plugin_t* plugin, void (*seam)(void*), void* ctx);
  int (*restores_waiting)(const clap_plugin_t* plugin);
  // Tests only (B714 S2 round 8): `seam` (null: none) is called with `ctx` in every build of a preset's slot on the main
  // thread, between its read of the wanted preset and its read of the count of preset changes, so a test can make a
  // second change there, as an audio block that preempts the main thread can.
  void (*build_seam)(const clap_plugin_t* plugin, void (*seam)(void*), void* ctx);
  // Tests only (B714 S2 round 9): `seam` (null: none) is called with `ctx` in every state save, right after its one read
  // of the wanted preset and the count of changes, so a test can make a Preset change there, as an audio block that
  // preempts a save on the main thread can.
  void (*save_seam)(const clap_plugin_t* plugin, void (*seam)(void*), void* ctx);
  // Tests only (B714 S2 round 10): `seam` (null: none) is called with `ctx` in every drain of the page's preset load,
  // between its check of the count of state restores and its write of the wanted preset, on the thread that drains (the
  // AUDIO thread while active), so a test can start a state restore there; and the count of state restores waiting
  // inside state_load for that drain to finish (preview_plugin.cpp, Plugin::state_restores).
  void (*page_load_seam)(const clap_plugin_t* plugin, void (*seam)(void*), void* ctx);
  int (*page_load_waits)(const clap_plugin_t* plugin);
  // The trip guard as the window sees it (preview_gui.h's calls of the same names).
  const char* (*trip)(const clap_plugin_t* plugin);
  void (*trip_clear)(const clap_plugin_t* plugin);
  void (*trip_clear_on_preset)(const clap_plugin_t* plugin, bool on);
  // Tests only: the non-finite output samples zeroed so far, and a plant: the next `frames` output samples read `level`,
  // where a runaway module's would, before the guards.
  std::uint64_t (*nonfinite)(const clap_plugin_t* plugin);
  void (*plant_output)(const clap_plugin_t* plugin, float level, std::uint32_t frames);
  // The sound now, as the document horde saves (sound_document.h), valid until the next call; `note` then says what a load
  // of it would change ("" for nothing). The preview writes its older text to a host, so this is its only way to one.
  const char* (*sound)(const clap_plugin_t* plugin, const char** note);
  // Any thread, tests only: false leaves the device's master stage out of the path (its delay and its ceiling), so a check
  // can hold the plug-in's output to the engine's own, sample for sample. True, the default, is what the player hears.
  void (*master_in)(const clap_plugin_t* plugin, bool in);
  // The window has closed (preview_gui.h, bridge_close): what its gui_destroy tells the plug-in.
  void (*window_closed)(const clap_plugin_t* plugin);
};
