/*
 * vst3_save_bench — the SAME save, through the VST3 wrapper instead of CLAP.
 *
 * B204. Ableton loaded horde over VST3, not CLAP, when the save stalled
 * (Live's log: the last two entries before it ends are VST3 controller-state
 * notices four and a half minutes apart). save_bench timed the CLAP factory
 * path (deleted 2026-12-23, ADR-436); substituting that number for the VST3
 * one would be assuming away the exact layer the evidence points at. So this
 * loads the BUILT .vst3 bundle the way a host does — CFBundle, bundleEntry, GetPluginFactory, createInstance —
 * and times Steinberg::Vst::IComponent::getState, which is what Live calls.
 *
 * ARGUMENT: the path to the .vst3 bundle. Optional second argument: a file
 * holding a host chunk to setState first, so the adversarial patch can be
 * measured through this path too (the VST3 chunk IS our CLAP chunk — the
 * wrapper hands the stream straight to clap_plugin_state, libs/clap-wrapper/
 * src/wrapasvst3.cpp:276 — which is why a CLAP state blob loads here).
 *
 * `-` as the chunk argument loads nothing, so `vst3_save_bench <bundle> - <out>`
 * writes a fresh instance's save. `--inactive` (first) skips setupProcessing and
 * setActive, so the chunk is set on an initialised, never-activated component:
 * the order a host uses when it restores a set before it starts processing.
 * By default setState runs with no component handler, as a host restoring before
 * it sets one does (B714 S2, ADR-418 r7), and the bench sets its stub handler
 * right after. `--handler-first` (also first, with or without --inactive) sets
 * it before setState instead: the order the wrapper was written for.
 * `--pump <n>` (stage A review round 9, REPORTED only): right after setActive,
 * runs this thread's CFRunLoop n times for 20 ms each, so the wrapper's idle
 * timer (a 10 ms CFRunLoopTimer, detail/os/macos.mm) fires and its onIdle runs
 * the plug-in's on_main_thread, as a host with a run loop does after an
 * activation. Without it the drive runs no idle at all.
 *
 * THE CONTROLLER'S VALUES. After the restore and the handler, the bench reads
 * IEditController::getParamNormalized for every parameter (ClapAsVst3 is one
 * component that is also its own controller, so queryInterface reaches it) and
 * prints `values <n> digest <FNV-1a 64 of the id=value lines> restarts <k>`,
 * k the restartComponent calls the stub handler saw. That is the user-visible
 * outcome of a restore through a VST3 host: what its controller reads. getState
 * cannot see it — it goes straight to clap state.save and never touches the
 * wrapper's value cache. An optional fourth argument writes the id=value lines,
 * so a digest that differs can be diffed rather than guessed at.
 *
 * THE EDIT LEGS (stage A review round 10, REPORTED; ADR-418 r9 and the human's "Let's make sure to remember to test
 * the VST as well"): `--leg <leg> --edit <id>=<normalized> ...` measures whether a host's value change made while the
 * component is not processing reaches the plug-in's save. Each leg makes the edits its way, then getState; then a
 * SECOND instance (the reopened document: initialize, setupProcessing, setActive(true), the stub handler, setState with
 * that save) reads getParamNormalized of each edited id. One line per edit:
 *   `edit <id> set <v> shows <first controller's getParamNormalized after the leg> reopen <second's>`
 * and `process(0 samples, <n> changes) -> <result>` where the leg calls process. The legs:
 *   edit-inactive              initialize only; IEditController::setParamNormalized.
 *   edit-inactive-process0     initialize, setupProcessing, no setActive; process with 0 samples and the edits as
 *                              IParameterChanges (the SDK's parameter flush, AudioBusBuffers' note).
 *   edit-active-process0       setActive(true), no setProcessing; the same 0-sample process.
 *   edit-inactive-then-active  setParamNormalized while inactive, then setupProcessing and setActive(true).
 *   edit-inactive-then-setstate setParamNormalized while inactive, then setState with the chunk argument.
 *   edit-processing-unprocessed setActive(true), setProcessing(true), setParamNormalized, no process call.
 *   edit-processing-process0   setActive(true), setProcessing(true), the 0-sample process: the edit DELIVERED, the
 *                              control that the drive can see a kept edit at all.
 * The chunk argument is `-` for every leg but edit-inactive-then-setstate. The getState-out argument gets the save.
 *
 * THE WINDOW AND PAGE LEGS (stage A review round 13; ADR-418 r2 and r3, the human: "test the VST as well"). The steps
 * `--window <id>=<plain>` (horde's own window edit call, preview::edit: the one its Preset menu, Prev and Next make) and
 * `--page <id>=<key>=<v>` (the page's value set of manifest key <key>, host id <id>, as the web view sends it: a `set`
 * message through the bridge extension's receive), in the order given, reach the wrapper's own CLAP instance through
 * the preview's test-only export preview_test_newest_plugin (the VST3 wrapper hands its host no way to it). A
 * build without the preview's headers (the root build's horde) prints NO BRIDGE. The legs:
 *   window-then-setstate     initialize only; the steps; setState with the chunk argument; getState (getState-out).
 *   window-inactive          initialize, setupProcessing, setActive(true), setActive(false); the steps; getState.
 *   window-active-unprocessed initialize, setupProcessing, setActive(true), setProcessing(true); the steps; getState
 *                            with no process call between (ADR-418 r10's pinned window).
 * Then, as the edit legs, a reopened instance given the save, and per step `window <id> set <v> reopen <plain value>`
 * or `page <id> set <v> reopen <plain value>`: the reopened CLAP instance's own params get_value (the save's outcome,
 * in plain units, the instance reached the same way).
 *
 * The tool itself asserts nothing: it prints numbers and the setState result,
 * exits 0 unless the bundle could not be loaded at all (which is a measurement
 * that did not happen, and is worth a nonzero exit so it cannot be read as a
 * green run), and dies with the plug-in if setState crashes.
 * tools/vst3_restore_order_check.py (./verify full) is the gate that reads its
 * output and exit, on the preview's wrapped VST3 and on its unpatched control.
 * macOS only — the bundle-loading half is CoreFoundation.
 */

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "pluginterfaces/base/ftypes.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"   // kVstAudioEffectClass
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"   // IEditController, IComponentHandler
#include "pluginterfaces/vst/ivstevents.h"   // --sound's notes
#include "pluginterfaces/vst/ivsthostapplication.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"   // the edit legs' 0-sample process

// Round 13: the preview's bridge extension (its window edit and page receive calls), where the build has its headers.
#if __has_include(<clap/clap.h>) && __has_include("bridge_ext.h")
#include "bridge_ext.h"
#define VST3_BENCH_BRIDGE 1
#endif

#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#endif

using namespace Steinberg;

namespace
{

/* A memory IBStream. Hand-rolled rather than pulled from public.sdk so this
   tool links against pluginterfaces alone: public.sdk's main/ sources define a
   PLUGIN's entry points, and linking those into a HOST is how you get two
   GetPluginFactory definitions in one binary. */
class MemStream : public IBStream
{
 public:
  std::string data;
  int64 pos = 0;

  tresult PLUGIN_API queryInterface(const TUID iid, void **obj) override
  {
    if (FUnknownPrivate::iidEqual(iid, FUnknown::iid) ||
        FUnknownPrivate::iidEqual(iid, IBStream::iid))
    {
      *obj = this;
      return kResultOk;
    }
    *obj = nullptr;
    return kNoInterface;
  }
  uint32 PLUGIN_API addRef() override { return 1; }
  uint32 PLUGIN_API release() override { return 1; }

  tresult PLUGIN_API read(void *buffer, int32 numBytes, int32 *numBytesRead) override
  {
    const int64 take = std::min<int64>(numBytes, (int64)data.size() - pos);
    if (take > 0) std::memcpy(buffer, data.data() + pos, (size_t)take);
    pos += take > 0 ? take : 0;
    if (numBytesRead) *numBytesRead = (int32)(take > 0 ? take : 0);
    return kResultOk;
  }
  tresult PLUGIN_API write(void *buffer, int32 numBytes, int32 *numBytesWritten) override
  {
    data.append((const char *)buffer, (size_t)numBytes);
    pos = (int64)data.size();
    if (numBytesWritten) *numBytesWritten = numBytes;
    return kResultOk;
  }
  tresult PLUGIN_API seek(int64 p, int32 mode, int64 *result) override
  {
    if (mode == kIBSeekSet) pos = p;
    else if (mode == kIBSeekCur) pos += p;
    else pos = (int64)data.size() + p;
    if (pos < 0) pos = 0;
    if (pos > (int64)data.size()) pos = (int64)data.size();
    if (result) *result = pos;
    return kResultOk;
  }
  tresult PLUGIN_API tell(int64 *p) override
  {
    if (p) *p = pos;
    return kResultOk;
  }
};

/* THE MINIMUM HOST CONTEXT. IComponent::initialize(nullptr) died inside the
   wrapper with SIGSEGV and no output, which is why stdout is unbuffered above:
   clap-wrapper's ClapAsVst3 asks its context for IHostApplication and does not
   check the answer, so "no context" is not a lighter host, it is a null
   dereference. An object with a name is the smallest thing that gets past it —
   and it is also what a real host supplies, so the measurement stays on the
   path Live uses rather than on a degraded one. */
class HostApp : public Vst::IHostApplication
{
 public:
  tresult PLUGIN_API queryInterface(const TUID iid, void **obj) override
  {
    if (FUnknownPrivate::iidEqual(iid, FUnknown::iid) ||
        FUnknownPrivate::iidEqual(iid, Vst::IHostApplication::iid))
    {
      *obj = this;
      return kResultOk;
    }
    *obj = nullptr;
    return kNoInterface;
  }
  uint32 PLUGIN_API addRef() override { return 1; }
  uint32 PLUGIN_API release() override { return 1; }
  tresult PLUGIN_API getName(Vst::String128 name) override
  {
    const char *n = "vst3_save_bench";
    int i = 0;
    for (; n[i] && i < 127; i++) name[i] = (Vst::TChar)n[i];
    name[i] = 0;
    return kResultOk;
  }
  tresult PLUGIN_API createInstance(TUID, TUID, void **obj) override
  {
    *obj = nullptr;
    return kNotImplemented;
  }
};

/* A component handler that only counts restartComponent: the wrapper's param_rescan
   ends in one, so a count of 0 after a handler-first restore means the drive never
   reached the rescan it claims to compare. */
class Handler : public Vst::IComponentHandler
{
 public:
  int restarts = 0;
  int latency_asks = 0;
  tresult PLUGIN_API queryInterface(const TUID iid, void **obj) override
  {
    if (FUnknownPrivate::iidEqual(iid, FUnknown::iid) ||
        FUnknownPrivate::iidEqual(iid, Vst::IComponentHandler::iid))
    {
      *obj = this;
      return kResultOk;
    }
    *obj = nullptr;
    return kNoInterface;
  }
  uint32 PLUGIN_API addRef() override { return 1; }
  uint32 PLUGIN_API release() override { return 1; }
  tresult PLUGIN_API beginEdit(Vst::ParamID) override { return kResultOk; }
  tresult PLUGIN_API performEdit(Vst::ParamID, Vst::ParamValue) override { return kResultOk; }
  tresult PLUGIN_API endEdit(Vst::ParamID) override { return kResultOk; }
  tresult PLUGIN_API restartComponent(int32 flags) override
  {
    restarts++;
    latency_asks += (flags & Vst::kLatencyChanged) != 0;
    return kResultOk;
  }
};

/* The edits as a 0-sample process's IParameterChanges: one queue per parameter, one point at offset 0. */
class Queue : public Vst::IParamValueQueue
{
 public:
  Vst::ParamID id = 0;
  Vst::ParamValue value = 0;
  tresult PLUGIN_API queryInterface(const TUID iid, void **obj) override
  {
    if (FUnknownPrivate::iidEqual(iid, FUnknown::iid) || FUnknownPrivate::iidEqual(iid, Vst::IParamValueQueue::iid))
    {
      *obj = this;
      return kResultOk;
    }
    *obj = nullptr;
    return kNoInterface;
  }
  uint32 PLUGIN_API addRef() override { return 1; }
  uint32 PLUGIN_API release() override { return 1; }
  Vst::ParamID PLUGIN_API getParameterId() override { return id; }
  int32 PLUGIN_API getPointCount() override { return 1; }
  tresult PLUGIN_API getPoint(int32 index, int32 &sampleOffset, Vst::ParamValue &v) override
  {
    if (index != 0) return kInvalidArgument;
    sampleOffset = 0;
    v = value;
    return kResultOk;
  }
  tresult PLUGIN_API addPoint(int32, Vst::ParamValue, int32 &) override { return kResultFalse; }
};
class Changes : public Vst::IParameterChanges
{
 public:
  std::vector<Queue> queues;
  tresult PLUGIN_API queryInterface(const TUID iid, void **obj) override
  {
    if (FUnknownPrivate::iidEqual(iid, FUnknown::iid) || FUnknownPrivate::iidEqual(iid, Vst::IParameterChanges::iid))
    {
      *obj = this;
      return kResultOk;
    }
    *obj = nullptr;
    return kNoInterface;
  }
  uint32 PLUGIN_API addRef() override { return 1; }
  uint32 PLUGIN_API release() override { return 1; }
  int32 PLUGIN_API getParameterCount() override { return (int32)queues.size(); }
  Vst::IParamValueQueue *PLUGIN_API getParameterData(int32 index) override
  {
    return index >= 0 && index < (int32)queues.size() ? &queues[(size_t)index] : nullptr;
  }
  Vst::IParamValueQueue *PLUGIN_API addParameterData(const Vst::ParamID &, int32 &) override { return nullptr; }
};

/* --sound: the notes of one block. */
class Events : public Vst::IEventList
{
 public:
  std::vector<Vst::Event> list;
  tresult PLUGIN_API queryInterface(const TUID iid, void **obj) override
  {
    if (FUnknownPrivate::iidEqual(iid, FUnknown::iid) || FUnknownPrivate::iidEqual(iid, Vst::IEventList::iid))
    {
      *obj = this;
      return kResultOk;
    }
    *obj = nullptr;
    return kNoInterface;
  }
  uint32 PLUGIN_API addRef() override { return 1; }
  uint32 PLUGIN_API release() override { return 1; }
  int32 PLUGIN_API getEventCount() override { return (int32)list.size(); }
  tresult PLUGIN_API getEvent(int32 i, Vst::Event &e) override
  {
    if (i < 0 || i >= (int32)list.size()) return kInvalidArgument;
    e = list[(size_t)i];
    return kResultOk;
  }
  tresult PLUGIN_API addEvent(Vst::Event &) override { return kResultFalse; }
};

/* --sound: one instance in a host that saves and reloads. */
struct Instance
{
  static constexpr int32 kFrames = 512;
  Vst::IComponent *comp = nullptr;
  Vst::IAudioProcessor *proc = nullptr;
  bool make(IPluginFactory *factory, const TUID cid, FUnknown *context)
  {
    return factory->createInstance(cid, Vst::IComponent::iid, (void **)&comp) == kResultOk && comp &&
           comp->initialize(context) == kResultOk &&
           comp->queryInterface(Vst::IAudioProcessor::iid, (void **)&proc) == kResultOk && proc;
  }
  void start(double rate = 44100.0)
  {
    Vst::ProcessSetup setup{};
    setup.processMode = Vst::kRealtime;
    setup.symbolicSampleSize = Vst::kSample32;
    setup.maxSamplesPerBlock = kFrames;
    setup.sampleRate = rate;
    proc->setupProcessing(setup);
    comp->activateBus(Vst::kAudio, Vst::kOutput, 0, true);
    comp->activateBus(Vst::kEvent, Vst::kInput, 0, true);
    comp->setActive(true);
    proc->setProcessing(true);
  }
  void end()
  {
    proc->setProcessing(false);
    comp->setActive(false);
    proc->release();
    comp->terminate();
    comp->release();
  }
  std::string save()
  {
    MemStream s;
    return comp->getState(&s) == kResultOk ? s.data : std::string();
  }
  bool load(const std::string &chunk)
  {
    MemStream s;
    s.data = chunk;
    return comp->setState(&s) == kResultOk;
  }
  void run(int blocks, std::vector<float> *heard = nullptr, std::vector<Vst::Event> notes = {})
  {
    std::vector<float> l((size_t)kFrames), r((size_t)kFrames);
    float *channels[2] = {l.data(), r.data()};
    for (int i = 0; i < blocks; i++)
    {
      Vst::AudioBusBuffers out;
      out.numChannels = 2;
      out.channelBuffers32 = channels;
      Events events;
      if (i == 0) events.list = notes;
      Changes changes;
      Vst::ProcessData data;
      data.processMode = Vst::kRealtime;
      data.symbolicSampleSize = Vst::kSample32;
      data.numSamples = kFrames;
      data.numOutputs = 1;
      data.outputs = &out;
      data.inputEvents = &events;
      data.inputParameterChanges = &changes;
      proc->process(data);
      if (heard)
      {
        heard->insert(heard->end(), l.begin(), l.end());
        heard->insert(heard->end(), r.begin(), r.end());
      }
      else CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, false);   // the wrapper's timer: a load's new sound is built there
    }
  }
  static Vst::Event note(bool on, int16 key, int32 offset)
  {
    Vst::Event e{};
    e.sampleOffset = offset;
    e.type = on ? Vst::Event::kNoteOnEvent : Vst::Event::kNoteOffEvent;
    if (on) e.noteOn = {0, key, 0.f, 0.8f, 0, -1};
    else e.noteOff = {0, key, 0.f, -1, 0.f};
    return e;
  }
  // Two notes, the second while the first is held, then a release. `saved` is taken while both sound. From a restart:
  // when a running instance takes a load is the host's timer's business, and a free-running oscillator is then a block
  // or two older.
  std::vector<float> play(std::string *saved = nullptr)
  {
    proc->setProcessing(false);
    comp->setActive(false);
    comp->setActive(true);
    proc->setProcessing(true);
    run(8);
    std::vector<float> heard;
    run(40, &heard, {note(true, 60, 0)});
    run(20, &heard, {note(true, 67, 100)});
    if (saved) *saved = save();
    run(20, &heard);
    run(40, &heard, {note(false, 60, 0), note(false, 67, 0)});
    return heard;
  }
};

struct Timing
{
  double minUs = 0, medUs = 0;
  int reps = 0;
};
template <typename F>
Timing timeIt(int reps, F &&fn)
{
  fn();
  std::vector<double> us;
  us.reserve((size_t)reps);
  for (int i = 0; i < reps; i++)
  {
    const auto t0 = std::chrono::steady_clock::now();
    fn();
    const auto t1 = std::chrono::steady_clock::now();
    us.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
  }
  std::sort(us.begin(), us.end());
  return Timing{us.front(), us[us.size() / 2], reps};
}

}   // namespace

int main(int argc, char **argv)
{
#if !defined(__APPLE__)
  std::printf("vst3_save_bench: macOS only (the bundle loader is CoreFoundation).\n");
  return 1;
#else
  /* Unbuffered: a wrapper that dies inside bundleEntry takes a buffered
     stdout with it, and "no output at all" is the least useful failure report
     there is. */
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  bool inactive = false, handlerFirst = false;
  bool sound = false;
  int pump = 0;
  std::string leg;   // --leg: the edit legs (REPORTED)
  std::vector<std::pair<Vst::ParamID, Vst::ParamValue>> edits;
  struct Step
  {
    bool page;   // false: a window edit
    unsigned id;
    double value;
    std::string key;
  };
  std::vector<Step> steps;   // round 13: --window and --page, in order
  for (; argc >= 2 && std::strncmp(argv[1], "--", 2) == 0; argv++, argc--)
  {
    if (std::strcmp(argv[1], "--inactive") == 0) inactive = true;
    else if (std::strcmp(argv[1], "--handler-first") == 0) handlerFirst = true;
    else if (std::strcmp(argv[1], "--sound") == 0) sound = true;
    else if (std::strcmp(argv[1], "--leg") == 0 && argc >= 3)
    {
      leg = argv[2];
      argv++, argc--;
    }
    else if (std::strcmp(argv[1], "--edit") == 0 && argc >= 3)
    {
      unsigned id = 0;
      double v = 0;
      if (std::sscanf(argv[2], "%u=%lf", &id, &v) != 2)
      {
        std::printf("vst3_save_bench: --edit wants id=normalized, not %s\n", argv[2]);
        return 1;
      }
      edits.emplace_back((Vst::ParamID)id, v);
      argv++, argc--;
    }
    else if (std::strcmp(argv[1], "--window") == 0 && argc >= 3)
    {
      unsigned id = 0;
      double v = 0;
      if (std::sscanf(argv[2], "%u=%lf", &id, &v) != 2)
      {
        std::printf("vst3_save_bench: --window wants id=plain, not %s\n", argv[2]);
        return 1;
      }
      steps.push_back({false, id, v, ""});
      argv++, argc--;
    }
    else if (std::strcmp(argv[1], "--page") == 0 && argc >= 3)
    {
      unsigned id = 0;
      char key[128] = {};
      double v = 0;
      if (std::sscanf(argv[2], "%u=%127[^=]=%lf", &id, key, &v) != 3)
      {
        std::printf("vst3_save_bench: --page wants id=key=v, not %s\n", argv[2]);
        return 1;
      }
      steps.push_back({true, id, v, key});
      argv++, argc--;
    }
    else if (std::strcmp(argv[1], "--pump") == 0 && argc >= 3)
    {
      pump = std::atoi(argv[2]);
      argv++, argc--;
    }
    else
    {
      std::printf("vst3_save_bench: unknown flag %s\n", argv[1]);
      return 1;
    }
  }
  if (argc < 2)
  {
    std::printf("usage: vst3_save_bench --sound <bundle> <chunk>... | vst3_save_bench [--inactive] [--handler-first] [--pump <n>] [--leg <edit leg> --edit id=normalized ...] "
                "[--leg <window leg> --window id=plain | --page id=key=v ...] "
                "<path/to/horde.vst3> [state-chunk-file|-] [getState-out] [values-out]\n");
    return 1;
  }
  CFStringRef path = CFStringCreateWithCString(nullptr, argv[1], kCFStringEncodingUTF8);
  CFURLRef url = CFURLCreateWithFileSystemPath(nullptr, path, kCFURLPOSIXPathStyle, true);
  CFBundleRef bundle = CFBundleCreate(nullptr, url);
  CFRelease(url);
  CFRelease(path);
  if (!bundle)
  {
    std::printf("vst3_save_bench: CFBundleCreate failed for %s\n", argv[1]);
    return 1;
  }
  if (!CFBundleLoadExecutable(bundle))
  {
    std::printf("vst3_save_bench: CFBundleLoadExecutable failed\n");
    return 1;
  }
  auto sym = [&](const char *n) {
    CFStringRef s = CFStringCreateWithCString(nullptr, n, kCFStringEncodingUTF8);
    void *f = CFBundleGetFunctionPointerForName(bundle, s);
    CFRelease(s);
    return f;
  };
  auto *bundleEntry = (bool (*)(CFBundleRef))sym("bundleEntry");
  auto *getFactory = (IPluginFactory * (*)())sym("GetPluginFactory");
  if (!bundleEntry || !getFactory)
  {
    std::printf("vst3_save_bench: bundle is missing bundleEntry/GetPluginFactory\n");
    return 1;
  }
  if (!bundleEntry(bundle))
  {
    std::printf("vst3_save_bench: bundleEntry() refused\n");
    return 1;
  }
  IPluginFactory *factory = getFactory();
  if (!factory)
  {
    std::printf("vst3_save_bench: GetPluginFactory() returned null\n");
    return 1;
  }

  PClassInfo ci{};
  bool found = false;
  for (int32 i = 0, n = factory->countClasses(); i < n && !found; i++)
    if (factory->getClassInfo(i, &ci) == kResultOk &&
        std::strcmp(ci.category, kVstAudioEffectClass) == 0)
      found = true;
  if (!found)
  {
    std::printf("vst3_save_bench: no Audio Module Class in the factory\n");
    return 1;
  }
  std::printf("vst3_save_bench: class \"%s\" (%s)\n", ci.name, ci.category);

  if (sound)
  {
    // Each chunk loaded, played, saved while it sounds, and given to a second instance before it is activated (a project
    // opened) and to a third that already runs (a track duplicated): the same samples and the same save from all three.
    static HostApp app;
    int bad = argc < 3;
    for (int i = 2; i < argc; i++)
    {
      std::ifstream f(argv[i], std::ios::binary);
      std::stringstream ss;
      ss << f.rdbuf();
      Instance a, b, c;
      if (!a.make(factory, ci.cid, &app) || !b.make(factory, ci.cid, &app) || !c.make(factory, ci.cid, &app)) return 1;
      a.start();
      a.run(4);
      const bool took = a.load(ss.str());
      a.run(8);
      std::string saved;
      const std::vector<float> first = a.play(&saved);
      float peak = 0;
      for (const float x : first) peak = std::max(peak, x < 0 ? -x : x);
      b.load(saved);
      b.start();
      b.run(8);
      c.start();
      c.run(4);
      c.load(saved);
      c.run(8);
      const bool text = b.save() == saved && c.save() == saved;
      const bool reload = b.play() == first, duplicate = c.play() == first;
      const bool ok = took && peak > 0.003f && !saved.empty() && reload && duplicate && text;
      bad += !ok;
      const std::string path(argv[i]);
      std::printf("%s %s: %zu bytes saved while it sounds, peak %.3f; reloaded %s, duplicated %s, saved again %s\n", ok ? "ok " : "RED",
                  path.substr(path.rfind('/') + 1).c_str(), saved.size(), peak, reload ? "the same samples" : "DIFFERS",
                  duplicate ? "the same samples" : "DIFFERS", text ? "the same text" : "ANOTHER TEXT");
      a.end();
      b.end();
      c.end();
    }
    // A host that asks for the latency whenever it likes, inactive too, and restarts each time it is told it changed: it
    // comes to rest, on the true one, and a new sample rate (another latency) tells it again.
    {
      Instance a;
      Handler told;
      Vst::IEditController *controller = nullptr;
      if (!a.make(factory, ci.cid, &app) || a.comp->queryInterface(Vst::IEditController::iid, (void **)&controller) != kResultOk) return 1;
      controller->setComponentHandler(&told);
      uint32 inactive = 0, active = 0;
      for (const double rate : {44100.0, 96000.0})
      {
        const uint32 was = active;
        int restarts = -1;
        do
        {
          told.latency_asks = 0;
          inactive = a.proc->getLatencySamples();
          a.start(rate);
          active = a.proc->getLatencySamples();
          a.proc->setProcessing(false);
          a.comp->setActive(false);
        } while (++restarts < 10 && told.latency_asks);
        const bool ok = restarts < 10 && (active == was ? restarts == 0 : restarts > 0) && inactive == active;
        bad += !ok;
        std::printf("%s latency at %.0f: %u samples, %d restarts asked for; told %u while inactive\n", ok ? "ok " : "RED", rate, active, restarts, inactive);
      }
      controller->setComponentHandler(nullptr);
      controller->release();
      a.comp->setActive(true);
      a.end();
    }
    std::printf("vst3_save_bench --sound: %s\n", bad ? "RED" : "GREEN");
    return bad ? 1 : 0;
  }

  Vst::IComponent *comp = nullptr;
  if (factory->createInstance(ci.cid, Vst::IComponent::iid, (void **)&comp) != kResultOk || !comp)
  {
    std::printf("vst3_save_bench: createInstance(IComponent) failed\n");
    return 1;
  }
  static HostApp hostApp;
  if (comp->initialize(&hostApp) != kResultOk)
  {
    // Not fatal to the measurement, but never silent: a getState on a plugin
    // that refused to initialise is not the number this tool claims to print.
    std::printf("vst3_save_bench: NOTE — IComponent::initialize did not return kResultOk\n");
  }

  if (!leg.empty())
  {
    static const char *kLegs[] = {"edit-inactive", "edit-inactive-process0", "edit-active-process0",
                                  "edit-inactive-then-active", "edit-inactive-then-setstate",
                                  "edit-processing-unprocessed", "edit-processing-process0",
                                  "window-then-setstate", "window-inactive", "window-active-unprocessed"};
    bool knownLeg = false;
    for (const char *l : kLegs) knownLeg = knownLeg || leg == l;
    const bool windowLeg = leg.rfind("window-", 0) == 0;
    const bool chunkGiven = argc >= 3 && std::strcmp(argv[2], "-") != 0;
    const bool takesChunk = leg == "edit-inactive-then-setstate" || leg == "window-then-setstate";
    if (!knownLeg || (windowLeg ? steps.empty() || !edits.empty() : edits.empty() || !steps.empty()) || chunkGiven != takesChunk)
    {
      std::printf("vst3_save_bench: --leg %s: unknown, no --edit (an edit leg) or no --window/--page (a window leg), the "
                  "other kind given, or a chunk where the leg takes none (only edit-inactive-then-setstate and "
                  "window-then-setstate take one)\n", leg.c_str());
      return 1;
    }
    std::printf("vst3_save_bench: --leg %s\n", leg.c_str());
    Vst::IAudioProcessor *lap = nullptr;
    Vst::IEditController *lec = nullptr;
    comp->queryInterface(Vst::IAudioProcessor::iid, (void **)&lap);
    comp->queryInterface(Vst::IEditController::iid, (void **)&lec);
    if (!lap || !lec)
    {
      std::printf("vst3_save_bench: no IAudioProcessor or IEditController on the component\n");
      return 1;
    }
    Vst::ProcessSetup setup{};
    setup.processMode = Vst::kRealtime;
    setup.symbolicSampleSize = Vst::kSample32;
    setup.maxSamplesPerBlock = 512;
    setup.sampleRate = 44100.0;
    bool active = false, processing = false;
    auto activate = [&](Vst::IComponent *c, Vst::IAudioProcessor *a, const char *who) {
      const tresult sr = a->setupProcessing(setup);
      const tresult ac = c->setActive(true);
      std::printf("vst3_save_bench: %ssetupProcessing -> %s, setActive(true) -> %s\n", who, sr == kResultOk ? "ok" : "NOT ok",
                  ac == kResultOk ? "ok" : "NOT ok");
      return ac == kResultOk;
    };
    auto setNormalized = [&] {
      for (const auto &[id, v] : edits)
        std::printf("vst3_save_bench: setParamNormalized(%u, %.17g) -> %s\n", (unsigned)id, v,
                    lec->setParamNormalized(id, v) == kResultOk ? "kResultOk" : "NOT ok");
    };
    auto process0 = [&] {
      Changes changes;
      for (const auto &[id, v] : edits)
      {
        Queue q;
        q.id = id;
        q.value = v;
        changes.queues.push_back(q);
      }
      Vst::ProcessData data;
      data.processMode = Vst::kRealtime;
      data.symbolicSampleSize = Vst::kSample32;
      data.numSamples = 0;
      data.inputParameterChanges = &changes;
      const tresult r = lap->process(data);
      std::printf("vst3_save_bench: process(0 samples, %zu changes) -> %s\n", changes.queues.size(),
                  r == kResultOk ? "kResultOk" : r == kNotInitialized ? "kNotInitialized" : "NOT ok");
    };
    // Round 13: the window's and the page's edits on the wrapper's own CLAP instance (preview_test_newest_plugin).
    auto newestPlugin = [&]() -> const void * {
      auto *f = (const void *(*)())sym("preview_test_newest_plugin");
      return f ? f() : nullptr;
    };
    auto windowSteps = [&] {
#if defined(VST3_BENCH_BRIDGE)
      const auto *plugin = static_cast<const clap_plugin_t *>(newestPlugin());
      const auto *bridge = plugin ? static_cast<const preview_bridge_ext *>(plugin->get_extension(plugin, kPreviewBridgeExt)) : nullptr;
      int seq = 0;
      for (const Step &st : steps)
      {
        if (!st.page)
        {
          if (bridge && bridge->edit) bridge->edit(plugin, st.id, st.value);
          std::printf("vst3_save_bench: window edit(%u, %.17g) -> %s\n", st.id, st.value, bridge && bridge->edit ? "queued" : "NO BRIDGE");
          continue;
        }
        char json[256];
        std::snprintf(json, sizeof json, "{\"seq\":%d,\"type\":\"set\",\"values\":{\"%s\":%.17g}}", ++seq, st.key.c_str(), st.value);
        if (bridge && bridge->receive) bridge->receive(plugin, json);
        std::printf("vst3_save_bench: page receive(%s) -> %s\n", json, bridge && bridge->receive ? "queued" : "NO BRIDGE");
      }
#else
      for (const Step &st : steps) std::printf("vst3_save_bench: %s %u -> NO BRIDGE (built without the preview's headers)\n", st.page ? "page" : "window", st.id);
#endif
    };
    if (leg == "window-then-setstate")
    {
      windowSteps();
      std::ifstream f(argv[2], std::ios::binary);
      std::stringstream ss;
      ss << f.rdbuf();
      MemStream in;
      in.data = ss.str();
      const tresult r = comp->setState(&in);
      std::printf("vst3_save_bench: setState(%zu bytes) -> %s\n", in.data.size(), r == kResultOk ? "kResultOk" : "NOT ok");
    }
    else if (leg == "window-inactive")
    {
      const bool was = activate(comp, lap, "");
      std::printf("vst3_save_bench: setActive(false) -> %s\n", was && comp->setActive(false) == kResultOk ? "ok" : "NOT ok");
      windowSteps();
    }
    else if (leg == "window-active-unprocessed")
    {
      active = activate(comp, lap, "");
      const tresult pr = lap->setProcessing(true);
      processing = pr == kResultOk;
      std::printf("vst3_save_bench: setProcessing(true) -> %s\n", processing ? "kResultOk" : "NOT ok");
      windowSteps();
    }
    else if (leg == "edit-inactive") setNormalized();
    else if (leg == "edit-inactive-process0")
    {
      std::printf("vst3_save_bench: setupProcessing -> %s (no setActive)\n", lap->setupProcessing(setup) == kResultOk ? "ok" : "NOT ok");
      process0();
    }
    else if (leg == "edit-active-process0")
    {
      active = activate(comp, lap, "");
      process0();
    }
    else if (leg == "edit-inactive-then-active")
    {
      setNormalized();
      active = activate(comp, lap, "");
    }
    else if (leg == "edit-inactive-then-setstate")
    {
      setNormalized();
      std::ifstream f(argv[2], std::ios::binary);
      std::stringstream ss;
      ss << f.rdbuf();
      MemStream in;
      in.data = ss.str();
      const tresult r = comp->setState(&in);
      std::printf("vst3_save_bench: setState(%zu bytes) -> %s\n", in.data.size(), r == kResultOk ? "kResultOk" : "NOT ok");
    }
    else
    {
      active = activate(comp, lap, "");
      const tresult pr = lap->setProcessing(true);
      processing = pr == kResultOk;
      std::printf("vst3_save_bench: setProcessing(true) -> %s\n", processing ? "kResultOk" : "NOT ok");
      if (leg == "edit-processing-unprocessed") setNormalized();
      else process0();
    }
    MemStream saved;
    const tresult gr = comp->getState(&saved);
    std::printf("vst3_save_bench: getState -> %s, %zu bytes\n", gr == kResultOk ? "kResultOk" : "NOT ok", saved.data.size());
    if (argc >= 4)
      if (std::FILE *f = std::fopen(argv[3], "wb"))
      {
        std::fwrite(saved.data.data(), 1, saved.data.size(), f);
        std::fclose(f);
      }
    std::vector<double> shows;
    for (const auto &e : edits) shows.push_back(lec->getParamNormalized(e.first));
    // The reopened document: a second instance, active, its handler set, given the save.
    Vst::IComponent *re = nullptr;
    Vst::IAudioProcessor *rap = nullptr;
    Vst::IEditController *rec = nullptr;
    if (factory->createInstance(ci.cid, Vst::IComponent::iid, (void **)&re) != kResultOk || !re ||
        re->initialize(&hostApp) != kResultOk || re->queryInterface(Vst::IAudioProcessor::iid, (void **)&rap) != kResultOk ||
        !rap || re->queryInterface(Vst::IEditController::iid, (void **)&rec) != kResultOk || !rec)
    {
      std::printf("vst3_save_bench: reopen: no second instance\n");
      return 1;
    }
    const bool reActive = activate(re, rap, "reopen: ");
    static Handler reHandler;
    rec->setComponentHandler(&reHandler);
    saved.pos = 0;
    std::printf("vst3_save_bench: reopen: setState(%zu bytes) -> %s\n", saved.data.size(),
                re->setState(&saved) == kResultOk ? "kResultOk" : "NOT ok");
    for (size_t i = 0; i < edits.size(); i++)
      std::printf("vst3_save_bench: edit %u set %.17g shows %.17g reopen %.17g\n", (unsigned)edits[i].first, edits[i].second,
                  shows[i], rec->getParamNormalized(edits[i].first));
#if defined(VST3_BENCH_BRIDGE)
    if (!steps.empty())
    {
      // The reopened instance is the newest one: its own params, in plain units.
      const auto *rp = static_cast<const clap_plugin_t *>(newestPlugin());
      const auto *params = rp ? static_cast<const clap_plugin_params_t *>(rp->get_extension(rp, CLAP_EXT_PARAMS)) : nullptr;
      for (const Step &st : steps)
      {
        double v = 0;
        const bool got = params && params->get_value(rp, st.id, &v);
        std::printf("vst3_save_bench: %s %u set %.17g reopen %s%.17g\n", st.page ? "page" : "window", st.id, st.value, got ? "" : "UNREAD ", v);
      }
    }
#endif
    if (reActive) re->setActive(false);
    rap->release();
    rec->release();
    re->terminate();
    re->release();
    if (processing) lap->setProcessing(false);
    if (active) comp->setActive(false);
    lap->release();
    lec->release();
    comp->terminate();
    comp->release();
    return 0;
  }

  /* ACTIVATE BEFORE LOADING. B204's CLAP control (save_bench, deleted) showed
     that a chunk loaded into an init-but-never-activated instance loses the
     engine block's values, and only that arm does — activated, the round trip
     is byte-identical. A host never presents the inactive rig, so measuring on it
     would be measuring the bench. setupProcessing first, because setActive on
     a processor that was never configured is not a supported order. That is
     the default for the timing. --inactive is for the restore ORDER, not the
     timing: a VST3 host may set a chunk between initialize and setActive, and
     the preview shell's state_load asks the host to rescan in either state
     (ADR-418 r6), so both orders reach the wrapper's param_rescan. */
  Vst::IAudioProcessor *ap = nullptr;
  if (inactive)
  {
    std::printf("vst3_save_bench: --inactive: no setupProcessing, no setActive\n");
  }
  else if (comp->queryInterface(Vst::IAudioProcessor::iid, (void **)&ap) == kResultOk && ap)
  {
    Vst::ProcessSetup setup{};
    setup.processMode = Vst::kRealtime;
    setup.symbolicSampleSize = Vst::kSample32;
    setup.maxSamplesPerBlock = 512;
    setup.sampleRate = 44100.0;
    const tresult sr = ap->setupProcessing(setup);
    const tresult ac = comp->setActive(true);
    std::printf("vst3_save_bench: setupProcessing -> %s, setActive(true) -> %s\n",
                sr == kResultOk ? "ok" : "NOT ok", ac == kResultOk ? "ok" : "NOT ok");
    for (int i = 0; i < pump; i++) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, false);
    if (pump > 0) std::printf("vst3_save_bench: --pump: CFRunLoop run %d x 20 ms after setActive\n", pump);
  }
  else
  {
    std::printf("vst3_save_bench: NOTE — no IAudioProcessor; measuring an INACTIVE instance\n");
  }

  Vst::IEditController *ec = nullptr;
  if (comp->queryInterface(Vst::IEditController::iid, (void **)&ec) != kResultOk || !ec)
  {
    ec = nullptr;
    std::printf("vst3_save_bench: NOTE — no IEditController on the component; no values read\n");
  }
  static Handler handler;
  if (ec && handlerFirst)
  {
    ec->setComponentHandler(&handler);
    std::printf("vst3_save_bench: --handler-first: setComponentHandler before setState\n");
  }

  if (argc >= 3 && std::strcmp(argv[2], "-") != 0)
  {
    std::ifstream f(argv[2], std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    MemStream in;
    in.data = ss.str();
    in.pos = 0;
    const tresult r = comp->setState(&in);
    std::printf("vst3_save_bench: setState(%zu bytes) -> %s\n", in.data.size(),
                r == kResultOk ? "kResultOk" : "NOT ok");
  }

  if (ec)
  {
    if (!handlerFirst) ec->setComponentHandler(&handler);
    std::string lines;
    const int32 n = ec->getParameterCount();
    for (int32 i = 0; i < n; i++)
    {
      Vst::ParameterInfo pi{};
      ec->getParameterInfo(i, pi);
      char buf[64];
      std::snprintf(buf, sizeof buf, "%u=%.17g\n", (unsigned)pi.id, ec->getParamNormalized(pi.id));
      lines += buf;
    }
    uint64_t h = 1469598103934665603ull;   // FNV-1a 64: a fixed, dependency-free digest of the lines
    for (const unsigned char c : lines) h = (h ^ c) * 1099511628211ull;
    std::printf("vst3_save_bench: values %d digest %016llx restarts %d\n", (int)n, (unsigned long long)h,
                handler.restarts);
    if (argc >= 5)
      if (std::FILE *f = std::fopen(argv[4], "wb"))
      {
        std::fwrite(lines.data(), 1, lines.size(), f);
        std::fclose(f);
      }
  }

  MemStream probe;
  const tresult r = comp->getState(&probe);
  std::printf("vst3_save_bench: getState -> %s, %zu bytes\n",
              r == kResultOk ? "kResultOk" : "NOT ok", probe.data.size());
  /* Optional third argument: write what getState produced. A setState/getState
     pair whose byte counts differ is either an expected difference (keys that
     exist only once a stream has drawn) or a state-loss bug, and the only way
     to tell them apart is to diff the two — so the bytes are dumpable rather
     than summarised into a count nobody can check. */
  if (argc >= 4)
    if (std::FILE *f = std::fopen(argv[3], "wb"))
    {
      std::fwrite(probe.data.data(), 1, probe.data.size(), f);
      std::fclose(f);
      std::printf("vst3_save_bench: getState bytes written to %s\n", argv[3]);
    }

  const Timing t = timeIt(400, [&] {
    MemStream s;
    comp->getState(&s);
  });
  std::printf("  %-52s min %9.2f us   median %9.2f us   (n=%d)\n",
              "IComponent::getState (VST3 wrapper -> clap state.save)", t.minUs, t.medUs, t.reps);

  // Only what was activated is deactivated: setActive(false) on a component never
  // activated would hand the plug-in a deactivate CLAP does not allow.
  if (ap)
  {
    comp->setActive(false);
    ap->release();
  }
  if (ec) ec->release();
  comp->terminate();
  comp->release();
  return 0;
#endif
}
