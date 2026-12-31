#!/bin/bash
# Builds and smoke-tests horde ENGINE PREVIEW against one committed version of the clean-room engine (B624).
#   tools/engine-preview/build.sh <engine commit> [--play] [--install]
# --play (ADR-439): the plug-in alone in CLAP, VST3 and AU, signed, with the programs tools/short_check.py drives, and no
# must-fail builds: what a change is played on. It makes and plays the AU, closes the window the hard way (host_probe.mm),
# saves and reloads two sounds in AU and VST3, and runs no other check; it builds horde (HORDE_PRODUCT) with GUI 3's page.
# The engine comes from `git archive` of that commit, never the builder's working tree, whose unfinished edits would
# otherwise end up in what the human plays. The output goes outside the repo.
#   HORDE_ENGINE2_REPO   the engine's git repo   (default: ~/Documents/Claude/cleanroom-engine)
#   HORDE_BUILD_JOBS     compile this many files at once (default: 4, the most this shared machine allows)
#   HORDE_PREVIEW_OUT    where to build          (default: $TMPDIR/horde-engine-preview)
#   HORDE_LIBS_DIR       libs/ with clap and clap-wrapper (worktrees have none: point this at a full checkout's libs/)
#   HORDE_SDK_CACHE      an earlier build's _deps/, to reuse the pinned SDKs instead of fetching them
#   HORDE_PREVIEW_PAGE   the page the window shows (default: the stand-in, standin_page.html); GUI 3's comes from
#                        tools/gui3_inline.py, one self-contained file
#   HORDE_PREVIEW_WEBVIEW=OFF   the AppKit window instead of the page
#   HORDE_PRODUCT        ON: horde, the product, OFF: the preview (default: ON with --play, else OFF; product_identity.h)
#   each hosted module's tree (read only): the variable tools/rack/modules.json names for it (tree.var, with its ~-relative
#                        default there). Its HEAD must be its .pin's commit and its clean paths clean, or the configure stops.
#                        Run tools/admission_check.py on that commit first (ADR-408): the module played is the one admitted.
#   HORDE_FOUNDATIONS_DIR  a FOUNDATIONS checkout (read only) whose core/include is tools/rack/pins/foundations.pin's (B714)
set -euo pipefail
usage="usage: build.sh <engine commit> [--play] [--install]"
commit="${1:?$usage}"
shift
play="" install=""
for a in "$@"; do
  case "$a" in
    --play) play=1 ;;
    --install) install=1 ;;
    *) echo "$usage" >&2; exit 64 ;;
  esac
done
here="$(cd "$(dirname "$0")" && pwd)"
repo="${HORDE_ENGINE2_REPO:-$HOME/Documents/Claude/cleanroom-engine}"
out="${HORDE_PREVIEW_OUT:-${TMPDIR:-/tmp}/horde-engine-preview}"
jobs="${HORDE_BUILD_JOBS:-4}"
full="$(git -C "$repo" rev-parse --short "$commit")"
export_dir="$out/engine-$full"
product="${HORDE_PRODUCT:-$([ -n "$play" ] && echo ON || echo OFF)}"
if [ "$product" = ON ]; then name=mindlathe-horde; shown="horde (new)"; au_code="Hord Mndl"
else name=horde-engine-preview; shown="horde ENGINE PREVIEW"; au_code="HsEp LfTk"; fi
# One tree per identity and kind: switching either in place would recompile everything.
build_dir="$out/build-$full"
[ "$product" = ON ] && build_dir="$build_dir-horde"
[ -n "$play" ] && build_dir="$build_dir-play"

if [ ! -d "$export_dir/engine2" ]; then
  mkdir -p "$export_dir"
  git -C "$repo" archive "$full" engine2 | tar -x -C "$export_dir"
fi

# A build number that only counts up, kept beside the builds, so every test build the human loads is told apart.
count_file="$out/build-count"
build_no=$(( $(cat "$count_file" 2>/dev/null || echo 0) + 1 ))
echo "$build_no" > "$count_file"
label="engine $full, build $build_no"
args=(-S "$here" -B "$build_dir" -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release "-DHORDE_ENGINE2_DIR=$export_dir/engine2" "-DHORDE_PREVIEW_BUILD_LABEL=$label")
[ -n "${HORDE_LIBS_DIR:-}" ] && args+=("-DHORDE_LIBS_DIR=$HORDE_LIBS_DIR")
[ -n "${HORDE_PREVIEW_PAGE:-}" ] && args+=("-DHORDE_PREVIEW_PAGE=$HORDE_PREVIEW_PAGE")
# Each module tree's variable, read from modules.json, never named here: passed on when it is set.
for var in $(python3 -c 'import json,sys; print(" ".join(m["tree"]["var"] for m in json.load(open(sys.argv[1]))["modules"] if m["tree"]))' "$here/../rack/modules.json") HORDE_FOUNDATIONS_DIR; do
  [ -n "${!var:-}" ] && args+=("-D$var=${!var}")
done
[ -n "${HORDE_PREVIEW_WEBVIEW:-}" ] && args+=("-DHORDE_PREVIEW_WEBVIEW=$HORDE_PREVIEW_WEBVIEW")
if [ -n "${HORDE_SDK_CACHE:-}" ]; then
  args+=("-DFETCHCONTENT_SOURCE_DIR_HORDE_VST3SDK=$HORDE_SDK_CACHE/horde_vst3sdk-src" "-DFETCHCONTENT_SOURCE_DIR_HORDE_AUDIOUNITSDK=$HORDE_SDK_CACHE/horde_audiounitsdk-src")
fi
args+=("-DHORDE_PRODUCT=$product")
# The test patches play tables, so an engine from before the tables is built without them.
[ -n "$play" ] && [ -d "$export_dir/engine2/core/wavetable" ] && args+=("-DHORDE_PREVIEW_TEST_PATCHES=ON")
if [ -n "$play" ] && [ -z "${HORDE_PREVIEW_PAGE:-}" ]; then
  python3 "$here/../gui3_inline.py" "$out/gui3.html.new" > /dev/null
  # Moved only when it differs: an untouched page must not re-embed.
  if cmp -s "$out/gui3.html.new" "$out/gui3.html"; then rm "$out/gui3.html.new"; else mv "$out/gui3.html.new" "$out/gui3.html"; fi
  args+=("-DHORDE_PREVIEW_PAGE=$out/gui3.html")
fi
# Levelling the bank takes minutes and depends on the engine commit and these files alone, so it is done once for each.
bank_key="$(cat "$here"/demo_bank.json "$here"/demo_bank.h "$here"/demo_bank.cpp "$here"/gen_bank.cpp "$here"/morph_core.h "$here"/morph_core.cpp "$here"/bank.h | shasum -a 256 | cut -c1-12)"
bank="$out/bank-$full-$bank_key.inc"
if [ -n "$play" ]; then
  if [ ! -f "$bank" ]; then
    cmake "${args[@]}" -DHORDE_PREVIEW_BANK_INC=
    nice -n 10 cmake --build "$build_dir" -j"$jobs" --target bank_embedded
    cp "$build_dir/generated/bank_embedded.inc" "$bank.new" && mv "$bank.new" "$bank"
  fi
  args+=("-DHORDE_PREVIEW_BANK_INC=$bank")
fi
cmake "${args[@]}"

# Every configure rewrites the AU bundle's Info.plist from CMake's template, and only a relink copies the wrapper's real
# one back. So a second run with nothing to relink leaves an AU with no identity, and auval "didn't find the component".
seal_au() {
  local au
  au="$(find "$build_dir" -name "$name.component" -maxdepth 3 | head -1)"
  cp "$build_dir/horde-engine-preview_auv2-build-helper-output/auv2_Info.plist" "$au/Contents/Info.plist"
  /usr/libexec/PlistBuddy -c "Set :AudioComponents:0:name Mindlathe: $shown" "$au/Contents/Info.plist"
  codesign --force -s - "$au"
}
install_bundles() {
  local plugins="$HOME/Library/Audio/Plug-Ins" pair src dir dst
  mkdir -p "$plugins/VST3" "$plugins/Components" "$plugins/CLAP"
  for pair in vst3:VST3 component:Components clap:CLAP; do
    src="$(find "$build_dir" -name "$name.${pair%%:*}" -maxdepth 3 | head -1)"; dir="$plugins/${pair##*:}"
    dst="$dir/$(basename "$src")"
    # ditto over the same name replaces files in place; cp -R into an existing bundle would nest a second copy.
    ditto "$src" "$dst"
    codesign --force -s - "$dst"
    codesign --verify --deep "$dst"
  done
  killall -9 AudioComponentRegistrar 2>/dev/null || true
  # shellcheck disable=SC2086  # two words on purpose
  auval -v aumu $au_code | tail -3
}

if [ -n "$play" ]; then
  nice -n 10 cmake --build "$build_dir" -j"$jobs" --target horde-engine-preview_all preview-smoke preview-short-probe preview-host-probe \
    preview-sound-probe preview-mod-probe vst3_save_bench
  seal_au
  for ext in clap vst3 component; do
    bundle="$(find "$build_dir" -name "$name.$ext" -maxdepth 3 | head -1)"
    codesign --verify --deep --strict "$bundle"
    echo "$bundle"
  done
  # A crash in any of these ends the build here, before anything is installed.
  probe="$(find "$build_dir" -name preview-host-probe -type f -maxdepth 3 | head -1)"
  "$probe" au "$(find "$build_dir" -name "$name.component" -maxdepth 3 | head -1)"
  "$probe" close "$(find "$build_dir" -name "$name.clap" -maxdepth 3 | head -1)"
  # A project saved, reopened and duplicated: one with the morph on and an effect of its own, one with macros, an LFO per
  # note and a routed depth, one from the bank, and one that uses everything at once.
  bins="$(dirname "$probe")"
  sounds=()
  for i in 3 15 40 everything; do
    sounds+=("$out/sound-$i.txt")
    "$bins/preview-sound-probe" --save "$(find "$build_dir" -name "$name.clap" -maxdepth 3 | head -1)" "$i" "$out/sound-$i.txt"
  done
  # A row the 1.0 scope closed stays out of reach, and a saved sound keeps what it holds for one (scope.h).
  "$bins/preview-sound-probe" --scope "$(find "$build_dir" -name "$name.clap" -maxdepth 3 | head -1)" "$here/scope.json" "$here/host_ids.lock.json"
  "$probe" save "$(find "$build_dir" -name "$name.component" -maxdepth 3 | head -1)" "${sounds[@]}"
  "$bins/vst3_save_bench" --sound "$(find "$build_dir" -name "$name.vst3" -maxdepth 3 | head -1)" "${sounds[@]}"
  if [ -n "$install" ]; then install_bundles; fi
  echo "built: $shown, $label"
  exit 0
fi
# At most 4 threads, niced: the clean-room sessions share this machine (see the CPU throttle rule).
nice -n 10 cmake --build "$build_dir" -j"$jobs" --target horde-engine-preview_all preview-plant preview-plant-map preview-plant-morph preview-plant-norack \
  preview-plant-rack-idle preview-plant-silent-refusal preview-plant-droptest preview-testmods preview-plant-module-branch preview-plant-rack-noftz \
  preview-plant-rack-novalues preview-plant-preset-keeps-fx preview-plant-stale-fx preview-plant-shadow-wins preview-plant-inactive-no-rescan \
  preview-plant-load-drops-device preview-testfx preview-plant-bank-fx-dropped preview-plant-deactivate-drops-fx \
  preview-plant-inactive-flush-keeps preview-plant-save-reads-rack preview-plant-late-set-dropped preview-plant-late-set-any \
  preview-plant-replay-outside preview-plant-resend-counts preview-plant-reload-no-count preview-plant-save-ignores-due \
  preview-plant-deactivate-leaves-due preview-plant-page-loads-twice preview-plant-first-activation-loads preview-plant-forget-own-count \
  preview-plant-page-load-beats-restore preview-testfx-default preview-plant-first-flush-unloaded preview-plant-late-unindexed \
  preview-plant-save-reads-twice preview-plant-reload-at-arrival preview-plant-reload-keeps-restore \
  preview-plant-page-load-no-wait preview-plant-page-load-tells-host preview-plant-first-flush-reloads preview-plant-first-flush-empty-loads \
  preview-plant-reactivation-resets preview-plant-inactive-load-no-morph preview-plant-reactivation-resets-texts preview-plant-restore-no-rescan \
  preview-plant-edit-beats-restore preview-plant-save-no-drain preview-plant-edits-before-swap preview-plant-restore-no-resync \
  preview-plant-reload-passes-drain \
  preview-smoke preview-gui-shot preview-bridge-test preview-frames-dump preview-short-probe

seal_au

clap="$(find "$build_dir" -name "$name.clap" -maxdepth 3 | head -1)"
plant="$(find "$build_dir" -name 'preview-plant.clap' -maxdepth 3 | head -1)"
plant_map="$(find "$build_dir" -name 'preview-plant-map.clap' -maxdepth 3 | head -1)"
plant_morph="$(find "$build_dir" -name 'preview-plant-morph.clap' -maxdepth 3 | head -1)"
plant_norack="$(find "$build_dir" -name 'preview-plant-norack.clap' -maxdepth 3 | head -1)"
plant_rack_idle="$(find "$build_dir" -name 'preview-plant-rack-idle.clap' -maxdepth 3 | head -1)"
plant_silent_refusal="$(find "$build_dir" -name 'preview-plant-silent-refusal.clap' -maxdepth 3 | head -1)"
plant_droptest="$(find "$build_dir" -name 'preview-plant-droptest.clap' -maxdepth 3 | head -1)"
testmods="$(find "$build_dir" -name 'preview-testmods.clap' -maxdepth 3 | head -1)"
plant_module_branch="$(find "$build_dir" -name 'preview-plant-module-branch.clap' -maxdepth 3 | head -1)"
plant_rack_noftz="$(find "$build_dir" -name 'preview-plant-rack-noftz.clap' -maxdepth 3 | head -1)"
plant_rack_novalues="$(find "$build_dir" -name 'preview-plant-rack-novalues.clap' -maxdepth 3 | head -1)"
plant_preset_keeps_fx="$(find "$build_dir" -name 'preview-plant-preset-keeps-fx.clap' -maxdepth 3 | head -1)"
plant_stale_fx="$(find "$build_dir" -name 'preview-plant-stale-fx.clap' -maxdepth 3 | head -1)"
plant_shadow_wins="$(find "$build_dir" -name 'preview-plant-shadow-wins.clap' -maxdepth 3 | head -1)"
plant_inactive_no_rescan="$(find "$build_dir" -name 'preview-plant-inactive-no-rescan.clap' -maxdepth 3 | head -1)"
plant_load_drops_device="$(find "$build_dir" -name 'preview-plant-load-drops-device.clap' -maxdepth 3 | head -1)"
testfx="$(find "$build_dir" -name 'preview-testfx.clap' -maxdepth 3 | head -1)"
plant_bank_fx_dropped="$(find "$build_dir" -name 'preview-plant-bank-fx-dropped.clap' -maxdepth 3 | head -1)"
plant_deactivate_drops_fx="$(find "$build_dir" -name 'preview-plant-deactivate-drops-fx.clap' -maxdepth 3 | head -1)"
plant_inactive_flush_keeps="$(find "$build_dir" -name 'preview-plant-inactive-flush-keeps.clap' -maxdepth 3 | head -1)"
plant_save_reads_rack="$(find "$build_dir" -name 'preview-plant-save-reads-rack.clap' -maxdepth 3 | head -1)"
plant_late_set_dropped="$(find "$build_dir" -name 'preview-plant-late-set-dropped.clap' -maxdepth 3 | head -1)"
plant_late_set_any="$(find "$build_dir" -name 'preview-plant-late-set-any.clap' -maxdepth 3 | head -1)"
plant_replay_outside="$(find "$build_dir" -name 'preview-plant-replay-outside.clap' -maxdepth 3 | head -1)"
plant_resend_counts="$(find "$build_dir" -name 'preview-plant-resend-counts.clap' -maxdepth 3 | head -1)"
plant_reload_no_count="$(find "$build_dir" -name 'preview-plant-reload-no-count.clap' -maxdepth 3 | head -1)"
plant_save_ignores_due="$(find "$build_dir" -name 'preview-plant-save-ignores-due.clap' -maxdepth 3 | head -1)"
plant_deactivate_leaves_due="$(find "$build_dir" -name 'preview-plant-deactivate-leaves-due.clap' -maxdepth 3 | head -1)"
plant_page_loads_twice="$(find "$build_dir" -name 'preview-plant-page-loads-twice.clap' -maxdepth 3 | head -1)"
plant_first_activation_loads="$(find "$build_dir" -name 'preview-plant-first-activation-loads.clap' -maxdepth 3 | head -1)"
plant_forget_own_count="$(find "$build_dir" -name 'preview-plant-forget-own-count.clap' -maxdepth 3 | head -1)"
plant_page_load_beats_restore="$(find "$build_dir" -name 'preview-plant-page-load-beats-restore.clap' -maxdepth 3 | head -1)"
testfx_default="$(find "$build_dir" -name 'preview-testfx-default.clap' -maxdepth 3 | head -1)"
plant_first_flush_unloaded="$(find "$build_dir" -name 'preview-plant-first-flush-unloaded.clap' -maxdepth 3 | head -1)"
plant_late_unindexed="$(find "$build_dir" -name 'preview-plant-late-unindexed.clap' -maxdepth 3 | head -1)"
plant_save_reads_twice="$(find "$build_dir" -name 'preview-plant-save-reads-twice.clap' -maxdepth 3 | head -1)"
plant_reload_at_arrival="$(find "$build_dir" -name 'preview-plant-reload-at-arrival.clap' -maxdepth 3 | head -1)"
plant_reload_keeps_restore="$(find "$build_dir" -name 'preview-plant-reload-keeps-restore.clap' -maxdepth 3 | head -1)"
plant_page_load_no_wait="$(find "$build_dir" -name 'preview-plant-page-load-no-wait.clap' -maxdepth 3 | head -1)"
plant_page_load_tells_host="$(find "$build_dir" -name 'preview-plant-page-load-tells-host.clap' -maxdepth 3 | head -1)"
plant_first_flush_reloads="$(find "$build_dir" -name 'preview-plant-first-flush-reloads.clap' -maxdepth 3 | head -1)"
plant_first_flush_empty_loads="$(find "$build_dir" -name 'preview-plant-first-flush-empty-loads.clap' -maxdepth 3 | head -1)"
plant_reactivation_resets="$(find "$build_dir" -name 'preview-plant-reactivation-resets.clap' -maxdepth 3 | head -1)"
plant_inactive_load_no_morph="$(find "$build_dir" -name 'preview-plant-inactive-load-no-morph.clap' -maxdepth 3 | head -1)"
plant_reactivation_resets_texts="$(find "$build_dir" -name 'preview-plant-reactivation-resets-texts.clap' -maxdepth 3 | head -1)"
plant_restore_no_rescan="$(find "$build_dir" -name 'preview-plant-restore-no-rescan.clap' -maxdepth 3 | head -1)"
plant_edit_beats_restore="$(find "$build_dir" -name 'preview-plant-edit-beats-restore.clap' -maxdepth 3 | head -1)"
plant_save_no_drain="$(find "$build_dir" -name 'preview-plant-save-no-drain.clap' -maxdepth 3 | head -1)"
plant_edits_before_swap="$(find "$build_dir" -name 'preview-plant-edits-before-swap.clap' -maxdepth 3 | head -1)"
plant_restore_no_resync="$(find "$build_dir" -name 'preview-plant-restore-no-resync.clap' -maxdepth 3 | head -1)"
plant_reload_passes_drain="$(find "$build_dir" -name 'preview-plant-reload-passes-drain.clap' -maxdepth 3 | head -1)"
smoke="$(find "$build_dir" -name 'preview-smoke' -type f -maxdepth 3 | head -1)"
"$(dirname "$smoke")/preview-bridge-test"
# B714: the migration goldens (fixtures/migration-goldens.json) are held only where they were made on this engine commit.
HORDE_PREVIEW_ENGINE="$full" HORDE_PREVIEW_GOLDENS="$here/fixtures/migration-goldens.json" \
  "$smoke" "$clap" "$plant" "$plant_map" "$plant_morph" "$plant_norack" "$plant_rack_idle" "$plant_silent_refusal" "$plant_droptest" "$testmods" "$plant_module_branch" \
  "$plant_rack_noftz" "$plant_rack_novalues" "$plant_preset_keeps_fx" "$plant_stale_fx" "$plant_shadow_wins" "$plant_inactive_no_rescan" \
  "$plant_load_drops_device" "$testfx" "$plant_bank_fx_dropped" "$plant_deactivate_drops_fx" \
  "$plant_inactive_flush_keeps" "$plant_save_reads_rack" "$plant_late_set_dropped" "$plant_late_set_any" \
  "$plant_replay_outside" "$plant_resend_counts" "$plant_reload_no_count" "$plant_save_ignores_due" "$plant_deactivate_leaves_due" \
  "$plant_page_loads_twice" "$plant_first_activation_loads" "$plant_forget_own_count" \
  "$plant_page_load_beats_restore" "$testfx_default" "$plant_first_flush_unloaded" "$plant_late_unindexed" \
  "$plant_save_reads_twice" "$plant_reload_at_arrival" "$plant_reload_keeps_restore" \
  "$plant_page_load_no_wait" "$plant_page_load_tells_host" "$plant_first_flush_reloads" "$plant_first_flush_empty_loads" \
  "$plant_reactivation_resets" "$plant_inactive_load_no_morph" "$plant_reactivation_resets_texts" "$plant_restore_no_rescan" \
  "$plant_edit_beats_restore" "$plant_save_no_drain" "$plant_edits_before_swap" "$plant_restore_no_resync" "$plant_reload_passes_drain"
# B714: what the idle path costs, and for how long, on this machine under its load now: printed (and kept in $out) after
# every smoke, reported, never gating (ADR-347), so a change to a slot's tail shows up in the next build's output.
"$(dirname "$smoke")/preview-short-probe" --guard "$clap"   # the trip guard through the plug-in
"$smoke" --idle-cost "$clap" | tee "$out/idle-cost.txt"
"$(dirname "$smoke")/preview-gui-shot" "$clap" "$out/window.png"

# The recorded frames GUI 3's ReplayTransport plays (B628), where gui3_browser_check reads them. A fresh dump is held
# against the committed pair when they were recorded on this engine commit, byte for byte: a difference means the
# engine, the bridge or the dumper changed what the page would see, and re-recording is a human gate. On another
# commit it only writes the fresh pair.
fixtures="$here/../labharness/fixtures"
"$(dirname "$smoke")/preview-frames-dump" "$clap" "$full" "$out/gui3-replay.json" "$out/gui3-display.json"
if grep -q "\"engine\": \"$full\"" "$fixtures/gui3-display.json" 2>/dev/null; then
  if cmp -s "$fixtures/gui3-replay.json" "$out/gui3-replay.json" && cmp -s "$fixtures/gui3-display.json" "$out/gui3-display.json"; then
    echo "frames: the committed fixtures reproduce"
  else
    echo "frames: RED, a fresh dump differs from tools/labharness/fixtures/gui3-replay.json or gui3-display.json"
    exit 1
  fi
else
  echo "frames: the committed fixtures aren't from $full; fresh ones are at $out/gui3-replay.json and gui3-display.json"
fi

if [ -n "$install" ]; then install_bundles; fi
echo "built: $label"
