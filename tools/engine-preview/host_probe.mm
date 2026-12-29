// Two things a host does that no probe of the CLAP shows, each of which has crashed one (2026-12-29). build.sh runs both
// on every --play build, before anything is installed: a crash here is a crash in Live.
//   host_probe au <component>    makes the Audio Unit as a host does, plays one note, and hears it start and end
//   host_probe close <clap>      destroys the plug-in with its window still open, then lets the window go
// The AU is registered for this process alone (AudioComponentRegister): nothing is installed. Nothing is put on screen.
#import <AppKit/AppKit.h>
#import <AudioToolbox/AudioToolbox.h>
#include <clap/clap.h>
#include <dlfcn.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
  std::printf("%s %s\n", ok ? "ok " : "RED", what.c_str());
  if (!ok) ++failures;
}
void pump(double seconds) { [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:seconds]]; }

OSType code(NSString* s) {
  const char* c = s.UTF8String;
  return s.length == 4 ? OSType(c[0]) << 24 | OSType(c[1]) << 16 | OSType(c[2]) << 8 | OSType(c[3]) : 0;
}

void au(const char* path) {
  CFBundleRef bundle = CFBundleCreate(nullptr, (__bridge CFURLRef)[NSURL fileURLWithPath:@(path)]);
  if (!bundle || !CFBundleLoadExecutable(bundle)) return check(false, "the component's binary loads");
  NSDictionary* one = [(__bridge NSArray*)CFBundleGetValueForInfoDictionaryKey(bundle, CFSTR("AudioComponents")) firstObject];
  AudioComponentDescription desc{code(one[@"type"]), code(one[@"subtype"]), code(one[@"manufacturer"]), 0, 0};
  const auto make = AudioComponentFactoryFunction(one ? CFBundleGetFunctionPointerForName(bundle, (__bridge CFStringRef)one[@"factoryFunction"]) : nullptr);
  if (!make) return check(false, "the component names its factory");
  AudioUnit unit = nullptr;
  AudioComponentInstanceNew(AudioComponentRegister(&desc, CFSTR("host_probe"), 1, make), &unit);
  check(unit != nullptr, "the Audio Unit is created");
  if (!unit) return;
  constexpr UInt32 kFrames = 512;
  UInt32 most = kFrames;
  AudioUnitSetProperty(unit, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &most, sizeof most);
  check(AudioUnitInitialize(unit) == noErr, "it initialises");
  std::vector<float> l(kFrames), r(kFrames);
  AudioTimeStamp at{};
  at.mFlags = kAudioTimeStampSampleTimeValid;
  bool finite = true;
  OSStatus bad = noErr;
  const auto play = [&](int blocks) {   // the peak of the last of them
    float peak = 0;
    for (int i = 0; i < blocks; ++i) {
      struct { AudioBufferList list; AudioBuffer second; } b{};
      b.list.mNumberBuffers = 2;
      b.list.mBuffers[0] = {1, UInt32(kFrames * sizeof(float)), l.data()};
      (&b.list.mBuffers[0])[1] = {1, UInt32(kFrames * sizeof(float)), r.data()};
      AudioUnitRenderActionFlags flags = 0;
      if (const OSStatus e = AudioUnitRender(unit, &flags, &at, 0, kFrames, &b.list)) bad = e;
      at.mSampleTime += kFrames;
      peak = 0;
      for (UInt32 k = 0; k < kFrames; ++k) {
        finite = finite && std::isfinite(l[k]) && std::isfinite(r[k]);
        peak = std::max({peak, std::fabs(l[k]), std::fabs(r[k])});
      }
      pump(0);   // the wrapper's idle timer, as a host's main thread runs it
    }
    return peak;
  };
  const float before = play(4);
  MusicDeviceMIDIEvent(unit, 0x90, 60, 100, 0);
  const float held = play(80);
  MusicDeviceMIDIEvent(unit, 0x80, 60, 0, 0);
  const float after = play(900);
  char line[160];
  std::snprintf(line, sizeof line, "a note sounds and ends: peak %.4f before, %.4f held, %.6f ten seconds after", before, held, after);
  check(bad == noErr && finite && before == 0 && held > 0.003f && after < 1e-4f, line);
  AudioUnitUninitialize(unit);
  AudioComponentInstanceDispose(unit);
}

const clap_host_t kHost = {CLAP_VERSION, nullptr, "host_probe", "", "", "1", [](const clap_host_t*, const char*) -> const void* { return nullptr; },
                           [](const clap_host_t*) {}, [](const clap_host_t*) {}, [](const clap_host_t*) {}};

void close(const char* path) {
  std::string binary = path;
  const std::string name = binary.substr(binary.rfind('/') + 1);
  binary += "/Contents/MacOS/" + name.substr(0, name.rfind('.'));
  void* library = dlopen(binary.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!library) return check(false, std::string("dlopen: ") + dlerror());
  const auto* entry = static_cast<const clap_plugin_entry_t*>(dlsym(library, "clap_entry"));
  entry->init(path);
  const auto* factory = static_cast<const clap_plugin_factory_t*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
  const auto open = [&](const clap_plugin_gui_t*& gui, NSWindow*& window) {
    const clap_plugin_t* p = factory->create_plugin(factory, &kHost, factory->get_plugin_descriptor(factory, 0)->id);
    p->init(p);
    p->activate(p, 44100, 1, 512);
    gui = static_cast<const clap_plugin_gui_t*>(p->get_extension(p, CLAP_EXT_GUI));
    gui->create(p, CLAP_WINDOW_API_COCOA, false);
    window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 800, 600) styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
    clap_window_t parent{};
    parent.api = CLAP_WINDOW_API_COCOA;
    parent.cocoa = window.contentView;
    gui->set_parent(p, &parent);
    pump(0.5);
    return p;
  };
  const clap_plugin_gui_t* gui = nullptr;
  NSWindow* window = nil;
  const clap_plugin_t* p = open(gui, window);
  check(window.contentView.subviews.count > 0, "the window opens");
  p->deactivate(p);
  p->destroy(p);
  // The VST3 wrapper's order when a host releases its view last: the timer has had turns, then the window is let go by
  // the pointer to a plug-in that is gone.
  pump(0.5);
  check(window.contentView.subviews.count == 0, "destroying the plug-in takes its window with it");
  gui->destroy(p);
  pump(0.2);
  const clap_plugin_t* q = open(gui, window);
  gui->destroy(q);
  q->deactivate(q);
  q->destroy(q);
  pump(0.2);
  check(true, "a late close and a second instance do no harm");
}
}  // namespace

int main(int argc, char** argv) {
  std::setvbuf(stdout, nullptr, _IONBF, 0);   // a plug-in that dies takes a buffered stdout with it
  @autoreleasepool {
    [NSApplication sharedApplication];
    if (argc == 3 && !std::strcmp(argv[1], "au")) au(argv[2]);
    else if (argc == 3 && !std::strcmp(argv[1], "close")) close(argv[2]);
    else { std::printf("usage: host_probe au <component> | close <clap>\n"); return 2; }
  }
  std::printf("host probe, %s: %s\n", argv[1], failures ? "RED" : "GREEN");
  return failures ? 1 : 0;
}
