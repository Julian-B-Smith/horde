// A slot that keeps its module's own whole patch (tools/rack/patch_host.h), through two built plug-ins: one that hosts the
// module and one that doesn't. Built on demand (preview-patch-probe), and run by hand after a change to a save, a load or
// the rack.
//   patch_probe <clap that hosts it> <clap that doesn't> <module's name> <module's key>
#define main short_probe_main
#include "short_probe.cpp"
#undef main

#include "sound_document.h"

namespace {
using preview::sound::Json;

Audio heard(Host& h) {   // from a fresh activation
  h.deactivate();
  h.activate();
  return play(h, kChord, kBlock);
}
void silence(Host& h, double seconds) {
  std::vector<float> l(kBlock), r(kBlock);
  for (int b = 0; b < int(seconds * kRate / kBlock) + 1; ++b) {
    Events none;
    h.process(none, l.data(), r.data(), kBlock);
  }
}
// The slot's record in a saved document, as text; "" for none.
std::string slot_text(const std::string& document, const std::string& module) {
  Json doc;
  std::string error;
  if (!preview::sound::parse(document, doc, error, true)) return "";
  Json* rack = doc.find("rack");
  if (!rack) return "";
  for (Json& slot : rack->items)
    if (Json* m = slot.find("module"); m && m->text == module) return preview::sound::text_of(slot);
  return "";
}
double top(const Audio& a) {
  double p = 0;
  for (float x : a.l) p = std::max(p, double(std::fabs(x)));
  return p;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc != 5) return 2;
  const std::string name = argv[3], module = argv[4];
  audio_thread = pthread_self();
  malloc_logger = count_malloc;
  say("hook", hook_works(), "the allocation hook", "");
  if (!open_factory(argv[1])) return 2;
  std::string made;
  Audio want;
  {
    Host h;
    const auto set = [&](const char* label, double v) {
      const clap_id id = h.id((name + " " + label).c_str());
      say("row", id != CLAP_INVALID_ID, name + " " + label, "a host parameter");
      Events e;
      std::vector<float> l(kBlock), r(kBlock);
      if (id != CLAP_INVALID_ID) e.param(id, v);
      h.process(e, l.data(), r.data(), kBlock);
    };
    h.activate();
    allocations = 0;
    Events note;
    std::vector<float> l(kBlock), r(kBlock);
    note.note(true, 0, 60);
    h.process(note, l.data(), r.data(), kBlock);
    set("on", 1);
    silence(h, 0.2);
    set("patch", 24);
    silence(h, 0.2);
    set("X", 0.3), set("Y", 0.6), set("dry/wet", 0.8), set("width", 0.7), set("time", 0.4), set("tune", 0.55), set("sync", 1);
    silence(h, 0.2);
    say("alloc", allocations == 0, "a patch picked and every control moved under a held note", fmt("%ld allocator calls on the audio thread", long(allocations)));
    made = h.save();
    want = heard(h);
  }
  const std::string slot = slot_text(made, module);
  say("saved", slot.find("\"chunk\"") != std::string::npos, "the document holds the slot's patch", fmt("%d bytes of %d", int(slot.size()), int(made.size())));
  {
    Host h;
    const bool took = h.load(made);
    const Audio got = heard(h);
    say("again", took && got.l == want.l && got.r == want.r && top(want) > 0.001, "loaded in a fresh plug-in", "bit for bit the saved sound");
    say("again", h.save() == made, "and saved again", "byte for byte the same document");
  }
  std::string back;
  if (!open_factory(argv[2])) return 2;
  {
    Host h;
    const bool took = h.load(made);
    const Audio got = heard(h);
    say("absent", took && top(got) > 0.001, "a build without the module loads it and plays", fmt("peak %.3f", top(got)));
    silence(h, 0.1);
    std::string frames;
    for (int i = 0; i < 4; ++i) {   // a page's first frames
      if (const char* f = h.bridge->frame(h.plugin)) frames += f;
      silence(h, 0.05);
    }
    say("absent", frames.find("fx[" + module + "]: this build hosts no such module") != std::string::npos, "and tells the page which effect is missing", "the load's notes");
    back = h.save();
    say("absent", !slot.empty() && slot_text(back, module) == slot, "and saves its slot back", "unchanged");
  }
  if (!open_factory(argv[1])) return 2;
  {
    Host h;
    h.load(back);
    const Audio got = heard(h);
    say("return", got.l == want.l && got.r == want.r, "that save, opened where the module is", "bit for bit the first sound");
  }
  std::printf("%s\n", failures ? "RED" : "GREEN");
  return failures ? 1 : 0;
}
