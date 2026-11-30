# libs/patches — changes we carry on vendored code

The submodules under `libs/` stay at their upstream commits. Where we need a
change upstream does not have yet, it lives here as a patch file, named
`<submodule>-<what>.patch`. The patches are applied in order at configure time
to a copy in the build tree, never to the submodule's working tree. A patch that
no longer applies stops the configure.

Patching vendored code is a human gate. Each patch here was approved by the
human for that change alone.

**Configuring now requires git** on the PATH: the patches are applied with
`git apply`, and the configure stops without it. No repository is needed for
that step, so a source export configures as long as git is installed.

## How it works

- `apply_patch.cmake` copies a vendored tree into the build tree, normalises the
  patched files to LF (Windows checkouts may be CRLF), and runs `git apply` once
  per patch, in list order. It stops with a `FATAL_ERROR` if a patch does not
  apply. It also stops if `git apply` exits 0 but leaves a target unchanged.
- `CMakeLists.txt` holds the list, `HS_CHOC_PATCHES`, runs the script with it at
  configure time, and puts the copy on the include path. It also re-runs the
  configure when a patch, the script, any file in the vendored tree, or the
  submodule's checked-out commit changes. That list is the only one: the SBOM
  (`tools/gen_sbom.py`) reads it too.
- Our code includes the patched headers as `<choc/...>`, never by a relative
  path into `libs/`. A relative include would compile the unpatched header.
- `tools/choc_patch_check.py` (`./verify fast`) checks each patch against the
  submodule pin. It runs the same script on the list and on each patch alone,
  checks the wiring, and runs its own must-fail controls.
- The release SBOM marks the patched component: `tools/gen_sbom.py` lists each
  patch in the component's CycloneDX `pedigree.patches`, with a `horde:patch`
  property carrying its SHA-256. `tools/release_path_check.py` (`./verify fast`)
  is red if a patch file here is missing from it.
- Each patch is made against the pristine pin and changes no line another
  patch's hunks rely on, so each applies alone as well as in any order, and any
  one can be dropped by itself.
- **clap-wrapper** is patched the same way, with its own list,
  `HS_CLAP_WRAPPER_PATCHES` (a CMake name cannot hold `-`, so `_` stands for it;
  `tools/gen_sbom.py` maps it back to the `clap-wrapper` component). The whole
  `libs/clap-wrapper` tree is copied, because its CMake compiles its sources from
  its own directory: both builds that compile the wrapper, the root
  `CMakeLists.txt` and `tools/engine-preview/CMakeLists.txt`
  (`PREVIEW_CLAP_WRAPPER_PATCHES`, the same files in the same order),
  `add_subdirectory` the copy, never the submodule, and FORCE the wrapper's
  `CLAP_WRAPPER_CMAKE_CURRENT_SOURCE_DIR` cache variable to it. The wrapper sets
  that variable CACHE without FORCE, so without ours a tree configured before the
  patch would go on compiling the submodule's unpatched files.
  `tools/clap_wrapper_patch_check.py` (`./verify fast`) checks the list, the pin,
  each patch's shape, the apply, the guards and the carry they add, the wiring of both builds, and
  the build trees (`wrapasvst3.cpp` and `wrapasauv2.cpp`): in `fast` a local tree
  still compiling an unpatched file is a WARNING, and in `./verify full` the trees it
  has just built are RED unless they compiled the patched copy. Its text rules are a
  cheap backup only: the gate on each patch is the outcome on the built bundle,
  `tools/vst3_restore_order_check.py` for the VST3 one and
  `tools/au_restore_order_check.py` for the two AU ones (`./verify full`).

## Patches

| Patch | Upstream | Purpose | Upstream status | Remove when |
|---|---|---|---|---|
| `choc-webview2-navigation.patch` | choc `a08bfd8` | Adds `WebView::Options::allowNavigation (type, uri)`, consulted by the WebView2 backend for page navigations, frame navigations, new-window requests and page messages. The Windows GUI uses it to admit only its embedded page (B446, ADR-194 D-S5), through `src/gui/embedded_page_policy.h`. The patch only adds lines; with the option unset, behaviour is upstream's. Runtime-unverified on Windows as of 2026-10-08; see `traces/2026-10-08-b446-choc-win-nav.md`. | Requested upstream as Tracktion/choc#111. | The pinned choc provides an equivalent hook. Port `src/gui/hypersaw_gui_win.cpp` to it, then delete the patch, its entry in `HS_CHOC_PATCHES`, and this row. |
| `choc-webview2-permissions.patch` | choc `a08bfd8` | Adds `WebView::Options::allowPermission (kind)`, consulted by the WebView2 backend's `PermissionRequested` handler: true grants, false refuses. The Windows GUI refuses every kind, so page script cannot read the clipboard; PASTE reads it natively (`hzPasteState`), as on macOS (B446, ADR-196), through `src/gui/embedded_page_policy.h`. The patch only adds lines; with the option unset, behaviour is upstream's (clipboard reads granted). Applied after the navigation patch. Runtime-unverified on Windows as of 2026-10-08; see `traces/2026-10-08-b446-choc-win-clipboard.md`. | Not yet proposed. A follow-up comment on #111 is drafted for the human's review. | The pinned choc provides an equivalent hook. Port `src/gui/hypersaw_gui_win.cpp` to it, then delete the patch, its entry in `HS_CHOC_PATCHES`, and this row. |
| `choc-webview2-external-drop.patch` | choc `a08bfd8` | Adds `WebView::Options::allowExternalDrop` (a bool, default true) and declares `ICoreWebView2Controller3` and `ICoreWebView2Controller4`, which choc lacks. When the option is false the WebView2 backend queries the controller for Controller4 and calls `put_AllowExternalDrop(FALSE)`. The Windows GUI passes false, so the view takes no content dragged in from outside it (B448 C3, ADR-205 item 3). It is a second layer: both pages refuse drops in script (`tools/gui_sink_check.py`) and the navigation rule already stops a drop from navigating the view. The patch only adds lines; with the option at its default nothing new is called. On a WebView2 runtime without Controller4 the switch is not set and the view is created as before. The interface ids and method order follow Microsoft's WebView2 SDK header (the patch's INTERFACES paragraph); `tools/choc_patch_check.py` holds them. Applied after the permission patch. Runtime-unverified on Windows as of 2026-10-10; see `traces/2026-10-10-choc-patch-external-drop.md`. | Not yet proposed. A feature request is drafted for the human's review. | The pinned choc provides an equivalent option. Port `src/gui/hypersaw_gui_win.cpp` to it, then delete the patch, its entry in `HS_CHOC_PATCHES`, and this row. |
| `clap-wrapper-vst3-rescan-null-handler.patch` | clap-wrapper `35f524b` (v0.15.1) | Guards the one unguarded call in `ClapAsVst3::param_rescan` (`src/wrapasvst3.cpp`): `componentHandler->restartComponent` becomes `if (this->componentHandler) ...`, the file's own idiom in `latency_changed` and `onIdle`. The component handler is set only by `setComponentHandler`, which a VST3 host may call after `setState`; since ADR-418 r6 (horde tells the host after every load) the plug-in's `state_load` asks for a rescan inside `setState`, so a host restoring a set before it sets a handler crashed there (measured on the unpatched wrapper by a scratch harness: SIGSEGV; see `tools/engine-preview/README.md`). The value cache is still refreshed first, so a handler set later reads the restored values: `tools/vst3_restore_order_check.py` (`./verify full`) is the gate on that outcome, reading every value through the built VST3's controller after a no-handler restore against a handler-first one, with an unpatched control that must crash and an early-exit plant that must read apart; `tools/clap_wrapper_patch_check.py`'s text rule is a cheap backup to it. With a handler set, behaviour is upstream's. Approved by the human, ADR-418 r7 (2026-11-29). | Not yet proposed. Suggesting it upstream is the lead's outward act (ADR-418 r7). | The pinned clap-wrapper guards this call. Delete the patch, `HS_CLAP_WRAPPER_PATCHES` and `PREVIEW_CLAP_WRAPPER_PATCHES` with the copy-and-`add_subdirectory` blocks they feed (both back to `add_subdirectory` of the submodule), `tools/clap_wrapper_patch_check.py` and its `./verify` lines, `tools/vst3_restore_order_check.py`'s CONTROL row (it reads red once the bare wrapper is guarded; its PATCHED and PLANT rows stay), and this row. |
| `clap-wrapper-auv2-state-uninitialized.patch` | clap-wrapper `35f524b` (v0.15.1) | `WrapAsAUV2::SaveState` and `::RestoreState` (`src/wrapasauv2.cpp`) began with `if (!IsInitialized()) return kAudioUnitErr_Uninitialized;`. `IsInitialized` is the AU's render state: false before a host's first `AudioUnitInitialize` and again after `AudioUnitUninitialize` (`Cleanup`, which deactivates the CLAP). So a host saving its document with the unit uninitialised (its audio engine off, mid sample-rate change) got an error in place of the work, and a restore before `AudioUnitInitialize` was refused (stage A review round 8's finding). Each guard now tests the CLAP instance alone, `if (!_plugin) return kAudioUnitErr_Uninitialized;`: the instance is created and initialised in the wrapper's constructor, CLAP's state extension is a main-thread call valid while the plug-in is inactive, and `AlwaysMainThread` dereferences `_plugin`. Nothing else in the wrapper changes; with the unit initialised both functions run as upstream. Applied after the VST3 patch; it writes another file, so either applies alone. `tools/au_restore_order_check.py` (`./verify full`) is the gate, by outcome on the built `.component`: a save while uninitialised (UNINIT-SAVE), a restore before the first `AudioUnitInitialize` (PRE-INIT-RESTORE) and one after `AudioUnitUninitialize` (AFTER-CLEANUP-RESTORE) each get noErr and the chunk, the values then the CLAP plug-in's own; the bare wrapper's AU must be refused in each, and a plant restoring SaveState's refusal alone must be refused in UNINIT-SAVE alone. `tools/clap_wrapper_patch_check.py`'s AU text rule is a cheap backup to it. Not changed by it: the wrapper's `RestoreState` still returns noErr whatever `state_load` returns, so an AU host is never told a chunk was refused (upstream; the plug-in's refusal is loud in its session log and frame). Approved by the human, ADR-418 r8 (2026-11-29, "Patch the wrapper"). | Not yet proposed. Suggesting it upstream is the lead's outward act (ADR-418 r8). | The pinned clap-wrapper saves and restores state while uninitialised. Delete the patch and its entries in `HS_CLAP_WRAPPER_PATCHES` and `PREVIEW_CLAP_WRAPPER_PATCHES` (if it is the last clap-wrapper patch, the copy-and-`add_subdirectory` blocks too, as the row above says), `tools/clap_wrapper_patch_check.py`'s AU rules and controls, `tools/au_restore_order_check.py`'s UNPATCHED and SAVE-REFUSAL rows (they read red once the bare wrapper saves uninitialised; its three legs stay), and this row. |
| `clap-wrapper-auv2-uninit-param-carry.patch` | clap-wrapper `35f524b` (v0.15.1) | `WrapAsAUV2::SetParameter` (`src/wrapasauv2.cpp`) handed a host's value to the plug-in only through the ProcessAdapter, which exists from `Initialize` to `Cleanup`. Before the first `AudioUnitInitialize` and after an `AudioUnitUninitialize` the value reached the AU's own store (what the host shows) and never the plug-in, and `activateCLAP` copies nothing across, so a save wrote horde's state without it and the reopened document lost it while the save reported success (stage A review round 9: LOST in all three orders, measured on the built `.component`). Now `Clap::AUv2::Parameter` carries one `std::atomic<uint64_t>` mark (`detail/auv2/parameter.h`), made with the parameter: 0, or the value's arrival stamp; `SetParameter` with no ProcessAdapter stores the value, then stamps it from one wrapper-wide atomic counter (no allocation, lock or wait on the host's thread); `carryPendingParameters` (main thread, CLAP inactive only) orders the marked parameters by stamp, in storage sized with the parameters, reads each value from the AU's store and hands them to horde in the order the host set them (stage A review round 11: round 10's id order put a Preset change, horde's highest id, after every edit made with it) as `CLAP_EVENT_PARAM_VALUE` events in one `params->flush`, legal while inactive, with horde's output events going where the ProcessAdapter sends them; it runs at the start of `SaveState`'s state branch and in `Initialize` before `activateCLAP`. `RestoreState` clears the marks unsent once horde has taken the chunk (ADR-418 r3: an edit before a restore loses to it); a chunk horde refuses replaced nothing, so the marks stay and the edits are carried at the next save or activation. With nothing marked, `Initialize` and `SaveState` run as upstream; with the CLAP active, `SetParameter` does. Applied after the AU state patch; its hunks touch no line the other two change. `tools/au_restore_order_check.py` (`./verify full`) is the gate, by outcome on the built `.component`: UNINIT-EDIT-CLEANUP, -NEVER and -REINIT each read a continuous, a stepped and an enum edit KEPT in the reopened save, and UNINIT-EDIT-THEN-RESTORE reads them replaced by the restore; UNINIT-EDIT-PRESET-FIRST and -LAST (round 11) read the edits kept on a Preset set before them and replaced by one set after them; must-fail: the wrapper without this patch reads every edit LOST in the three keep legs, a plant handing the edits over after the load reads them KEPT over the restore, and a plant without the sort (id order) reads the edits lost to the preset in PRESET-FIRST. `tools/clap_wrapper_patch_check.py`'s CARRY rules are a cheap backup. Not changed by it: an edit made while the unit is initialised waits in the ProcessAdapter for the next render, so a save before any render does not hold it, and an `AudioUnitUninitialize` before any render throws it away (Cleanup resets the ProcessAdapter; no mark is set while initialised): measured, pinned at LOST pending the human's ruling on the Live check (`INIT-EDIT-UNRENDERED`, `INIT-EDIT-CLEANUP`; ADR-418 r10, "Find out first"); and a rescan horde asks for (after each of its loads) writes horde's values into the AU's store, so an edit marked before a load horde makes on its own (a preset change on its page while the unit is uninitialised) is replaced in the store, and the carry then hands horde its own value: ADR-418 r3's order (an edit before a load loses to it), not measured here. Approved by the human, ADR-418 r9 (2026-11-29, "Carry them over"). | Not yet proposed. Suggesting it upstream is the lead's outward act (ADR-418 r9). | The pinned clap-wrapper hands a value set while the plug-in is inactive to the plug-in itself. Delete the patch and its entries in `HS_CLAP_WRAPPER_PATCHES` and `PREVIEW_CLAP_WRAPPER_PATCHES`, `tools/clap_wrapper_patch_check.py`'s CARRY rules and controls, `tools/au_restore_order_check.py`'s CARRY-ABSENT row (it reads red once the bare wrapper carries; the UNINIT-EDIT legs and HELD stay), and this row. |

## Bumping a patched submodule

`choc_patch_check` turns red on any change to the `libs/choc` pin until each
patch's `Base:` line names the new commit, and `clap_wrapper_patch_check` does
the same for the `libs/clap-wrapper` pin. That is deliberate: every bump
re-asks whether the patch still applies and whether upstream now makes it
unnecessary.

1. Configure. If a patch no longer applies, re-make it against the new pin, or
   remove it if upstream has the hook.
2. Update each `Base:` line and this table, then run `./verify fast`.
