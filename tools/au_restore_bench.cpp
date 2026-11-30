/*
 * au_restore_bench — an AU host's restore, host-free: the built .component, a chunk set as its ClassInfo, and what the
 * host then reads (B714 S2, ADR-418 stage A review round 8; the human: "Yes, check the AU in Live too").
 *
 *   au_restore_bench [--save-in-listener] [--leg <leg>] [--edit <id>=<value> | --window <id>=<value> |
 *                    --page <id>=<key>=<v> | --show <id> | --idle <ms> ...]
 *                    <path/to/x.component> <state-chunk-file|-> [values-out] [save-out]
 *
 * WHY. state_load asks its host to rescan values before it returns (ADR-418 r6). Inside clap-wrapper's AU that rescan
 * is not a cache refresh: WrapAsAUV2::param_rescan ignores its flags, rebuilds the parameter list (setupParameters)
 * and sends ParameterList, ParameterInfo and ClassInfo property changes, all while the host's own SetProperty(ClassInfo)
 * is still on the stack (AUBase::PropertyChanged calls each listener synchronously). This drive runs that path and
 * prints what a host sees.
 *
 * THE DRIVE. CFBundle loads the bundle's executable; the factory is the symbol its Info.plist's AudioComponents[0]
 * names (an AudioComponentFactoryFunction). AudioComponentRegister registers that factory FOR THIS PROCESS ONLY (Apple:
 * "registers an audio component for use only within the current process"): nothing is installed, the system's
 * registrar and its cache are not touched. The bench goes through it, rather than calling the factory's Open with an
 * instance of its own, because the AU SDK reads its own description back through the AudioComponentInstance on save
 * (ComponentBase::GetComponentDescription), and a made-up instance is a crash there, not a host. Then
 * AudioComponentInstanceNew, AudioUnitInitialize (the wrapper activates the CLAP there), the fresh ClassInfo (the
 * host's dictionary: its `data` is the CLAP chunk, clap-wrapper's default stream format), property listeners on
 * ParameterList, ParameterInfo and ClassInfo, then SetProperty(ClassInfo) with that dictionary's `data` replaced by the
 * chunk (`-`: no SetProperty, a fresh instance's read). --save-in-listener: the ClassInfo listener calls
 * GetProperty(ClassInfo), as a host that saves on change would, and prints what it got.
 *
 * THE LEGS (--leg; stage A review round 9, ADR-418 r8: "AU saves and loads always reach horde"). Each sets the chunk in
 * a dictionary the bench makes as the wrapper's SaveState writes one (version 0, the component's type, subtype and
 * manufacturer, `data` the chunk, name "Program"; RestoreState reads only `data` and the name), because the host's
 * fresh dictionary is a save, and in two legs no save has been made yet:
 *   uninit-save            AudioUnitInitialize, SetProperty(ClassInfo), AudioUnitUninitialize (the wrapper's Cleanup
 *                          deactivates the CLAP), then the save: a host saving its document with the unit
 *                          uninitialised (its audio engine off, mid sample-rate change).
 *   pre-init-restore       SetProperty(ClassInfo) right after the instance is made, before any AudioUnitInitialize,
 *                          then AudioUnitInitialize: a host restoring a document before it starts the unit.
 *   after-cleanup-restore  AudioUnitInitialize, AudioUnitUninitialize, SetProperty(ClassInfo), AudioUnitInitialize: a
 *                          restore while the unit is stopped between two runs.
 * The listeners are added right before the SetProperty in each, so their counts cover it and every step after.
 *
 * THE EDIT LEGS (stage A review round 10, ADR-418 r9, the human: "Carry them over"). A host's AudioUnitSetParameter
 * while the wrapper's CLAP is inactive reached only the AU's store (WrapAsAUV2::SetParameter queues it only through a
 * ProcessAdapter, which exists from Initialize to Uninitialize). Each takes one or more `--edit <id>=<value>` (plain
 * values, as AudioUnitSetParameter takes them) and makes the host's save after them (GetProperty(ClassInfo)); then a
 * SECOND instance of the same component, as a reopened document is: AudioUnitInitialize and SetProperty(ClassInfo)
 * with that save, then its AudioUnitGetParameter of every id:
 *   uninit-edit-cleanup       AudioUnitInitialize, AudioUnitUninitialize, the edits, the save.
 *   uninit-edit-never         the edits and the save, no AudioUnitInitialize at all.
 *   uninit-edit-reinit        the edits, then AudioUnitInitialize, then the save.
 *   uninit-edit-then-restore  the edits (no AudioUnitInitialize), SetProperty(ClassInfo) with the chunk (the bench's
 *                             dictionary), then the save: a restore after the edits, which it must replace.
 *   init-edit-unrendered      AudioUnitInitialize, the edits, the save, no render between (the wrapper queues an edit
 *                             for the next render while the unit is initialised; round 10's question 3; PINNED at its
 *                             measured verdict pending the human's ruling, ADR-418 r10).
 *   init-edit-cleanup         AudioUnitInitialize, the edits, AudioUnitUninitialize before any render, the save (stage A
 *                             review round 11: Cleanup resets the ProcessAdapter and its queue; PINNED the same way).
 *   init-edit-rendered        AudioUnitInitialize, the edits, ONE AudioUnitRender of 512 frames, the save: the two pins'
 *                             control (round 11), the same window with the render the queue waits for, so a LOST there
 *                             is the missing render's, not a drive that cannot see a kept edit.
 * The edits are set in the order given, so a leg with Preset among them drives the carry's ORDER (round 11: the
 * au_restore_order_check legs UNINIT-EDIT-PRESET-FIRST and -LAST give uninit-edit-cleanup and -never Preset first or
 * last).
 *   never-init-save           no edit and no AudioUnitInitialize: the save alone (round 10's minor: a host saving a
 *                             unit it never started).
 * Each edit prints `edit <id> set <v> shows <first instance's AudioUnitGetParameter after the leg> reopen <second
 * instance's>`; values-out gets the SECOND instance's id=value lines (the first's for never-init-save, which reopens
 * nothing), save-out the first instance's save. A chunk is needed only by uninit-edit-then-restore (`-` elsewhere).
 * THE WINDOW STEPS (stage A review round 12). An edit leg's steps run in the order given: `--edit` a host's
 * AudioUnitSetParameter, `--window <id>=<value>` horde's own window edit call (preview::edit, the call its preset menu,
 * Prev and Next make, queued in horde and flushed on request), reached through the bridge extension's test-only `edit`
 * on the wrapper's own CLAP instance (the clap_plugin_t the AU's UI connection property hands its Cocoa view), and
 * `--idle <ms>` the main run loop for that long, so the wrapper's 10 ms onIdle timer runs, as a host's main thread
 * does between a user's actions. Without --window and --idle the steps are the edits alone, as before. Each window edit
 * prints `window <id> set <v> shows <first instance's value after the leg> reopen <second instance's>`.
 * Round 13 (ADR-418 r2 and r3): `--page <id>=<key>=<v>` is the page's value set of manifest key <key> (host id <id>) to
 * v, as the page sends it (a `set` message through the bridge extension's receive, the call the web view makes), and
 * prints `page <id> set <v> shows <...> reopen <...>` as a window edit does; `--show <id>` prints `show <id> <value>`, the
 * AU's AudioUnitGetParameter at that step, so a leg reads what the host's panel shows BEFORE its save. An edit leg needs
 * one step at least, of any kind (round 13: a window or page edit alone is a leg).
 *
 * PRINTS, one line each: each AudioUnitInitialize / AudioUnitUninitialize result; the fresh ClassInfo's `data` size and
 * FNV-1a 64 digest (default run only); the SetProperty result; per property, the notifications and how many fired while
 * SetProperty(ClassInfo) was on the stack; the deepest listener nesting; with --save-in-listener, every in-listener
 * GetProperty's result and its data's size and FNV-1a 64 digest; then
 *   `au_restore_bench: values <n> digest <FNV-1a 64 of the id=value lines>`
 * over AudioUnitGetParameter for every id in the global ParameterList, sorted by id, as %.9g of the Float32 the AU
 * holds. values-out gets those lines; save-out the `data` of a GetProperty(ClassInfo) after the restore (its result,
 * size and digest printed as `GetProperty(ClassInfo) after -> <r>, data <n> bytes digest <d>`), made after the leg's
 * last step.
 *
 * Asserts nothing: tools/au_restore_order_check.py (./verify full) reads it. Exits nonzero only when the bundle, its
 * factory or an instance could not be made: a measurement that did not happen. Listener nesting is capped at 8 (a
 * listener that would recurse past it prints RECURSION and stops), so a recursion is a line, not a stack overflow.
 * macOS only.
 */
#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>

#include "bridge_ext.h"                  // the preview's bridge extension: its test-only window edit call
#include "detail/auv2/auv2_shared.h"     // the wrapper's UI connection property: the CLAP instance its view drives

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

struct Count {
  AudioUnitPropertyID id;
  const char* name;
  int all = 0, during = 0;
};
Count counts[] = {{kAudioUnitProperty_ParameterList, "ParameterList"},
                  {kAudioUnitProperty_ParameterInfo, "ParameterInfo"},
                  {kAudioUnitProperty_ClassInfo, "ClassInfo"}};
int in_set = 0;           // SetProperty(ClassInfo) frames on the stack
int nesting = 0, deepest = 0;
bool save_in_listener = false, recursion = false;
std::string leg;          // --leg: empty is the default run
std::vector<std::pair<AudioUnitParameterID, AudioUnitParameterValue>> edits;   // --edit id=value, in order
// Round 12: every step of an edit leg in command-line order: a host edit (--edit), a window edit (--window) or an idle
// (--idle, `value` its milliseconds). The window edits are listed apart as well, for their lines.
struct Step {
  enum Kind { Host, Window, Idle, Page, Show } kind;
  AudioUnitParameterID id;
  AudioUnitParameterValue value;
  std::string key;   // Page: the manifest key the page names
};
std::vector<Step> steps;
std::vector<std::pair<AudioUnitParameterID, AudioUnitParameterValue>> window_edits, page_edits;
std::vector<std::string> listener_saves;

std::uint64_t fnv(const std::string& text) {   // FNV-1a 64, as vst3_save_bench's
  std::uint64_t h = 1469598103934665603ull;
  for (const unsigned char c : text) h = (h ^ c) * 1099511628211ull;
  return h;
}

std::string data_of(CFPropertyListRef plist) {
  if (!plist || CFGetTypeID(plist) != CFDictionaryGetTypeID()) return {};
  const void* d = CFDictionaryGetValue(CFDictionaryRef(plist), CFSTR(kAUPresetDataKey));
  if (!d || CFGetTypeID(d) != CFDataGetTypeID()) return {};
  return std::string(reinterpret_cast<const char*>(CFDataGetBytePtr(CFDataRef(d))), std::size_t(CFDataGetLength(CFDataRef(d))));
}

void listener(void*, AudioUnit unit, AudioUnitPropertyID id, AudioUnitScope, AudioUnitElement) {
  for (Count& c : counts)
    if (c.id == id) {
      ++c.all;
      if (in_set > 0) ++c.during;
    }
  if (++nesting > deepest) deepest = nesting;
  if (nesting > 8) {
    recursion = true;
  } else if (save_in_listener && id == kAudioUnitProperty_ClassInfo) {
    CFPropertyListRef plist = nullptr;
    UInt32 size = sizeof plist;
    const OSStatus r = AudioUnitGetProperty(unit, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &plist, &size);
    char line[192];
    const std::string data = data_of(plist);
    std::snprintf(line, sizeof line, "GetProperty(ClassInfo) in the listener, %s SetProperty -> %d, data %zu bytes digest %016llx",
                  in_set > 0 ? "inside" : "outside", int(r), data.size(), static_cast<unsigned long long>(fnv(data)));
    listener_saves.push_back(line);
    if (plist) CFRelease(plist);
  }
  --nesting;
}

OSType code(CFDictionaryRef d, CFStringRef key) {
  const void* v = CFDictionaryGetValue(d, key);
  char s[8] = {};
  if (!v || CFGetTypeID(v) != CFStringGetTypeID() || !CFStringGetCString(CFStringRef(v), s, sizeof s, kCFStringEncodingASCII)) return 0;
  return OSType(std::uint8_t(s[0])) << 24 | OSType(std::uint8_t(s[1])) << 16 | OSType(std::uint8_t(s[2])) << 8 | OSType(std::uint8_t(s[3]));
}

// The dictionary the wrapper's SaveState writes (clap-wrapper's default stream format), `data` the chunk.
CFMutableDictionaryRef made_dict(const AudioComponentDescription& desc, const std::string& chunk) {
  CFMutableDictionaryRef d =
      CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
  auto num = [&](CFStringRef key, SInt32 v) {
    CFNumberRef n = CFNumberCreate(nullptr, kCFNumberSInt32Type, &v);
    CFDictionarySetValue(d, key, n);
    CFRelease(n);
  };
  num(CFSTR(kAUPresetVersionKey), 0);
  num(CFSTR(kAUPresetTypeKey), SInt32(desc.componentType));
  num(CFSTR(kAUPresetSubtypeKey), SInt32(desc.componentSubType));
  num(CFSTR(kAUPresetManufacturerKey), SInt32(desc.componentManufacturer));
  CFDataRef data = CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(chunk.data()), CFIndex(chunk.size()));
  CFDictionarySetValue(d, CFSTR(kAUPresetDataKey), data);
  CFRelease(data);
  CFDictionarySetValue(d, CFSTR(kAUPresetNameKey), CFSTR("Program"));
  return d;
}

std::string read_file(const char* path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

// Round 12: the preview's bridge extension on the AU's own CLAP instance, through the UI connection property the
// wrapper's Cocoa view reads (wrappedview.asinclude.mm); null if the unit is not the preview or the property fails.
const preview_bridge_ext* bridge_of(AudioUnit unit, const clap_plugin_t** plugin) {
  static free_audio::auv2_wrapper::ui_connection conn;   // the view keeps its copy static too: it holds std::functions
  UInt32 size = sizeof conn;
  if (AudioUnitGetProperty(unit, kAudioUnitProperty_ClapWrapper_UIConnection_id, kAudioUnitScope_Global, 0, &conn, &size) != noErr ||
      !conn._plugin || !conn._plugin->_plugin)
    return nullptr;
  *plugin = conn._plugin->_plugin;
  return static_cast<const preview_bridge_ext*>((*plugin)->get_extension(*plugin, kPreviewBridgeExt));
}

// The main run loop for `ms`: the wrapper's onIdle timer (os::attach, on the run loop the instance was made on) fires
// every 10 ms. Looped on a steady clock: CFRunLoopRunInMode may return before its timeout.
void idle(double ms) {
  const auto until = std::chrono::steady_clock::now() + std::chrono::duration<double, std::milli>(ms);
  while (std::chrono::steady_clock::now() < until)
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, std::chrono::duration<double>(until - std::chrono::steady_clock::now()).count(), false);
}

// SetProperty(ClassInfo) with `dict`, counted as on the stack for the listeners; prints and returns the result.
OSStatus set_class_info(AudioUnit unit, CFDictionaryRef dict, std::size_t bytes) {
  CFPropertyListRef plist = dict;
  ++in_set;
  const OSStatus r = AudioUnitSetProperty(unit, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &plist, sizeof plist);
  --in_set;
  std::printf("au_restore_bench: SetProperty(ClassInfo, %zu bytes) -> %d\n", bytes, int(r));
  return r;
}

bool write_file(const char* path, const std::string& text) {
  std::FILE* f = std::fopen(path, "wb");
  if (!f) return false;
  std::fwrite(text.data(), 1, text.size(), f);
  return std::fclose(f) == 0;
}

}  // namespace

int main(int argc, char** argv) {
  std::setvbuf(stdout, nullptr, _IONBF, 0);   // a plug-in that dies takes a buffered stdout with it
  for (; argc >= 2 && std::strncmp(argv[1], "--", 2) == 0; ++argv, --argc) {
    if (std::strcmp(argv[1], "--save-in-listener") == 0) save_in_listener = true;
    else if (std::strcmp(argv[1], "--leg") == 0 && argc >= 3) { leg = argv[2]; ++argv; --argc; }
    else if (std::strcmp(argv[1], "--edit") == 0 && argc >= 3) {
      unsigned id = 0;
      float v = 0;
      if (std::sscanf(argv[2], "%u=%f", &id, &v) != 2) { std::printf("au_restore_bench: --edit wants id=value, not %s\n", argv[2]); return 2; }
      edits.emplace_back(AudioUnitParameterID(id), AudioUnitParameterValue(v));
      steps.push_back({Step::Host, AudioUnitParameterID(id), AudioUnitParameterValue(v)});
      ++argv;
      --argc;
    }
    else if (std::strcmp(argv[1], "--window") == 0 && argc >= 3) {
      unsigned id = 0;
      float v = 0;
      if (std::sscanf(argv[2], "%u=%f", &id, &v) != 2) { std::printf("au_restore_bench: --window wants id=value, not %s\n", argv[2]); return 2; }
      window_edits.emplace_back(AudioUnitParameterID(id), AudioUnitParameterValue(v));
      steps.push_back({Step::Window, AudioUnitParameterID(id), AudioUnitParameterValue(v)});
      ++argv;
      --argc;
    }
    else if (std::strcmp(argv[1], "--page") == 0 && argc >= 3) {
      unsigned id = 0;
      char key[128] = {};
      float v = 0;
      if (std::sscanf(argv[2], "%u=%127[^=]=%f", &id, key, &v) != 3) { std::printf("au_restore_bench: --page wants id=key=v, not %s\n", argv[2]); return 2; }
      page_edits.emplace_back(AudioUnitParameterID(id), AudioUnitParameterValue(v));
      steps.push_back({Step::Page, AudioUnitParameterID(id), AudioUnitParameterValue(v), key});
      ++argv;
      --argc;
    }
    else if (std::strcmp(argv[1], "--show") == 0 && argc >= 3) {
      unsigned id = 0;
      if (std::sscanf(argv[2], "%u", &id) != 1) { std::printf("au_restore_bench: --show wants an id, not %s\n", argv[2]); return 2; }
      steps.push_back({Step::Show, AudioUnitParameterID(id), 0});
      ++argv;
      --argc;
    }
    else if (std::strcmp(argv[1], "--idle") == 0 && argc >= 3) {
      float ms = 0;
      if (std::sscanf(argv[2], "%f", &ms) != 1 || ms < 0) { std::printf("au_restore_bench: --idle wants milliseconds, not %s\n", argv[2]); return 2; }
      steps.push_back({Step::Idle, 0, AudioUnitParameterValue(ms)});
      ++argv;
      --argc;
    }
    else { std::printf("au_restore_bench: unknown flag %s\n", argv[1]); return 2; }
  }
  const bool edit_leg = leg.rfind("uninit-edit-", 0) == 0 || leg.rfind("init-edit-", 0) == 0;
  const bool known = leg.empty() || leg == "uninit-save" || leg == "pre-init-restore" || leg == "after-cleanup-restore" ||
                     leg == "uninit-edit-cleanup" || leg == "uninit-edit-never" || leg == "uninit-edit-reinit" ||
                     leg == "uninit-edit-then-restore" || leg == "never-init-save" || leg == "init-edit-unrendered" ||
                     leg == "init-edit-cleanup" || leg == "init-edit-rendered";
  const bool wants_chunk = !leg.empty() && !edit_leg && leg != "never-init-save";
  const bool chunk_given = argc >= 3 && std::strcmp(argv[2], "-") != 0;
  if (argc < 3 || !known || (wants_chunk && !chunk_given) || ((leg == "uninit-edit-then-restore") != (edit_leg && chunk_given)) ||
      (edit_leg != !steps.empty())) {
    std::printf("usage: au_restore_bench [--save-in-listener] [--leg uninit-save|pre-init-restore|after-cleanup-restore|"
                "uninit-edit-cleanup|uninit-edit-never|uninit-edit-reinit|uninit-edit-then-restore|init-edit-unrendered|"
                "init-edit-cleanup|init-edit-rendered|never-init-save] "
                "[--edit id=value | --window id=value | --page id=key=v | --show id | --idle ms ...] <x.component> "
                "<state-chunk-file|-> [values-out] [save-out] (the three restore legs and uninit-edit-then-restore need a "
                "chunk, the other edit legs `-`; the steps with an edit leg only, which needs one step at least)\n");
    return 2;
  }
  CFStringRef path = CFStringCreateWithCString(nullptr, argv[1], kCFStringEncodingUTF8);
  CFURLRef url = CFURLCreateWithFileSystemPath(nullptr, path, kCFURLPOSIXPathStyle, true);
  CFBundleRef bundle = CFBundleCreate(nullptr, url);
  CFRelease(url);
  CFRelease(path);
  if (!bundle || !CFBundleLoadExecutable(bundle)) { std::printf("au_restore_bench: the bundle did not load\n"); return 1; }
  const void* list = CFBundleGetValueForInfoDictionaryKey(bundle, CFSTR("AudioComponents"));
  if (!list || CFGetTypeID(list) != CFArrayGetTypeID() || CFArrayGetCount(CFArrayRef(list)) < 1) {
    std::printf("au_restore_bench: no AudioComponents in the bundle's Info.plist\n");
    return 1;
  }
  const auto ac = CFDictionaryRef(CFArrayGetValueAtIndex(CFArrayRef(list), 0));
  const void* fname = CFDictionaryGetValue(ac, CFSTR("factoryFunction"));
  auto factory = fname && CFGetTypeID(fname) == CFStringGetTypeID()
                     ? reinterpret_cast<AudioComponentFactoryFunction>(CFBundleGetFunctionPointerForName(bundle, CFStringRef(fname)))
                     : nullptr;
  AudioComponentDescription desc{code(ac, CFSTR("type")), code(ac, CFSTR("subtype")), code(ac, CFSTR("manufacturer")), 0, 0};
  if (!factory || !desc.componentType) { std::printf("au_restore_bench: no factory function or description\n"); return 1; }
  AudioComponent comp = AudioComponentRegister(&desc, CFSTR("au_restore_bench"), 1, factory);
  AudioComponentInstance unit = nullptr;
  if (!comp || AudioComponentInstanceNew(comp, &unit) != noErr || !unit) {
    std::printf("au_restore_bench: no instance (AudioComponentRegister/InstanceNew)\n");
    return 1;
  }
  auto initialize = [&] { std::printf("au_restore_bench: AudioUnitInitialize -> %d\n", int(AudioUnitInitialize(unit))); };
  auto uninitialize = [&] { std::printf("au_restore_bench: AudioUnitUninitialize -> %d\n", int(AudioUnitUninitialize(unit))); };
  auto listen = [&] { for (const Count& c : counts) AudioUnitAddPropertyListener(unit, c.id, listener, nullptr); };
  CFPropertyListRef fresh = nullptr;
  UInt32 size = sizeof fresh;

  if (edit_leg || leg == "never-init-save") {
    std::printf("au_restore_bench: --leg %s\n", leg.c_str());
    auto set_edits = [&] {
      for (const Step& st : steps) {
        if (st.kind == Step::Host) {
          std::printf("au_restore_bench: AudioUnitSetParameter(%u, %.9g) -> %d\n", unsigned(st.id), double(st.value),
                      int(AudioUnitSetParameter(unit, st.id, kAudioUnitScope_Global, 0, st.value, 0)));
        } else if (st.kind == Step::Window) {
          const clap_plugin_t* plugin = nullptr;
          const preview_bridge_ext* bridge = bridge_of(unit, &plugin);
          if (bridge && bridge->edit) bridge->edit(plugin, st.id, double(st.value));
          std::printf("au_restore_bench: window edit(%u, %.9g) -> %s\n", unsigned(st.id), double(st.value),
                      bridge && bridge->edit ? "queued" : "NO BRIDGE");
        } else if (st.kind == Step::Page) {
          const clap_plugin_t* plugin = nullptr;
          const preview_bridge_ext* bridge = bridge_of(unit, &plugin);
          char json[256];
          static int seq = 0;
          std::snprintf(json, sizeof json, "{\"seq\":%d,\"type\":\"set\",\"values\":{\"%s\":%.9g}}", ++seq, st.key.c_str(), double(st.value));
          if (bridge && bridge->receive) bridge->receive(plugin, json);
          std::printf("au_restore_bench: page receive(%s) -> %s\n", json, bridge && bridge->receive ? "queued" : "NO BRIDGE");
        } else if (st.kind == Step::Show) {
          AudioUnitParameterValue v = 0;
          const OSStatus g = AudioUnitGetParameter(unit, st.id, kAudioUnitScope_Global, 0, &v);
          std::printf("au_restore_bench: show %u %s%.9g\n", unsigned(st.id), g == noErr ? "" : "UNREAD ", double(v));
        } else {
          idle(double(st.value));
          std::printf("au_restore_bench: idle %.9g ms\n", double(st.value));
        }
      }
    };
    if (leg == "uninit-edit-cleanup") { initialize(); uninitialize(); set_edits(); }
    else if (leg == "uninit-edit-never") set_edits();
    else if (leg == "uninit-edit-reinit") { set_edits(); initialize(); }
    else if (leg == "init-edit-unrendered") { initialize(); set_edits(); }
    else if (leg == "init-edit-cleanup") { initialize(); set_edits(); uninitialize(); }
    else if (leg == "init-edit-rendered") {
      initialize();
      set_edits();
      // One render of the unit's own output format: an instrument pulls no input, so no render callback is set.
      AudioStreamBasicDescription fmt{};
      UInt32 fs = sizeof fmt;
      AudioUnitGetProperty(unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &fmt, &fs);
      const UInt32 frames = 512, channels = std::max<UInt32>(1, fmt.mChannelsPerFrame);
      const bool planar = (fmt.mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
      const UInt32 buffers = planar ? channels : 1;
      std::vector<float> samples(std::size_t(frames) * channels);
      std::vector<unsigned char> list(offsetof(AudioBufferList, mBuffers) + sizeof(AudioBuffer) * buffers);
      auto* abl = reinterpret_cast<AudioBufferList*>(list.data());
      abl->mNumberBuffers = buffers;
      for (UInt32 b = 0; b < buffers; ++b) {
        abl->mBuffers[b].mNumberChannels = planar ? 1 : channels;
        abl->mBuffers[b].mDataByteSize = UInt32(sizeof(float)) * frames * (planar ? 1 : channels);
        abl->mBuffers[b].mData = samples.data() + std::size_t(b) * frames;
      }
      AudioTimeStamp ts{};
      ts.mSampleTime = 0;
      ts.mFlags = kAudioTimeStampSampleTimeValid;
      AudioUnitRenderActionFlags flags = 0;
      std::printf("au_restore_bench: AudioUnitRender(%u frames, %u channels%s) -> %d\n", unsigned(frames), unsigned(channels),
                  planar ? ", planar" : "", int(AudioUnitRender(unit, &flags, &ts, 0, frames, abl)));
    }
    else if (leg == "uninit-edit-then-restore") {
      set_edits();
      const std::string chunk = read_file(argv[2]);
      CFMutableDictionaryRef dict = made_dict(desc, chunk);
      set_class_info(unit, dict, chunk.size());
      CFRelease(dict);
    }
    CFPropertyListRef saved = nullptr;
    size = sizeof saved;
    const OSStatus sr = AudioUnitGetProperty(unit, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &saved, &size);
    const std::string back = data_of(saved);
    std::printf("au_restore_bench: GetProperty(ClassInfo) after -> %d, data %zu bytes digest %016llx\n", int(sr),
                back.size(), static_cast<unsigned long long>(fnv(back)));
    if (argc >= 5 && !write_file(argv[4], back)) { std::printf("au_restore_bench: could not write %s\n", argv[4]); return 1; }
    std::vector<AudioUnitParameterValue> shows, window_shows, page_shows;
    for (const auto& [id, v] : edits) {
      AudioUnitParameterValue s = 0;
      AudioUnitGetParameter(unit, id, kAudioUnitScope_Global, 0, &s);
      shows.push_back(s);
    }
    for (const auto& [id, v] : window_edits) {
      AudioUnitParameterValue s = 0;
      AudioUnitGetParameter(unit, id, kAudioUnitScope_Global, 0, &s);
      window_shows.push_back(s);
    }
    for (const auto& [id, v] : page_edits) {
      AudioUnitParameterValue s = 0;
      AudioUnitGetParameter(unit, id, kAudioUnitScope_Global, 0, &s);
      page_shows.push_back(s);
    }
    // The reopened document: a second instance, initialised, given the save. never-init-save reopens nothing.
    AudioComponentInstance reopened = nullptr;
    if (edit_leg) {
      if (sr != noErr || !saved || AudioComponentInstanceNew(comp, &reopened) != noErr || !reopened) {
        std::printf("au_restore_bench: reopen: no save to reopen or no second instance (save -> %d)\n", int(sr));
      } else {
        std::printf("au_restore_bench: reopen: AudioUnitInitialize -> %d\n", int(AudioUnitInitialize(reopened)));
        CFPropertyListRef plist = saved;
        std::printf("au_restore_bench: reopen: SetProperty(ClassInfo, %zu bytes) -> %d\n", back.size(),
                    int(AudioUnitSetProperty(reopened, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &plist, sizeof plist)));
      }
    }
    AudioUnit read_from = reopened ? reopened : unit;
    for (std::size_t i = 0; i < edits.size(); ++i) {
      AudioUnitParameterValue r = 0;
      const OSStatus g = reopened ? AudioUnitGetParameter(reopened, edits[i].first, kAudioUnitScope_Global, 0, &r) : -1;
      std::printf("au_restore_bench: edit %u set %.9g shows %.9g reopen %s%.9g\n", unsigned(edits[i].first),
                  double(edits[i].second), double(shows[i]), g == noErr ? "" : "UNREAD ", double(r));
    }
    for (std::size_t i = 0; i < window_edits.size(); ++i) {
      AudioUnitParameterValue r = 0;
      const OSStatus g = reopened ? AudioUnitGetParameter(reopened, window_edits[i].first, kAudioUnitScope_Global, 0, &r) : -1;
      std::printf("au_restore_bench: window %u set %.9g shows %.9g reopen %s%.9g\n", unsigned(window_edits[i].first),
                  double(window_edits[i].second), double(window_shows[i]), g == noErr ? "" : "UNREAD ", double(r));
    }
    for (std::size_t i = 0; i < page_edits.size(); ++i) {
      AudioUnitParameterValue r = 0;
      const OSStatus g = reopened ? AudioUnitGetParameter(reopened, page_edits[i].first, kAudioUnitScope_Global, 0, &r) : -1;
      std::printf("au_restore_bench: page %u set %.9g shows %.9g reopen %s%.9g\n", unsigned(page_edits[i].first),
                  double(page_edits[i].second), double(page_shows[i]), g == noErr ? "" : "UNREAD ", double(r));
    }
    UInt32 nb = 0;
    std::vector<AudioUnitParameterID> all;
    if (AudioUnitGetPropertyInfo(read_from, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &nb, nullptr) == noErr) {
      all.resize(nb / sizeof(AudioUnitParameterID));
      AudioUnitGetProperty(read_from, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, all.data(), &nb);
      all.resize(nb / sizeof(AudioUnitParameterID));
    }
    std::sort(all.begin(), all.end());
    std::string lines;
    int unread = 0;
    for (const AudioUnitParameterID id : all) {
      AudioUnitParameterValue v = 0;
      if (AudioUnitGetParameter(read_from, id, kAudioUnitScope_Global, 0, &v) != noErr) { ++unread; continue; }
      char buf[64];
      std::snprintf(buf, sizeof buf, "%u=%.9g\n", unsigned(id), double(v));
      lines += buf;
    }
    std::printf("au_restore_bench: values %zu digest %016llx unread %d\n", all.size(), static_cast<unsigned long long>(fnv(lines)), unread);
    if (argc >= 4 && !write_file(argv[3], lines)) { std::printf("au_restore_bench: could not write %s\n", argv[3]); return 1; }
    if (saved) CFRelease(saved);
    if (reopened) {
      AudioUnitUninitialize(reopened);
      AudioComponentInstanceDispose(reopened);
    }
    AudioUnitUninitialize(unit);
    AudioComponentInstanceDispose(unit);
    return 0;
  }
  if (!leg.empty()) {
    std::printf("au_restore_bench: --leg %s\n", leg.c_str());
    const std::string chunk = read_file(argv[2]);
    CFMutableDictionaryRef dict = made_dict(desc, chunk);
    if (leg == "uninit-save") {
      initialize();
      listen();
      set_class_info(unit, dict, chunk.size());
      uninitialize();
    } else if (leg == "pre-init-restore") {
      listen();
      set_class_info(unit, dict, chunk.size());
      initialize();
    } else {   // after-cleanup-restore
      initialize();
      uninitialize();
      listen();
      set_class_info(unit, dict, chunk.size());
      initialize();
    }
    CFRelease(dict);
  } else {
    initialize();
    const OSStatus got = AudioUnitGetProperty(unit, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &fresh, &size);
    const std::string fresh_data = data_of(fresh);
    std::printf("au_restore_bench: fresh GetProperty(ClassInfo) -> %d, data %zu bytes digest %016llx\n", int(got),
                fresh_data.size(), static_cast<unsigned long long>(fnv(fresh_data)));
    listen();
    if (std::strcmp(argv[2], "-") != 0) {
      if (got != noErr || !fresh || CFGetTypeID(fresh) != CFDictionaryGetTypeID()) {
        std::printf("au_restore_bench: no fresh ClassInfo dictionary to restore into\n");
        return 1;
      }
      const std::string chunk = read_file(argv[2]);
      CFMutableDictionaryRef dict = CFDictionaryCreateMutableCopy(nullptr, 0, CFDictionaryRef(fresh));
      CFDataRef data = CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(chunk.data()), CFIndex(chunk.size()));
      CFDictionarySetValue(dict, CFSTR(kAUPresetDataKey), data);
      CFRelease(data);
      set_class_info(unit, dict, chunk.size());
      CFRelease(dict);
    }
  }
  for (const Count& c : counts)
    std::printf("au_restore_bench: notified %s %d (%d during SetProperty)\n", c.name, c.all, c.during);
  std::printf("au_restore_bench: listener nesting deepest %d%s\n", deepest, recursion ? " RECURSION (capped at 8)" : "");
  for (const std::string& l : listener_saves) std::printf("au_restore_bench: %s\n", l.c_str());

  UInt32 bytes = 0;
  std::vector<AudioUnitParameterID> ids;
  if (AudioUnitGetPropertyInfo(unit, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &bytes, nullptr) == noErr) {
    ids.resize(bytes / sizeof(AudioUnitParameterID));
    AudioUnitGetProperty(unit, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, ids.data(), &bytes);
    ids.resize(bytes / sizeof(AudioUnitParameterID));
  }
  std::sort(ids.begin(), ids.end());
  std::string lines;
  int unread = 0;
  for (const AudioUnitParameterID id : ids) {
    AudioUnitParameterValue v = 0;
    if (AudioUnitGetParameter(unit, id, kAudioUnitScope_Global, 0, &v) != noErr) { ++unread; continue; }
    char buf[64];
    std::snprintf(buf, sizeof buf, "%u=%.9g\n", unsigned(id), double(v));
    lines += buf;
  }
  std::printf("au_restore_bench: values %zu digest %016llx unread %d\n", ids.size(), static_cast<unsigned long long>(fnv(lines)), unread);
  if (argc >= 4 && !write_file(argv[3], lines)) { std::printf("au_restore_bench: could not write %s\n", argv[3]); return 1; }
  if (argc >= 5) {
    CFPropertyListRef after = nullptr;
    size = sizeof after;
    const OSStatus r = AudioUnitGetProperty(unit, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &after, &size);
    const std::string back = data_of(after);
    std::printf("au_restore_bench: GetProperty(ClassInfo) after -> %d, data %zu bytes digest %016llx\n", int(r),
                back.size(), static_cast<unsigned long long>(fnv(back)));
    if (after) CFRelease(after);
    if (!write_file(argv[4], back)) { std::printf("au_restore_bench: could not write %s\n", argv[4]); return 1; }
  }
  for (const Count& c : counts) AudioUnitRemovePropertyListenerWithUserData(unit, c.id, listener, nullptr);
  if (fresh) CFRelease(fresh);
  AudioUnitUninitialize(unit);
  AudioComponentInstanceDispose(unit);
  return 0;
}
