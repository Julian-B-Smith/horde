// The saved sound through the built plug-in (sound_document.h, ADR-418): what sound_document_check can't see, because it
// has no engine. Built on demand (preview-sound-probe), and run by hand after a change to a save, a load or a build.
//   sound_probe <clap> [<bank-velocity.clap> <bank-routes.clap> <bank-glide.clap> <drop-unknown-fx.clap>]
//   sound_probe --save <clap> <preset>|<saved file> <file>    that preset, or that sound, with edits a user makes, as a host saves it
//   sound_probe --same <clap> <file> <file> <most db>         two saved states play alike, to within that
// The must-fail builds are named in that order; each has to miss its own row.
#define main short_probe_main
#include "short_probe.cpp"
#undef main

#include "sound_document.h"

namespace {
using preview::sound::Json;

std::string document(Host& h, std::string* note = nullptr) {
  const char* said = "";
  const std::string text = h.bridge->sound(h.plugin, &said);
  if (note) *note = said;
  return text;
}
Audio heard(Host& h, const Phrase& p = kChord) {   // from a fresh activation, which every render here starts from
  h.deactivate();
  h.activate();
  return play(h, p, kBlock);
}
void silence(Host& h, double seconds) {
  std::vector<float> l(kBlock), r(kBlock);
  for (int b = 0; b < int(seconds * kRate / kBlock) + 1; ++b) {
    Events none;
    h.process(none, l.data(), r.data(), kBlock);
  }
}
void page(Host& h, const std::string& body) {
  static int seq = 0;
  h.bridge->receive(h.plugin, ("{\"seq\":" + std::to_string(++seq) + "," + body + "}").c_str());
  silence(h, 0);
  (void)h.bridge->frame(h.plugin);
}
double difference_db(const Audio& a, const Audio& b) {   // the RMS of the difference, against a's
  double d = 0, all = 0;
  for (std::size_t i = 0; i < std::min(a.l.size(), b.l.size()); ++i) d += std::pow(double(a.l[i]) - b.l[i], 2) + std::pow(double(a.r[i]) - b.r[i], 2), all += std::pow(double(a.l[i]), 2) + std::pow(double(a.r[i]), 2);
  return d == 0 ? -999 : 10 * std::log10(d / std::max(all, 1e-30));
}

// What a user does to a sound: rows, voices, the glide, an effect, the morph, its corners, modes, waypoints and locks.
void work_on(Host& h, bool morph) {
  Events e;
  e.param(h.id("osc1.level"), 0.61);
  e.param(h.id("osc1.detune"), 0.37);
  e.param(h.id("env1.release"), 0.42);
  e.param(h.id("voice.polyphony"), 4);
  for (const auto& [name, text] : {std::pair("glide.law", "spring"), std::pair("glide.spring", "5"), std::pair("glide.from", "always")}) {
    double v = 0;
    if (h.id(name) != CLAP_INVALID_ID && h.params->text_to_value(h.plugin, h.id(name), text, &v)) e.param(h.id(name), v);
  }
  // The first effect's switch and its first key, whichever module it is: the rack's own block of ids comes after the morph's.
  clap_param_info_t info{};
  int taken = 0;
  for (std::uint32_t i = 0; i < h.params->count(h.plugin); ++i)
    if (h.params->get_info(h.plugin, i, &info) && info.id > 0xA00002 && info.id != 0xB00001 && info.id < 0xA80000 && taken < 3) e.param(info.id, ++taken == 1 ? 1 : info.min_value + 0.8 * (info.max_value - info.min_value));
  std::vector<float> l(kBlock), r(kBlock);
  h.process(e, l.data(), r.data(), kBlock);
  if (!morph) return;
  page(h, "\"type\":\"corner\",\"index\":1,\"values\":{\"osc1.level\":0.2,\"osc1.detune\":0.9}");
  page(h, "\"type\":\"corner\",\"index\":3,\"values\":{\"env1.release\":0.8}");
  page(h, "\"type\":\"modes\",\"modes\":{\"osc1.detune\":\"quantum\"},\"counts\":{\"osc1.level\":2}");
  page(h, "\"type\":\"waypoints\",\"key\":\"osc1.level\",\"points\":[{\"x\":0.2,\"y\":0.3,\"v\":0.4},{\"x\":0.6,\"y\":0.5,\"v\":0.7}]");
  page(h, "\"type\":\"lock\",\"key\":\"osc1.detune\",\"offsets\":[0.1,-0.2,0.3]");
  page(h, "\"type\":\"morph\",\"settings\":{\"morph.on\":1,\"morph.temperature\":0.31,\"morph.seed\":0.5}");
  page(h, "\"type\":\"position\",\"x\":0.35,\"y\":0.62");
}

// Loaded over `running` while it plays, then the chord: the same schedule for every caller, so the same samples.
Audio over(int running, const std::string& text) {
  Host h;
  Patch p;
  p.preset = running;
  if (!put(h, p)) return {};
  h.activate();
  (void)play(h, kNote, kBlock);
  silence(h, 6);   // its tail and its effects' are over
  if (!h.load(text)) return {};
  h.main_thread();
  silence(h, 1);
  return play(h, kChord, kBlock);
}
// A sound with a spring glide and routes from both envelopes at unlike velocities, all of it unlike any bank entry's.
std::string routed(const std::string& from) {
  Json doc;
  std::string error;
  if (!preview::sound::parse(from, doc, error, true)) return "";
  const auto set = [](Json& in, const char* key, const char* json) {
    Json v;
    std::string why;
    preview::sound::parse(json, v, why);
    if (Json* at = in.find(key)) *at = v;
    else in.members.emplace_back(key, v);
  };
  set(*doc.find("patch"), "glide.law", "\"spring\"");
  set(*doc.find("patch"), "glide.spring", "2.5");
  set(*doc.find("patch"), "glide.from", "\"always\"");
  set(*doc.find("patch"), "glide.chord", "\"from each other\"");
  set(doc, "preset", "\"a sound of the user's own\"");   // no menu entry: it stays over the one that runs
  // Dry: an effect that was on already rings on through a load, and one with a movement of its own is then elsewhere in it.
  for (Json& slot : doc.find("rack")->items)
    for (Json& c : slot.find("corners")->items) set(c, "on", "false");
  for (Json& c : doc.find("corners")->items) {
    set(*c.find("params"), "env2.velocity", "0.9");
    set(*c.find("params"), "env3.velocity", "0.35");
    set(c, "routes", "[{\"source\":\"env2\",\"target\":\"osc1.detune\",\"depth\":0.3},{\"source\":\"env3\",\"target\":\"osc1.level\",\"depth\":-0.4}]");
  }
  return preview::sound::text_of(doc);
}
// Test 1, 7 and 9: no two share both velocity rows, their routes and their glide.
Audio over_three(const char* path, const std::string& text, bool& same_bytes) {
  if (!open_factory(path)) return {};
  const Audio a = over(0, text), b = over(6, text), c = over(8, text);
  same_bytes = !a.l.empty() && same(a, b) && same(a, c);
  return a;
}
std::string slurp(const char* path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream all;
  all << f.rdbuf();
  return all.str();
}
}  // namespace

int main(int argc, char** argv) {
  const std::string mode = argc > 1 ? argv[1] : "";
  if (argc == 5 && mode == "--save") {
    if (!open_factory(argv[2])) return 2;
    Host h;
    if (!put(h, patch_of(h, argv[3]))) return 2;
    h.activate();
    work_on(h, true);
    std::ofstream(argv[4], std::ios::binary) << h.save();
    return 0;
  }
  if (argc == 6 && mode == "--same") {
    if (!open_factory(argv[2])) return 2;
    Host a, b;
    const bool loaded = a.load(slurp(argv[3])) && b.load(slurp(argv[4]));
    const Audio x = heard(a), y = heard(b);
    const double d = difference_db(x, y);
    say("same", loaded && peak_of(x) > 0.001 && d <= std::atof(argv[5]), argv[3], fmt("against %s: %.1f dB", argv[4], d));
    return failures ? 1 : 0;
  }
  if ((argc != 2 && argc != 6) || !open_factory(argv[1])) { std::fprintf(stderr, "usage: sound_probe <clap> [<4 must-fail builds>]\n"); return 2; }
  audio_thread = pthread_self();
  int size = 0;
  { Host h; size = bank_size(h); }

  // Every preset: its document holds the whole of it, loads as the same document and plays the same samples.
  std::string first, notes, moved, unlike;
  std::size_t largest = 0;
  for (int i = 0; i < size; ++i) {
    Host a, b;
    Patch p;
    p.preset = i;
    std::string note;
    if (!put(a, p)) { unlike += " " + std::to_string(i); continue; }
    const std::string text = document(a, &note);
    if (i == 0) first = text;
    largest = std::max(largest, text.size());
    if (!note.empty()) notes += " " + std::to_string(i) + " (" + note + ")";
    if (!b.load(text) || document(b) != text) moved += " " + std::to_string(i);
    const Audio x = heard(a), y = heard(b);
    if (!same(x, y) || peak_of(x) < 0.0005) unlike += " " + std::to_string(i);
  }
  say("presets", notes.empty(), "nothing a save would lose", notes.empty() ? fmt("%d presets, the largest document %zu bytes", size, largest) : notes);
  say("presets", moved.empty(), "loaded and saved again: the same text", moved);
  say("presets", unlike.empty(), "loaded: the same samples", unlike);

  for (bool morph : {false, true})
    for (int preset : {0, 7, 24, size - 1}) {
      const std::string what = std::string("preset ") + std::to_string(preset) + (morph ? ", worked on, morphing" : ", worked on");
      Host a;
      Patch p;
      p.preset = preset;
      put(a, p);
      const Audio before = heard(a);
      work_on(a, morph);
      std::string note;
      const std::string text = document(a, &note), saved = a.save();
      Host b, c;
      const bool loads = b.load(text) && c.load(document(b));
      const std::string again = document(c);
      const Audio x = heard(a), y = heard(b), z = heard(c);
      say("work", note.empty(), what, note.empty() ? "nothing lost" : note);
      say("work", loads && again == text, what, "reloaded and duplicated: the same text");
      say("work", same(x, y) && same(x, z) && peak_of(x) > 0.0005, what, fmt("the same samples, reloaded and duplicated (first difference %ld), peak %.3f", first_difference(x, y), peak_of(x)));
      say("work", !same(x, before), what, "control: the work is heard");
      say("work", saved == text || saved[0] != '{', what, saved[0] == '{' ? "the host gets that text" : "this build gives a host the older text");
    }

  // A change of preset still on its way: the save is that preset's document.
  for (int to : {5, size - 1}) {
    Host a, b;
    Patch p;
    p.preset = 0;
    put(a, p);
    a.activate();
    silence(a, 0.05);
    callback_requested = false;
    clap_event_param_value_t e{};
    e.header = {sizeof e, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0};
    e.param_id = a.id("Preset"), e.note_id = -1, e.port_index = -1, e.channel = -1, e.key = -1, e.value = to;
    const clap_event_header_t* one = &e.header;
    const clap_input_events_t in{&one, [](const clap_input_events_t*) { return 1u; }, [](const clap_input_events_t* q, std::uint32_t) { return *static_cast<const clap_event_header_t* const*>(q->ctx); }};
    const clap_output_events_t out{nullptr, [](const clap_output_events_t*, const clap_event_header_t*) { return true; }};
    a.params->flush(a.plugin, &in, &out);
    const std::string during = document(a);   // before the main thread hears of it
    p.preset = to;
    put(b, p);
    say("due", during == document(b), fmt("preset %d asked for, not built", to), "the save is that preset's");
  }

  // What this build has no place for goes back into the save.
  {
    const auto made_up = [](std::string text) {
      Json doc, extra;
      std::string error;
      preview::sound::parse(text, doc, error, true);
      preview::sound::parse("{\"module\":\"made-up\",\"version\":\"v9\",\"origin\":\"-\",\"slot\":7,\"corners\":[{\"on\":true,\"keys\":{\"shape.bend\":[3.5,0.25]},\"chunk\":\"xyz\"},{\"on\":false,\"keys\":{}},{\"on\":true,\"keys\":{}},{\"on\":false,\"keys\":{}}],\"device\":{\"quality\":[2,1]}}", extra, error);
      auto& rack = doc.find("rack")->items;
      if (!rack.empty()) {
        Json key;
        preview::sound::parse("[12,0.5]", key, error);
        rack[0].find("corners")->items[0].find("keys")->members.emplace_back("made.up", key);
      }
      rack.insert(rack.begin(), extra);
      preview::sound::parse("{\"name\":\"Glass Choir\",\"id\":\"sha:123\",\"recipe\":{\"kind\":\"later\"}}", extra, error);
      *doc.find("corners")->items[1].find("tables")->find("osc1.table") = extra;
      preview::sound::parse("[1,2]", extra, error);
      doc.members.emplace_back("later", extra);
      return preview::sound::text_of(doc);
    };
    const auto kept = [&](std::string& what) {
      Host h;
      if (!h.load(made_up(first))) { what = "refused"; return false; }
      heard(h);
      const std::string text = document(h);
      bool all = true;
      for (const char* part : {"\"made-up\"", "\"shape.bend\": [3.5, 0.25]", "\"xyz\"", "\"quality\": [2, 1]", "\"made.up\": [12, 0.5]", "\"Glass Choir\"", "\"later\""})
        if (text.find(part) == std::string::npos) all = false, what += std::string(" ") + part;
      Patch p;
      p.preset = 3;
      put(h, p);
      if (document(h).find("made-up") != std::string::npos) all = false, what += " (still there after another preset)";
      return all;
    };
    std::string what;
    const bool all = kept(what);
    say("kept", all, "a made-up effect, key, table and member, loaded and saved", all ? "all there, and gone once another preset is loaded" : "missing:" + what);
    if (argc == 6) {
      open_factory(argv[5]);
      what.clear();
      say("kept", !kept(what), "control: a save that forgets the effects it lacks", "missing:" + what);
      open_factory(argv[1]);
    }
  }

  // A damaged or foreign text: refused, and the sound stays.
  {
    Host h;
    Patch p;
    p.preset = 12;
    put(h, p);
    const std::string held = document(h);
    int taken = 0;
    std::string nan = first;
    nan.replace(nan.find("\"morph.x\": ") + 11, 1, "1e999");
    for (const std::string& bad : {first.substr(0, first.size() / 2), std::string("{}"), std::string("{\"format\":\"another\"}"), std::string("nonsense"), std::string(), nan, first + "x"}) taken += h.load(bad);
    say("refused", taken == 0 && document(h) == held, "cut short, foreign, empty, not finite, more after its end", fmt("%d of 7 taken; the sound is untouched", taken));
  }

  // The text every build up to 14 wrote.
  {
    Host a, b;
    Patch p;
    p.preset = 21;
    put(a, p);
    double at = 0;
    const int level = int(a.id("osc1.level"));
    a.params->get_value(a.plugin, a.id("osc1.level"), &at);
    Events e;
    e.param(clap_id(level), 0.33);
    a.activate();
    std::vector<float> l(kBlock), r(kBlock);
    a.process(e, l.data(), r.data(), kBlock);
    const bool loads = b.load(fmt("horde-engine-preview 2\npreset %d\n%d 0.33\n", 21 - 10, level));
    say("old text", loads && document(a) == document(b) && same(heard(a), heard(b)), "a build before the document", loads ? "restored: the same sound as that preset with that edit" : "refused");
  }

  // One document over three running presets whose own rows, routes and glide all differ.
  {
    const std::string text = routed(first);
    bool alike = false, twin = false;
    const Audio a = over_three(argv[1], text, alike);
    say("over", alike && peak_of(a) > 0.001, "a sound with both routes and a spring, over three running presets", "the same samples");
    say("over", !same(a, over(0, first)), "control", "without those routes and that glide it reads as different");
    for (int k = 2; k < 5 && argc == 6; ++k) {
      (void)over_three(argv[k], text, twin);
      say("over", !twin, "control: that part read from the bank entry", argv[k]);
    }
  }
  std::printf(failures ? "sound probe: RED, %d failed\n" : "sound probe: GREEN\n", failures);
  return failures ? 1 : 0;
}
