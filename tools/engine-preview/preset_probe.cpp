// The user's presets and the undo history through the built plug-in (preset_session.h), which sound_document_check can only
// hold to a stand-in. Everything goes in as the page sends it and is read back as the page reads it.
//   preset_probe <clap> <scratch folder>      the folder becomes HOME: nothing touches the user's own presets
#define SOUND_PROBE_MAIN sound_probe_main
#include "sound_probe.cpp"

#include <filesystem>

#include "utf8.h"

namespace {
int g_seq = 0;
std::string g_said;   // every frame's text since clear()
void send(Host& h, const std::string& body) { h.bridge->receive(h.plugin, ("{\"seq\":" + std::to_string(++g_seq) + "," + body + "}").c_str()); }
void run(Host& h, int frames = 2) {
  for (int i = 0; i < frames; ++i) {
    if (h.active) silence(h, 0);
    g_said += h.bridge->frame(h.plugin);
    callback_requested = false, h.plugin->on_main_thread(h.plugin);   // the request is one flag for every instance here
  }
}
std::string ask(Host& h, const std::string& body, int frames = 4) {
  g_said.clear();
  send(h, body);
  run(h, frames);
  return g_said;
}
bool has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }
// The saved text without its name, which a preset gives a sound and nothing plays.
std::string sound_of(Host& h) {
  Json j;
  std::string error;
  const std::string text = document(h);
  if (!preview::sound::parse(text, j, error, true)) return "unreadable: " + error;
  std::erase_if(j.members, [](const auto& m) { return m.first == "name"; });
  return preview::sound::text_of(j);
}
void row(const char* what, bool ok, const std::string& figures = "") { say("presets", ok, what, ok ? "" : figures.substr(0, 700)); }
std::string first_change(const std::string& a, const std::string& b) {
  const std::size_t n = std::min(a.size(), b.size());
  std::size_t i = 0;
  while (i < n && a[i] == b[i]) ++i;
  const std::size_t from = i > 60 ? i - 60 : 0;
  return a.substr(from, 160) + "  <->  " + b.substr(from, 160);
}
const char* kLoad = "\"type\":\"library\",\"op\":\"load\",\"name\":\"Everything\"";
}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) { std::fprintf(stderr, "usage: preset_probe <clap> <scratch folder>\n"); return 2; }
  const std::filesystem::path home = std::filesystem::absolute(argv[2]) / ("home-" + std::to_string(getpid()));
  std::filesystem::create_directories(home);
  setenv("HOME", home.c_str(), 1);
  if (!open_factory(argv[1])) return 2;

  std::string saved;
  Audio first;
  {
    Host h;
    everything(h);
    row("nothing is said before the page asks", !has(ask(h, "\"type\":\"want\",\"osc\":[1]"), "\"library\""));
    row("the list, empty", has(ask(h, "\"type\":\"library\",\"op\":\"list\""), "\"presets\":[]"), g_said);
    saved = sound_of(h);
    row("save as", has(ask(h, "\"type\":\"library\",\"op\":\"saveAs\",\"name\":\"Everything\""), "\"ok\":true"), g_said);
    row("a save changes nothing", sound_of(h) == saved, first_change(saved, sound_of(h)));
    first = heard(h);
  }
  {
    Host h, other;   // two instances on one folder, one playing, one not yet activated
    Patch p;
    p.preset = 4;
    put(h, p), put(other, p);
    h.activate();
    (void)ask(h, "\"type\":\"library\",\"op\":\"list\""), (void)ask(other, "\"type\":\"library\",\"op\":\"list\"");
    row("the second instance lists it", has(ask(other, "\"type\":\"library\",\"op\":\"list\""), "\"name\":\"Everything\""), g_said);
    const std::string before = sound_of(h), before_other = sound_of(other);
    row("load", has(ask(h, kLoad), "\"ok\":true"), g_said);
    row("a loaded preset is the saved sound, value for value", sound_of(h) == saved, first_change(saved, sound_of(h)));
    row("the page is told every value", has(g_said, "\"params\":{\"osc1") || has(g_said, "\"params\""), g_said);
    const Audio again = heard(h);
    row("and plays the same samples", again.l == first.l && again.r == first.r, fmt("%.1f dB apart", difference_db(first, again)));
    row("undo of a load", has(ask(h, "\"type\":\"undo\""), "\"ok\":true") && sound_of(h) == before, g_said + first_change(before, sound_of(h)));
    row("redo of a load", has(ask(h, "\"type\":\"redo\""), "\"ok\":true") && sound_of(h) == saved, first_change(saved, sound_of(h)));
    row("load while inactive", has(ask(other, kLoad), "\"ok\":true") && sound_of(other) == saved, g_said + first_change(saved, sound_of(other)));
    row("undo while inactive", has(ask(other, "\"type\":\"undo\""), "\"ok\":true") && sound_of(other) == before_other, first_change(before_other, sound_of(other)));

    // One of each kind of edit: undone exactly, redone exactly.
    struct Kind { const char *what, *body; };
    for (const Kind& k : {Kind{"a control", "\"type\":\"set\",\"values\":{\"osc1.mute\":1}"},
                          Kind{"a corner", "\"type\":\"corner\",\"index\":2,\"values\":{\"filter1.cutoff\":0.11}"},
                          Kind{"a corner's table", "\"type\":\"corner\",\"index\":1,\"values\":{\"osc1.table\":0.142857142857142857}"},
                          Kind{"an effect's control", "\"type\":\"set\",\"values\":{\"fx/4/mix\":0.77}"},
                          Kind{"an effect's switch", "\"type\":\"set\",\"values\":{\"fx/2.on\":0}"},
                          Kind{"an effect of the output", "\"type\":\"set\",\"values\":{\"fx/1/fxfilter.cutoff\":0.22,\"fx/5/drive.amount\":0.5}"},
                          Kind{"a new route", "\"type\":\"route\",\"op\":\"set\",\"source\":\"lfo4\",\"target\":\"osc2.pan\",\"depth\":0.4"},
                          Kind{"a route's depth", "\"type\":\"route\",\"op\":\"set\",\"source\":\"env2\",\"target\":\"osc1.tablePos\",\"depth\":0.05"},
                          Kind{"a removed route", "\"type\":\"route\",\"op\":\"remove\",\"source\":\"lfo2\",\"target\":\"osc3.tablePos\""},
                          Kind{"an LFO's shape", "\"type\":\"shape\",\"lfo\":2,\"points\":[{\"t\":0,\"y\":0.1},{\"t\":0.4,\"y\":0.9},{\"t\":1,\"y\":0.1}]"},
                          Kind{"an LFO's rate", "\"type\":\"set\",\"values\":{\"lfo1.rate\":0.12}"},
                          Kind{"a macro", "\"type\":\"set\",\"values\":{\"macro3\":0.9}"},
                          Kind{"a glide setting", "\"type\":\"set\",\"values\":{\"glide.time\":0.66}"},
                          Kind{"the morph's settings", "\"type\":\"morph\",\"settings\":{\"morph.temperature\":0.9}"},
                          Kind{"the morph switched off", "\"type\":\"morph\",\"settings\":{\"morph.on\":0}"},
                          Kind{"the morph's modes", "\"type\":\"modes\",\"modes\":{\"osc1.pan\":\"exempt\"},\"counts\":{}"},
                          Kind{"waypoints", "\"type\":\"waypoints\",\"key\":\"filter1.cutoff\",\"points\":[{\"x\":0.5,\"y\":0.5,\"v\":0.1}]"},
                          Kind{"a waypoint law", "\"type\":\"waypointLaw\",\"law\":\"tin\",\"clamp\":false"},
                          Kind{"a lock", "\"type\":\"lock\",\"key\":\"osc1.detune\",\"offsets\":null"},
                          Kind{"a save into a corner", "\"type\":\"save\",\"index\":3"},
                          Kind{"a factory preset", "\"type\":\"preset\",\"index\":8"}}) {
      (void)ask(h, kLoad);   // the same start for each, whatever the last one did
      const std::string was = sound_of(h);
      g_said.clear();
      send(h, k.body);
      run(h, 24);
      const std::string edited = sound_of(h);
      row(fmt("%s: the edit lands", k.what).c_str(), edited != was, "nothing changed: " + g_said.substr(g_said.find("\"refused\"") == std::string::npos ? 0 : g_said.find("\"refused\"")));
      (void)ask(h, "\"type\":\"undo\"");
      row(fmt("%s: undo", k.what).c_str(), sound_of(h) == was, g_said.substr(0, 200) + first_change(was, sound_of(h)));
      (void)ask(h, "\"type\":\"redo\"");
      row(fmt("%s: redo", k.what).c_str(), sound_of(h) == edited, first_change(edited, sound_of(h)));
      (void)ask(h, "\"type\":\"undo\"");
    }
    (void)ask(h, kLoad);
    row("an edit the morph refuses is no step", !has(ask(h, "\"type\":\"set\",\"values\":{\"filter1.cutoff\":0.31}", 24), "\"history\"") && sound_of(h) == saved, g_said);
    // A drag with the host moving another control meanwhile and after: one step, and the host's move stays.
    (void)ask(h, "\"type\":\"gesture\",\"key\":\"fx/4/mix\",\"phase\":\"begin\"");
    for (int i = 0; i < 40; ++i) (void)ask(h, fmt("\"type\":\"set\",\"values\":{\"fx/4/mix\":%.3f}", 0.2 + 0.01 * i), 1);
    (void)ask(h, "\"type\":\"gesture\",\"key\":\"fx/4/mix\",\"phase\":\"end\"");
    Events move;
    move.param(h.id("macro2"), 0.875);
    std::vector<float> l(kBlock), r(kBlock);
    h.process(move, l.data(), r.data(), kBlock);
    const std::string moved = sound_of(h);
    (void)ask(h, "\"type\":\"undo\"");
    Json now, then;
    std::string error;
    const std::string after = sound_of(h);
    preview::sound::parse(after, now, error, true), preview::sound::parse(saved, then, error, true);
    const auto part = [](Json& j, const char* key) { Json* v = j.find(key); return v ? preview::sound::text_of(*v) : std::string(); };
    row("a drag is one step", part(now, "rack") == part(then, "rack") && moved != saved, first_change(part(then, "rack"), part(now, "rack")));
    row("an undo leaves the host's own move", has(part(now, "mod"), "0.875"), part(now, "mod").substr(0, 300));
    row("the pad is no step", [&] { const std::string label = ask(h, "\"type\":\"library\",\"op\":\"list\""); (void)label; (void)ask(h, "\"type\":\"position\",\"x\":0.9,\"y\":0.1", 24); return !has(g_said, "\"history\""); }(), g_said);
    // A project saved with a preset, whose file is then gone.
    (void)ask(h, kLoad);
    const std::string project = h.save();
    const std::string was = sound_of(h);
    row("delete", has(ask(h, "\"type\":\"library\",\"op\":\"delete\",\"name\":\"Everything\""), "\"trash\":[\"Everything\"]"), g_said);
    row("a delete changes no sound", sound_of(h) == was);
    Host reopened;
    row("a project keeps the sound of a deleted preset", reopened.load(project) && sound_of(reopened) == was, first_change(was, sound_of(reopened)));
    (void)ask(reopened, "\"type\":\"library\",\"op\":\"list\"");
    row("and opens with an empty history", has(g_said, "\"history\":{\"undo\":null,\"redo\":null}"), g_said);
    row("a refused load says why and changes nothing", has(ask(h, kLoad), "there is no preset named Everything") && sound_of(h) == was, g_said);
  }
  {
    // Messages inside one audio block: what the user did last stays, whatever waits for the sound in between.
    Host h;
    everything(h);
    (void)ask(h, "\"type\":\"library\",\"op\":\"saveAs\",\"name\":\"Glass\"");
    const auto macro = [&](int i) {
      Json j;
      std::string error;
      preview::sound::parse(sound_of(h), j, error, true);
      Json* mod = j.find("mod");
      Json* macros = mod ? mod->find("macros") : nullptr;
      return macros && i <= int(macros->items.size()) ? macros->items[std::size_t(i - 1)].number() : -1.0;
    };
    const double five = macro(5);
    g_said.clear();
    send(h, "\"type\":\"set\",\"values\":{\"macro5\":0.11}"), send(h, "\"type\":\"undo\""), send(h, "\"type\":\"set\",\"values\":{\"macro6\":0.22}");
    run(h, 24);
    row("an edit, an undo and an edit in one block: the undo takes the first alone", macro(5) == five && macro(6) == 0.22, fmt("macro5 %g macro6 %g", macro(5), macro(6)));
    row("and the edit after the undo is its own step", has(g_said, "\"undo\":{\"kind\":\"set\",\"key\":\"macro6\""), g_said.substr(g_said.rfind("\"history\"") == std::string::npos ? 0 : g_said.rfind("\"history\"")));
    g_said.clear();
    send(h, "\"type\":\"set\",\"values\":{\"macro5\":0.11}"), send(h, "\"type\":\"library\",\"op\":\"load\",\"name\":\"Glass\""), send(h, "\"type\":\"set\",\"values\":{\"macro6\":0.44}");
    send(h, "\"type\":\"library\",\"op\":\"list\"");
    run(h, 24);
    row("an edit, a load and an edit in one block: the last edit stays", macro(5) == five && macro(6) == 0.44, fmt("macro5 %g macro6 %g", macro(5), macro(6)));
    row("and every request is answered", has(g_said, "\"op\":\"load\",\"ok\":true") && has(g_said, "\"op\":\"list\",\"ok\":true"), g_said);

    // The window goes a few frames after an edit, then the host moves a control: that move is not part of the edit.
    (void)ask(h, "\"type\":\"library\",\"op\":\"load\",\"name\":\"Glass\"");
    for (const bool landed : {true, false}) {
      send(h, "\"type\":\"set\",\"values\":{\"macro5\":0.77}");
      if (landed) run(h, 4);
      h.bridge->window_closed(h.plugin);
      for (int i = 0; i < 4; ++i) silence(h, 0), callback_requested = false, h.plugin->on_main_thread(h.plugin);
      Events move;
      move.param(h.id("macro2"), landed ? 0.875 : 0.125);
      std::vector<float> l(kBlock), r(kBlock);
      h.process(move, l.data(), r.data(), kBlock);
      run(h, 24);
      (void)ask(h, "\"type\":\"undo\"");
      row(landed ? "the host's move after the window closed stays" : "and where the edit had not landed yet", macro(5) == five && macro(2) == (landed ? 0.875 : 0.125), fmt("macro5 %g macro2 %g", macro(5), macro(2)));
    }

    // Renamed while a factory sound plays: the next save must not write that sound over the preset.
    const auto folder = [&] { for (const auto& e : std::filesystem::recursive_directory_iterator(home)) if (e.path().filename() == "Glass.horde") return e.path().parent_path(); return home; }();
    const auto bytes = [&](const char* name) { std::string t; if (std::FILE* f = std::fopen((folder / name).c_str(), "rb")) { char b[4096]; for (std::size_t n; (n = std::fread(b, 1, sizeof b, f)) > 0;) t.append(b, n); std::fclose(f); } return t; };
    (void)ask(h, "\"type\":\"library\",\"op\":\"load\",\"name\":\"Glass\"");
    const std::string mine = bytes("Glass.horde");
    (void)ask(h, "\"type\":\"preset\",\"index\":7", 24);
    (void)ask(h, "\"type\":\"library\",\"op\":\"rename\",\"from\":\"Glass\",\"to\":\"Glass two\"");
    (void)ask(h, "\"type\":\"library\",\"op\":\"save\"");
    row("a save after a factory load and a rename is refused", has(g_said, "save it under a name") && !mine.empty() && bytes("Glass two.horde") == mine, g_said);

    // One byte of a file that isn't text must not cost the page the frame.
    std::string bad = mine;
    bad.insert(bad.find('{') + 1, "\"author\":\"Jos\xE9\",");
    if (std::FILE* f = std::fopen((folder / "Latin.horde").c_str(), "wb")) std::fwrite(bad.data(), 1, bad.size(), f), std::fclose(f);
    (void)ask(h, "\"type\":\"library\",\"op\":\"list\"");
    row("a file that is not text is listed as unreadable", has(g_said, "\"name\":\"Latin\"") && has(g_said, "isn't UTF-8") && preview::valid_utf8(g_said), g_said);
    (void)ask(h, "\"type\":\"library\",\"op\":\"load\",\"name\":\"Jos\xE9\"");
    row("and no frame carries a byte that is not text", preview::valid_utf8(g_said), g_said);

    // A project opened while an undo waits: the project is what is there, and the undo is answered.
    (void)ask(h, "\"type\":\"library\",\"op\":\"load\",\"name\":\"Glass two\"");
    const std::string project = h.save(), was = sound_of(h);
    g_said.clear();
    send(h, "\"type\":\"set\",\"values\":{\"macro5\":0.9}"), send(h, "\"type\":\"undo\""), send(h, "\"type\":\"set\",\"values\":{\"macro6\":0.9}");
    const bool opened = h.load(project);
    run(h, 24);
    row("a project opened while an undo waits", opened && sound_of(h) == was && has(g_said, "a project was opened"), first_change(was, sound_of(h)) + g_said.substr(0, 300));
  }
  {
    // What it costs the main thread: one picture of the sound, and one load.
    Host h;
    everything(h);
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 50; ++i) (void)document(h);
    const auto t1 = std::chrono::steady_clock::now();
    std::printf("cost: one picture of the sound %.2f ms, %zu bytes\n", std::chrono::duration<double, std::milli>(t1 - t0).count() / 50, document(h).size());
  }
  std::printf(failures ? "preset_probe: %d FAILED\n" : "preset_probe: every row passed\n", failures);
  return failures ? 1 : 0;
}
