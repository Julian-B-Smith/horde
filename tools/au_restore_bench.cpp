/*
 * au_restore_bench — an AU host's restore, host-free: the built .component, a chunk set as its ClassInfo, and what the
 * host then reads (B714 S2, ADR-418 stage A review round 8; the human: "Yes, check the AU in Live too").
 *
 *   au_restore_bench [--save-in-listener] <path/to/x.component> <state-chunk-file|-> [values-out] [save-out]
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
 * PRINTS, one line each: the SetProperty result; per property, the notifications and how many fired while
 * SetProperty(ClassInfo) was on the stack; the deepest listener nesting; with --save-in-listener, every in-listener
 * GetProperty's result and its data's size and FNV-1a 64 digest; then
 *   `au_restore_bench: values <n> digest <FNV-1a 64 of the id=value lines>`
 * over AudioUnitGetParameter for every id in the global ParameterList, sorted by id, as %.9g of the Float32 the AU
 * holds. values-out gets those lines; save-out the `data` of a GetProperty(ClassInfo) after the restore.
 *
 * Asserts nothing: tools/au_restore_order_check.py (./verify full) reads it. Exits nonzero only when the bundle, its
 * factory or an instance could not be made: a measurement that did not happen. Listener nesting is capped at 8 (a
 * listener that would recurse past it prints RECURSION and stops), so a recursion is a line, not a stack overflow.
 * macOS only.
 */
#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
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
    else { std::printf("au_restore_bench: unknown flag %s\n", argv[1]); return 2; }
  }
  if (argc < 3) {
    std::printf("usage: au_restore_bench [--save-in-listener] <x.component> <state-chunk-file|-> [values-out] [save-out]\n");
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
  std::printf("au_restore_bench: AudioUnitInitialize -> %d\n", int(AudioUnitInitialize(unit)));

  CFPropertyListRef fresh = nullptr;
  UInt32 size = sizeof fresh;
  const OSStatus got = AudioUnitGetProperty(unit, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &fresh, &size);
  std::printf("au_restore_bench: fresh GetProperty(ClassInfo) -> %d, data %zu bytes\n", int(got), data_of(fresh).size());
  for (const Count& c : counts) AudioUnitAddPropertyListener(unit, c.id, listener, nullptr);

  if (std::strcmp(argv[2], "-") != 0) {
    if (got != noErr || !fresh || CFGetTypeID(fresh) != CFDictionaryGetTypeID()) {
      std::printf("au_restore_bench: no fresh ClassInfo dictionary to restore into\n");
      return 1;
    }
    std::ifstream f(argv[2], std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string chunk = ss.str();
    CFMutableDictionaryRef dict = CFDictionaryCreateMutableCopy(nullptr, 0, CFDictionaryRef(fresh));
    CFDataRef data = CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(chunk.data()), CFIndex(chunk.size()));
    CFDictionarySetValue(dict, CFSTR(kAUPresetDataKey), data);
    CFRelease(data);
    CFPropertyListRef plist = dict;
    ++in_set;
    const OSStatus r = AudioUnitSetProperty(unit, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &plist, sizeof plist);
    --in_set;
    CFRelease(dict);
    std::printf("au_restore_bench: SetProperty(ClassInfo, %zu bytes) -> %d\n", chunk.size(), int(r));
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
    std::printf("au_restore_bench: GetProperty(ClassInfo) after -> %d, data %zu bytes\n", int(r), back.size());
    if (after) CFRelease(after);
    if (!write_file(argv[4], back)) { std::printf("au_restore_bench: could not write %s\n", argv[4]); return 1; }
  }
  for (const Count& c : counts) AudioUnitRemovePropertyListenerWithUserData(unit, c.id, listener, nullptr);
  if (fresh) CFRelease(fresh);
  AudioUnitUninitialize(unit);
  AudioComponentInstanceDispose(unit);
  return 0;
}
