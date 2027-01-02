// The saved sound through the built plug-in (sound_document.h, ADR-418): what sound_document_check can't see, because it
// has no engine. Built on demand (preview-sound-probe), and run by hand after a change to a save, a load or a build.
//   sound_probe <clap> [<bank-velocity.clap> <bank-routes.clap> <bank-glide.clap> <drop-unknown-fx.clap> <drop-tables.clap> <reset-leaves-morph.clap>
//                      <start-glides.clap> <idle-early.clap> <one-clock.clap>]
//   sound_probe --tables <clap> [the last five of them]       the corners' own tables, and where the morph starts and rests, alone
//   sound_probe --host <clap> [<host-edit-refused.clap>]      a host's knobs in every sound whose morph is on, alone
//   sound_probe --save <clap> <preset>|<saved file>|everything <file>    that preset, or that sound, with edits a user makes, or a
//                                                             sound that uses every part at once, as a host saves it
//   sound_probe --same <clap> <file> <file> <most db>         two saved states play alike, to within that
//   sound_probe --scope <clap> <scope.json> <host_ids.lock.json>   what the 1.0 scope closed is out of every reach, and a
//                                                             saved sound keeps what it holds for it (scope.h)
// The must-fail builds are named in that order; each has to miss its own row.
#define main short_probe_main
#include <set>
#include <tuple>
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
constexpr int kTableSteps = 64;   // the rows' options: 0 for none, then the tables
void corner_table(Host& h, int corner, const char* osc, int table) {
  page(h, fmt("\"type\":\"corner\",\"index\":%d,\"values\":{\"%s.table\":%.17g}", corner, osc, double(table) / (kTableSteps - 1)));
}
double difference_db(const Audio& a, const Audio& b) {   // the RMS of the difference, against a's
  double d = 0, all = 0;
  for (std::size_t i = 0; i < std::min(a.l.size(), b.l.size()); ++i) d += std::pow(double(a.l[i]) - b.l[i], 2) + std::pow(double(a.r[i]) - b.r[i], 2), all += std::pow(double(a.l[i]), 2) + std::pow(double(a.r[i]), 2);
  return d == 0 ? -999 : 10 * std::log10(d / std::max(all, 1e-30));
}

// What a user does to a sound: rows, voices, the third oscillator, tables, the glide, an effect, the morph, its corners and
// their own tables, modes, waypoints and locks.
void work_on(Host& h, bool morph) {
  Events e;
  e.param(h.id("osc1.level"), 0.61);
  e.param(h.id("osc1.detune"), 0.37);
  e.param(h.id("env1.release"), 0.42);
  e.param(h.id("voice.polyphony"), 4);
  e.param(h.id("osc3.on"), 1);
  e.param(h.id("osc3.table"), 5);
  e.param(h.id("osc3.tablePos"), 0.4);
  e.param(h.id("osc3.unison"), 3);
  e.param(h.id("osc3.tableLaw"), 1);
  e.param(h.id("mix.osc3"), 0.8);
  e.param(h.id("osc1.table"), 3);
  e.param(h.id("osc1.tableSpread"), 0.8);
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
  corner_table(h, 1, "osc1", 6), corner_table(h, 2, "osc1", 8), corner_table(h, 3, "osc1", 4);
  corner_table(h, 1, "osc3", 2), corner_table(h, 3, "osc3", 7);
  page(h, "\"type\":\"modes\",\"modes\":{\"osc1.detune\":\"quantum\"},\"counts\":{\"osc1.level\":2}");
  page(h, "\"type\":\"waypoints\",\"key\":\"osc1.level\",\"points\":[{\"x\":0.2,\"y\":0.3,\"v\":0.4},{\"x\":0.6,\"y\":0.5,\"v\":0.7}]");
  page(h, "\"type\":\"lock\",\"key\":\"osc1.detune\",\"offsets\":[0.1,-0.2,0.3]");
  page(h, "\"type\":\"morph\",\"settings\":{\"morph.on\":1,\"morph.temperature\":0.31,\"morph.seed\":0.5}");
  page(h, "\"type\":\"position\",\"x\":0.35,\"y\":0.62");
}

// Every part at once, on the running sound: three oscillators with a table in each corner, the morph, the glide, every effect,
// the output stage held down, both kinds of source on the engine and on the effects, and a depth of a route's own.
void everything(Host& h) {
  Patch p;
  p.preset = 1;
  put(h, p);
  h.activate();
  Events e;
  e.param(h.id("osc2.on"), 1), e.param(h.id("osc2.unison"), 4), e.param(h.id("mix.osc2"), 0.7);
  std::vector<float> l(kBlock), r(kBlock);
  h.process(e, l.data(), r.data(), kBlock);
  work_on(h, true);
  // Heard wherever the pad is: both oscillators on, with a table, in every corner.
  for (int c = 0; c < 4; ++c) corner_table(h, c, "osc2", 1 + 2 * c), page(h, fmt("\"type\":\"corner\",\"index\":%d,\"values\":{\"osc2.on\":1,\"osc3.on\":1}", c));
  corner_table(h, 2, "osc3", 1);
  page(h, "\"type\":\"set\",\"values\":{\"fx/1.on\":1,\"fx/2.on\":1,\"fx/4.on\":1,\"fx/5.on\":1,\"fx/6.on\":1,\"fx/7.on\":1,\"fx/8.on\":1,\"fx/3.on\":1,"
          "\"fx/1/fxfilter.cutoff\":0.6,\"fx/3/io.inGain\":0.65,\"fx/4/mix\":0.3,\"fx/5/drive.amount\":0.2,\"fx/7/mangle.mix\":0.3,"
          "\"macro1\":0.6,\"macro2\":0.3,\"lfo1.rate\":0.6,\"lfo2.voice\":1,\"lfo3.sync\":1}");
  page(h, "\"type\":\"set\",\"values\":{\"fx/9.on\":1,\"fx/9/sluice.patch\":0.5,\"fx/9/sluice.x\":0.3,\"fx/9/sluice.y\":0.7,\"fx/9/sluice.dryWet\":0.4}");   // in a build that hosts it: its patch is kept whole
  h.main_thread();
  const auto route = [&](const char* source, const char* target, const char* more) { page(h, fmt("\"type\":\"route\",\"op\":\"set\",\"source\":\"%s\",\"target\":\"%s\",%s", source, target, more)); };
  route("lfo1", "fx/1/fxfilter.cutoff", "\"depth\":0.2,\"polarity\":\"bipolar\"");
  route("macro1", "fx/5/drive.amount", "\"depth\":0.4");
  route("macro1", "fx/4/mix", "\"depth\":0.3,\"corner\":2");
  route("lfo3", "fx/2/verb.mix", "\"depth\":0.15");
  route("lfo2", "osc3.tablePos", "\"depth\":0.3,\"polarity\":\"bipolar\"");
  route("env2", "osc1.tablePos", "\"depth\":0.4");
  route("vel", "env2>osc1.tablePos", "\"depth\":0.2");
  route("macro2", "lfo1>fx/1/fxfilter.cutoff", "\"depth\":0.2");
  route("random", "osc1.pan", "\"depth\":0.2");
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
// `before`: as a build from before the document's `mod` wrote it, each corner holding its own routes.
std::string routed(const std::string& from, bool before = true) {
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
    if (before) set(c, "routes", "[{\"source\":\"env2\",\"target\":\"osc1.detune\",\"depth\":0.3},{\"source\":\"env3\",\"target\":\"osc1.level\",\"depth\":-0.4}]");
  }
  // The same two routes in the table: a depth's velocity share is a route onto it (mod_patch.h add_old_routes).
  const auto one = [](const char* source, const char* target, double depth, const char* polarity) {
    std::string at;
    for (const char* c : {"A", "B", "C", "D"}) at += fmt("%s\"%s\":{\"depth\":%.17g,\"polarity\":\"%s\"}", at.empty() ? "" : ",", c, depth, polarity);
    return fmt("{\"source\":\"%s\",\"target\":\"%s\",\"corners\":{", source, target) + at + "}}";
  };
  if (before) doc.members.erase(std::remove_if(doc.members.begin(), doc.members.end(), [](const auto& m) { return m.first == "mod"; }), doc.members.end());
  else set(*doc.find("mod"), "routes", ("[" + one("env2", "osc1.detune", 0.3 * (1 - 0.9), "unipolar") + "," + one("vel", "env2>osc1.detune", 0.3 * 0.9, "unipolar") + "," +
                                        one("env3", "osc1.level", 0.4 * (1 - 0.35), "inverse") + "," + one("vel", "env3>osc1.level", 0.4 * 0.35, "unipolar") + "]").c_str());
  return preview::sound::text_of(doc);
}
// Test 1, 7 and 9: no two share both velocity rows, their routes and their glide.
Audio over_three(const char* path, const std::string& text, bool& same_bytes) {
  if (!open_factory(path)) return {};
  const Audio a = over(1, text), b = over(7, text), c = over(9, text);
  same_bytes = !a.l.empty() && same(a, b) && same(a, c);
  return a;
}
// Osc 1 alone, dry and with nothing moving it, on four tables, one a corner, the morph on under Blend. Corner by corner it is
// that corner's own sound; between them it has to be the four added in the pad's own shares (WT-11), so the shares are read
// back out of the audio: a least-squares fit of the blend on the four corners. A table played alone carries a loudness of
// its own (WT-16), one factor a corner, which the pad's middle gives; the other places are then judged by it.
void put_four_tables(Host& h) {
  Patch p;
  p.preset = 5;   // Test 5: dry
  put(h, p);
  Json doc, none;
  std::string error;
  preview::sound::parse(document(h), doc, error, true);
  preview::sound::parse("[]", none, error);
  *doc.find("mod")->find("routes") = none;
  h.load(preview::sound::text_of(doc));
  h.activate();
  Events e;
  for (const char* off : {"osc2.on", "osc3.on", "sub.on", "noise.on", "voice.mode"}) e.param(h.id(off), 0);
  e.param(h.id("osc1.tablePos"), 0.3);
  std::vector<float> l(kBlock), r(kBlock);
  h.process(e, l.data(), r.data(), kBlock);
  // Each corner is a sound of its own, so the others take these too.
  for (int c = 0; c < 4; ++c) {
    page(h, fmt("\"type\":\"corner\",\"index\":%d,\"values\":{\"osc2.on\":0,\"osc3.on\":0,\"sub.on\":0,\"noise.on\":0,\"voice.mode\":0,\"osc1.tablePos\":0.3}", c));
    corner_table(h, c, "osc1", (const int[]){1, 3, 6, 8}[c]);
  }
  page(h, "\"type\":\"morph\",\"settings\":{\"morph.on\":1,\"morph.law\":0,\"morph.glide\":0}");
}
Audio at_pad(Host& h, double x, double y) {
  page(h, fmt("\"type\":\"position\",\"x\":%.17g,\"y\":%.17g", x, y));
  h.deactivate();
  h.activate();
  return play(h, kNote, kBlock);
}
bool shares_of(const Audio& blend, const Audio (&corner)[4], double (&share)[4], double& left_db) {
  double a[4][5] = {};
  for (std::size_t i = 0; i < blend.l.size(); ++i)
    for (int r = 0; r < 4; ++r) {
      for (int c = 0; c < 4; ++c) a[r][c] += double(corner[r].l[i]) * corner[c].l[i];
      a[r][4] += double(corner[r].l[i]) * blend.l[i];
    }
  for (int p = 0; p < 4; ++p) {
    int best = p;
    for (int r = p; r < 4; ++r) if (std::fabs(a[r][p]) > std::fabs(a[best][p])) best = r;
    std::swap(a[p], a[best]);
    if (std::fabs(a[p][p]) < 1e-9) return false;
    for (int r = 0; r < 4; ++r)
      for (int c = 4; r != p && c >= p; --c) a[r][c] -= a[p][c] * a[r][p] / a[p][p];
  }
  double rest = 0, all = 0;
  for (int r = 0; r < 4; ++r) share[r] = a[r][4] / a[r][r];
  for (std::size_t i = 0; i < blend.l.size(); ++i) {
    double x = blend.l[i];
    for (int c = 0; c < 4; ++c) x -= share[c] * corner[c].l[i];
    rest += x * x, all += double(blend.l[i]) * blend.l[i];
  }
  left_db = 10 * std::log10(rest / std::max(all, 1e-30));
  return true;
}
bool tables_blend(std::string& what) {
  Host h;
  put_four_tables(h);
  Audio corner[4];
  for (int c = 0; c < 4; ++c) corner[c] = at_pad(h, c & 1, c >> 1);
  bool ok = peak_of(corner[0]) > 0.001;
  double own[4] = {1, 1, 1, 1};
  for (const auto& [x, y] : {std::pair(0.5, 0.5), std::pair(0.25, 0.75), std::pair(0.6, 0.0)}) {
    const double want[4] = {(1 - x) * (1 - y), x * (1 - y), (1 - x) * y, x * y};
    double got[4] = {}, left = 0;
    ok = shares_of(at_pad(h, x, y), corner, got, left) && ok;
    if (x == 0.5)
      for (int c = 0; c < 4; ++c) own[c] = got[c] / want[c], ok = ok && own[c] > 0.05;
    double sum = 0;   // one gain holds the blend's loudness: the shares are what is judged
    for (int c = 0; c < 4; ++c) sum += got[c] /= own[c];
    for (int c = 0; c < 4; ++c) ok = ok && std::fabs((got[c] /= sum) - want[c]) < 0.002;
    ok = ok && left < -60;
    what += fmt("%s%.2f,%.2f: %.3f %.3f %.3f %.3f, %.0f dB left", what.empty() ? "" : "; ", x, y, got[0], got[1], got[2], got[3], left);
  }
  return ok;
}
// A host's reset (a transport stopped, in some) in the middle of the pad: the next note is the one a fresh start plays.
bool reset_keeps_blend(std::string& what) {
  Host h;
  put_four_tables(h);
  const Audio fresh = at_pad(h, 0.5, 0.5);
  h.plugin->reset(h.plugin);
  const Audio after = play(h, kNote, kBlock);
  what = fmt("the note after it, %.1f dB from a fresh start's", difference_db(fresh, after));
  return same(fresh, after) && peak_of(fresh) > 0.001;
}
// A patch starts where its pad stands. Corner B is unlike A in what the engine glides (a row, a table, a source's level):
// with the pad on it, and between the two, the note on the first sample after a start, a host's reset or a reopened save is
// the one a settled engine plays. With no spread, drift or movement of its own, this patch plays the same whenever it is struck.
bool starts_at_pad(std::string& what) {
  bool ok = true;
  for (const double x : {1.0, 0.5}) {
    Host h;
    put_four_tables(h);
    page(h, "\"type\":\"corner\",\"index\":0,\"values\":{\"osc2.on\":1,\"mix.osc2\":0.8}");   // a source the pad fades
    page(h, "\"type\":\"corner\",\"index\":1,\"values\":{\"osc1.level\":0.35,\"osc1.pan\":0.9}");
    const Audio first = at_pad(h, x, 0);
    h.plugin->reset(h.plugin);
    const Audio again = play(h, kNote, kBlock);
    Host b;
    ok = b.load(document(h)) && ok;
    const Audio opened = heard(b, kNote);
    h.deactivate();
    h.activate();
    silence(h, 0.5);
    const Audio settled = play(h, kNote, kBlock);
    const double d = difference_db(settled, first);
    ok = ok && peak_of(settled) > 0.001 && d < -60 && same(first, again) && same(first, opened);
    what += fmt("%spad %.1f: the first note %.1f dB from a settled one's, %.1f from the one after a reset, %.1f from a reload's", what.empty() ? "" : "; ", x, d, difference_db(first, again), difference_db(first, opened));
  }
  return ok;
}
// Nothing sounds, the pad moves, then a note: the same samples at every block size, though the engine is skipped as soon
// as nothing moves. `lfo`: the corners are alike but for the rate of an LFO that moves the pan, so only it follows the pad.
bool rests_alike(bool lfo, std::string& what) {
  Audio want;
  int differ = 0;
  double most = -999;
  const std::uint32_t sizes[] = {512, 16, 29, 97, 441, 1024};
  for (const std::uint32_t block : sizes) {
    Host h;
    put_four_tables(h);
    if (lfo) {
      for (int c = 1; c < 4; ++c) corner_table(h, c, "osc1", 1);
      page(h, "\"type\":\"corner\",\"index\":1,\"values\":{\"lfo1.rate\":0.9}");
      page(h, "\"type\":\"route\",\"op\":\"set\",\"source\":\"lfo1\",\"target\":\"osc1.pan\",\"depth\":0.5");
    } else {
      page(h, "\"type\":\"corner\",\"index\":1,\"values\":{\"osc1.level\":0.35,\"osc1.detune\":0.9}");
    }
    page(h, fmt("\"type\":\"morph\",\"settings\":{\"morph.glide\":0.1,\"morph.law\":%s}", lfo ? "0.5" : "0"));   // Quantum, which says nothing where the corners agree
    page(h, "\"type\":\"position\",\"x\":0.3,\"y\":0.4");
    h.deactivate();
    h.activate();
    constexpr std::uint32_t kMove = 49, kStrike = 2600, kFrames = 14000;
    Audio a;
    a.l.resize(kFrames), a.r.resize(kFrames);
    for (std::uint32_t at = 0; at < kFrames; at += block) {
      const std::uint32_t n = std::min(block, kFrames - at);
      Events e;
      if (kMove >= at && kMove < at + n) e.param(h.id("morph.x"), 0.8), e.params.back().header.time = kMove - at;
      if (kStrike >= at && kStrike < at + n) e.note(true, kStrike - at, 45);
      h.process(e, &a.l[at], &a.r[at], n);
    }
    if (block == sizes[0]) want = a;
    else if (!same(want, a)) ++differ, most = std::max(most, difference_db(want, a));
  }
  what += fmt("%s%d of %d block sizes differ%s", what.empty() ? "" : "; an LFO alone: ", differ, int(std::size(sizes)) - 1, differ ? fmt(", by up to %.1f dB", most).c_str() : "");
  return differ == 0 && peak_of(want) > 0.001;
}
// A host's reset just after the morph is switched off with the pad still on its way, then the morph on again: nothing is
// written past the host's block, and the next note is the one the same sound plays from a fresh start.
bool reset_in_a_glide(std::string& what) {
  constexpr std::uint32_t kPast = 1 << 17;   // well over the samples played before the reset, which is how far a write could run
  constexpr float kMark = 12345.0f;
  Host h;
  put_four_tables(h);
  page(h, "\"type\":\"morph\",\"settings\":{\"morph.glide\":0.35}");
  (void)at_pad(h, 0.2, 0.3);
  std::vector<float> l(kBlock + kPast), r(kBlock + kPast);
  std::size_t past = 0;
  const auto block = [&](Events e) {
    std::fill(l.begin() + kBlock, l.end(), kMark), std::fill(r.begin() + kBlock, r.end(), kMark);
    h.process(e, l.data(), r.data(), kBlock);
    for (std::uint32_t i = kBlock; i < kBlock + kPast; ++i) past += l[i] != kMark || r[i] != kMark;
  };
  Events pad;
  pad.param(h.id("morph.x"), 0.9);
  block(pad);
  h.bridge->receive(h.plugin, "{\"seq\":90001,\"type\":\"morph\",\"settings\":{\"morph.on\":0}}");
  block({});
  h.plugin->reset(h.plugin);
  for (int b = 0; b < 4; ++b) block({});
  h.bridge->receive(h.plugin, "{\"seq\":90002,\"type\":\"morph\",\"settings\":{\"morph.on\":1}}");
  for (int b = 0; b < int(6 * kRate / kBlock); ++b) block({});   // the glide's end
  const Audio after = play(h, kNote, kBlock);
  Host fresh;
  const bool loaded = fresh.load(document(h));
  const Audio want = heard(fresh, kNote);
  const double d = difference_db(want, after);
  what = fmt("%zu samples written past the block; the next note %.1f dB from a fresh start's", past, d);
  return loaded && past == 0 && d < -60 && peak_of(want) > 0.001;
}
void check_tables(const char* clap, char** plants) {   // plants: this check's five builds, or null
  const char *drop_tables = plants ? plants[0] : nullptr, *reset_leaves = plants ? plants[1] : nullptr;
  std::string what, morphed;
  bool ok = tables_blend(what);
  say("tables", ok, "a table in each corner: the pad's shares, heard", what);
  ok = reset_keeps_blend(what);
  say("tables", ok, "a host's reset with the pad between them", what);
  what.clear();
  ok = starts_at_pad(what);
  say("starts", ok, "the first note, with the pad off the first corner", what);
  what.clear();
  ok = rests_alike(false, what);
  ok = rests_alike(true, what) && ok;
  say("rests", ok, "the pad moves while nothing sounds, then a note", what);
  ok = reset_in_a_glide(what);
  say("clocks", ok, "a host's reset in the glide of a morph just switched off", what);
  if (!plants) return;
  what.clear();
  open_factory(drop_tables);
  ok = tables_blend(what);
  say("tables", !ok, "control: a shell that drops the blends", what);
  open_factory(reset_leaves);
  ok = reset_keeps_blend(what);
  say("tables", !ok, "control: a reset that leaves the morph behind", what);
  what.clear();
  open_factory(plants[2]);
  ok = starts_at_pad(what);
  say("starts", !ok, "control: a start that glides from the first corner", what);
  open_factory(plants[4]);
  ok = reset_in_a_glide(what);
  say("clocks", !ok, "control: the morph's events placed on the engine's clock", what);
  open_factory(plants[3]);
  for (const bool lfo : {false, true}) {
    what.clear();
    ok = rests_alike(lfo, what);
    say("rests", !ok, lfo ? "control: the LFO left behind the pad in silence" : "control: the engine skipped before the morph rests", what);
  }
  open_factory(clap);
}
// What the plug-in told the page of the last load.
std::string load_notes(Host& h) {
  const std::string frame = h.bridge->frame(h.plugin);
  const std::size_t at = frame.find("\"load\":");
  return at == std::string::npos ? "" : frame.substr(at, 2000);
}
std::string slurp(const char* path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream all;
  all << f.rdbuf();
  return all.str();
}
}  // namespace

// Every way a row can be written, tried on one key: the page's set, corner, mode, waypoints, lock and route, and the host's
// own event by the id it had. True when any of them left a mark on the sound as it would be saved.
bool reached(Host& h, const std::string& key, clap_id id) {
  const std::string before = document(h);
  for (const char* v : {"0.37", "0.81"}) {
    page(h, "\"type\":\"set\",\"values\":{\"" + key + "\":" + v + "}");
    for (const char* c : {"0", "1", "2", "3"}) page(h, std::string("\"type\":\"corner\",\"index\":") + c + ",\"values\":{\"" + key + "\":" + v + "}");
  }
  page(h, "\"type\":\"waypoints\",\"key\":\"" + key + "\",\"points\":[{\"x\":0.2,\"y\":0.3,\"v\":0.4}]");
  page(h, "\"type\":\"lock\",\"key\":\"" + key + "\",\"offsets\":[0.1,-0.2,0.3]");
  page(h, "\"type\":\"modes\",\"modes\":{\"" + key + "\":\"quantum\"}");
  page(h, "\"type\":\"route\",\"op\":\"set\",\"source\":\"lfo1\",\"target\":\"" + key + "\",\"depth\":0.2");
  Events e;
  e.param(id, 0.37);
  std::vector<float> l(kBlock), r(kBlock);
  h.process(e, l.data(), r.data(), kBlock);
  h.bridge->edit(h.plugin, id, 0.81);
  silence(h, 0);
  return document(h) != before;
}
void check_scope(const char* ruled, const char* ledger) {
  Json scope, ids;
  std::string error;
  if (!preview::sound::parse(slurp(ruled), scope, error, true) || !preview::sound::parse(slurp(ledger), ids, error, true)) return say("scope", false, "the lists", error);
  std::map<std::string, clap_id> open, closed;
  for (const auto& [part, out] : {std::pair("open", &open), std::pair("retired", &closed)})
    for (Json& row : ids.find("engine_rows")->find(part)->items) (*out)[row.find("key")->text] = clap_id(std::strtoul(row.find("id")->text.c_str(), nullptr, 16));
  Host h;
  // What the host is given of the engine's rows (its ids are below the plug-in's own blocks) is exactly the kept list.
  std::string wrong;
  std::size_t given = 0;
  clap_param_info_t info{};
  for (std::uint32_t i = 0; i < h.params->count(h.plugin); ++i) {
    if (!h.params->get_info(h.plugin, i, &info) || info.id >= 0xA00000) continue;
    const auto at = open.find(info.name);
    ++given;
    if (at == open.end() || at->second != info.id) wrong += std::string(" ") + info.name;
  }
  std::size_t kept = 0;
  for (const Json& key : scope.find("keep")->items) kept += open.contains(key.text);
  say("scope", wrong.empty() && given == open.size() && kept == given && given == scope.find("keep")->items.size(), "the engine's host parameters", wrong.empty() ? fmt("%zu, the kept rows by their own ids", given) : "not kept, or renumbered:" + wrong);

  Patch p;
  p.preset = 4;
  put(h, p);
  h.activate();
  work_on(h, true);   // the morph on, which every kind of edit needs
  // One round first on a key no build has: what is still on its way from work_on (the morph's glide, the macros') lands, and
  // the round itself is shown to leave no mark.
  (void)reached(h, "no.such", 0x7FFF);
  const std::string settled = document(h);
  say("scope", !reached(h, "no.such", 0x7FFF) && document(h) == settled, "control: a key no build has", "leaves the sound alone");
  std::string got;
  int values = 0;
  for (const auto& [key, id] : closed) {
    double v = 0;
    char text[64];
    if (h.params->get_value(h.plugin, id, &v) || h.params->value_to_text(h.plugin, id, 0, text, sizeof text)) ++values;
    if (reached(h, key, id)) got += " " + key;
  }
  say("scope", got.empty() && values == 0 && closed.size() == scope.find("bake")->items.size() + scope.find("blades")->items.size(), "the closed rows, by every message and event", got.empty() ? fmt("%zu tried, the sound unmoved; %d read by the host", closed.size(), values) : "reached:" + got);
  int moved = 0;
  for (const char* key : {"osc1.detune", "filter1.cutoff", "osc3.wt.bend", "noise.toFilter2"}) moved += reached(h, key, open[key]);
  say("scope", moved == 4, "control: four open rows, one of each kind", fmt("%d of 4 moved it", moved));

  // A saved sound that holds something in every closed row: it plays, and it is saved back byte for byte.
  Json doc, value;
  preview::sound::parse(document(h), doc, error, true);
  for (Json& corner : doc.find("corners")->items)
    for (const auto& [key, id] : closed)
      if (Json* at = corner.find("params")->find(key); at && at->kind == Json::Number && !key.ends_with(".seed") && !key.ends_with("emitones") && !key.ends_with("Harmonic")) *at = (preview::sound::parse("0.40625", value, error), value);
      else if (at && key.ends_with(".distribution")) *at = (preview::sound::parse("\"Cauchy\"", value, error), value);
  Host a, b;
  const bool in = a.load(document(h)) && b.load(preview::sound::text_of(doc));
  const std::string first = document(b);
  const Audio plain = heard(a), old = heard(b);
  Host c;
  const bool again = c.load(first) && document(c) == first;
  int lost = 0, held = 0;
  Json back;
  preview::sound::parse(document(b), back, error, true);
  for (std::size_t n = 0; n < 4; ++n)
    for (const auto& [key, id] : closed)
      if (Json* want = doc.find("corners")->items[n].find("params")->find(key)) ++held, lost += preview::sound::text_of(*want) != preview::sound::text_of(*back.find("corners")->items[n].find("params")->find(key));
  const double pivot = b.bridge->engine_v(b.plugin, closed["osc1.phaseLag"]);
  say("scope", in && again && lost == 0 && held > 0 && std::fabs(pivot - 0.40625) < 1e-9 && peak_of(old) > 0.001 && !same(plain, old), "a saved sound that holds values for them",
      fmt("%d of %d values lost, the engine plays its phase lag at %.5f, %.1f dB from the sound without them", lost, held, pivot, difference_db(plain, old)));

  // A sound that names none of them starts at the baked values.
  for (Json& corner : doc.find("corners")->items)
    std::erase_if(corner.find("params")->members, [&](const auto& m) { return closed.contains(m.first); });
  Host n;
  const bool new_in = n.load(preview::sound::text_of(doc));
  preview::sound::parse(document(n), back, error, true);
  std::string spread;
  for (const char* key : {"osc1.distribution", "osc2.distribution", "osc3.distribution"}) spread += " " + back.find("corners")->items[0].find("params")->find(key)->text;
  say("scope", new_in && spread == " even even even", "a sound that names none", "distribution" + spread);

  // The entries a player starts from: an oscillator one leaves off in every corner starts there too, and stays there when it
  // is switched on, saved and opened again. One that an entry uses keeps what it was made with.
  const auto table_at = [](Json& d, int corner, const std::string& slot) { Json* at = d.find("corners")->items[std::size_t(corner)].find("tables")->find(slot); return at ? at->find("name")->text : std::string(); };
  const auto text_at = [](Json& d, int corner, const std::string& key) { const Json* at = d.find("corners")->items[std::size_t(corner)].find("params")->find(key); return at ? at->text : std::string(); };
  int idle = 0, used = 0, size = 0;
  std::string off_even;
  { Host all; size = bank_size(all); }
  for (int i = 0; i < size; ++i) {
    Host entry;
    Patch q;
    q.preset = i;
    put(entry, q);
    preview::sound::parse(document(entry), back, error, true);
    for (const char* osc : {"osc1", "osc2", "osc3"}) {
      bool on = false, even = true;
      for (int k = 0; k < 4; ++k) on = on || text_at(back, k, std::string(osc) + ".on") != "off", even = even && text_at(back, k, std::string(osc) + ".distribution") == "even" && table_at(back, k, std::string(osc) + ".table") == "Sine to saw" && text_at(back, k, std::string(osc) + ".tablePos") == "1";
      if (on) ++used;
      else if (++idle; !even) off_even += fmt(" %d/%s", i, osc);
    }
  }
  say("scope", idle > size && used >= size - 1 && off_even.empty(), "every bank entry's unused oscillators start on the saw, at even", off_even.empty() ? fmt("%d of them, in %d entries; %d in use are left alone", idle, size, used) : "not:" + off_even.substr(0, 200));
  const auto third = [&](Host& x) { return x.bridge->engine_v(x.plugin, closed["osc3.distribution"]); };
  Host on, reopened, chunk;
  Patch q;
  q.preset = 4;
  put(on, q);
  Events e;
  e.param(open["osc3.on"], 1);
  std::vector<float> l(kBlock), r(kBlock);
  on.activate();
  on.process(e, l.data(), r.data(), kBlock);
  reopened.load(on.save()), reopened.activate();
  // The text builds before the document wrote names what differs from the entry, which was the engine's default there: a third
  // oscillator it has on was heard at JP-8000, and still is.
  const bool read = chunk.load(fmt("horde-engine-preview 2\npreset 1003\n%u 1\n", unsigned(open["osc3.on"])));
  chunk.activate();
  say("scope", third(on) == 0 && third(reopened) == 0 && read && third(chunk) == 0.25, "osc 3 switched on in one", fmt("plays %.2f, saved and reopened %.2f; in a project from the older text %.2f", third(on), third(reopened), third(chunk)));
}

// What a player meets first, and what the blades left behind.
void check_start() {
  Json doc;
  std::string error;
  Host fresh, init;
  Patch p = patch_of(init, "0");
  put(init, p);
  const std::string text = document(init);
  say("start", p.name == "Init" && document(fresh) == text, "a new instance holds the first entry, Init", p.name);
  preview::sound::parse(text, doc, error, true);
  std::string wrong;
  for (Json& corner : doc.find("corners")->items) {
    const auto is = [&](const char* key, const char* value) { Json* at = corner.find("params")->find(key); if (!at || at->text != value) wrong += std::string(" ") + key + "=" + (at ? at->text : "?"); };
    is("osc1.on", "on"), is("osc2.on", "off"), is("osc3.on", "off"), is("sub.on", "off"), is("noise.on", "off"), is("osc1.unison", "1"), is("osc1.tablePos", "1"), is("osc1.driftDepth", "0"), is("osc1.distribution", "even");
    is("filter1.type", "Off"), is("filter2.type", "Off");
    if (corner.find("tables")->find("osc1.table")->find("name")->text != "Sine to saw") wrong += " table";
  }
  if (Json* rack = doc.find("rack"))
    for (Json& slot : rack->items)
      for (Json& corner : slot.find("corners")->items)
        if (Json* on = corner.find("on"); on && on->text == "true" && slot.find("module")->text != "limiter") wrong += " " + slot.find("module")->text;
  if (!doc.find("mod")->find("routes")->items.empty()) wrong += " routes";
  say("start", wrong.empty() && peak_of(heard(init)) > 0.01, "Init: one saw member, no effect but the output's limiter, no mapping, no drift", wrong.empty() ? "in all four corners, and it sounds" : "not:" + wrong);

  // A sound from before the blades left: their values are dropped, and the load says how many where the sound was heard
  // through one: a blade that was on, or the base wave an oscillator with no table played. At rest they are only logged.
  const auto with_blades = [&](const char* blade, const char* wave, const char* table, int& put_in) {
    const std::string key = "\"osc1.detune\": ", named = "\"osc1.table\": {";
    std::string old = text;
    put_in = 0;
    for (std::size_t at = 0; (at = old.find(key, at)) != std::string::npos; ++put_in) {
      const std::string more = fmt("\"osc1.blade1.cut\": 0.5, \"osc1.blade2.on\": \"%s\", \"osc1.baseWave\": \"%s\", ", blade, wave);
      old.insert(at, more), at += more.size() + key.size();
    }
    for (std::size_t at = 0; table && (at = old.find(named, at)) != std::string::npos; at += named.size()) old.replace(at, old.find('}', at) + 1 - at, table);
    return old;
  };
  const char* none = "\"osc1.table\": {\"name\": \"None\", \"id\": \"none\"}";
  for (const auto& [blade, wave, table, heard_then, what] : {std::tuple("on", "square", (const char*)nullptr, true, "a sound with a blade on"), std::tuple("off", "square", none, true, "a sound on the old square wave"),
                                                             std::tuple("off", "square", (const char*)nullptr, false, "a sound whose blades were at rest"), std::tuple("off", "sine", none, false, "a sound on the sine")}) {
    int put_in = 0;
    Host h;
    const bool in = h.load(with_blades(blade, wave, table, put_in));
    const bool told = load_notes(h).find("12 values of the blade engine were dropped") != std::string::npos;
    say("start", put_in == 4 && in && told == heard_then && (table || document(h) == text), what, heard_then ? "loads without the 12 values, and says so" : "loads without the 12 values, and the page says nothing of them");
  }
  // A project from the older text names its entry by number, and 0 to 82 were blade presets.
  Host gone;
  const bool read = gone.load("horde-engine-preview 2\npreset 12\n");
  const std::string told = load_notes(gone);
  say("start", read && told.find("not in this build") != std::string::npos && document(gone) == text, "a project on a preset that left", "opens on Init, and says so");
  // So did 83 to 98, the demos: 14 of them have a new sound, and such a project plays it under the old name.
  Host voiced, kept;
  const bool both = voiced.load("horde-engine-preview 2\npreset 83\n") && kept.load("horde-engine-preview 2\npreset 92\n");
  say("start", both && load_notes(voiced).find("new sound") != std::string::npos && load_notes(kept).find("new sound") == std::string::npos, "a project of an older build on a re-voiced demo", "says it plays differently; one on Bamboo Flute, which didn't change, doesn't");

  // Every step of a host's choice has a name of its own.
  std::string same_name, types;
  int choices = 0;
  clap_param_info_t info{};
  for (std::uint32_t i = 0; i < init.params->count(init.plugin); ++i) {
    if (!init.params->get_info(init.plugin, i, &info) || info.id >= 0xA00000 || !(info.flags & CLAP_PARAM_IS_ENUM) || std::string(info.name).ends_with(".table")) continue;
    std::set<std::string> names;
    char name[64];
    for (int k = 0; k <= int(info.max_value); ++k) names.insert(init.params->value_to_text(init.plugin, info.id, k, name, sizeof name) ? name : "");
    ++choices;
    if (int(names.size()) != int(info.max_value) + 1) same_name += std::string(" ") + info.name;
    if (std::string(info.name).starts_with("filter") && std::string(info.name).ends_with(".type")) types += fmt(" %d", int(info.max_value) + 1);
  }
  say("start", same_name.empty() && types == " 6 6", "a host's choices", same_name.empty() ? fmt("%d rows, each step its own name; filter types:%s", choices, types.c_str()) : "one name twice:" + same_name);

  // What a host may not automate: a patch a module builds off the audio thread lands when it is ready, so two bounces would differ.
  std::string closed;
  bool sluice = false;
  for (std::uint32_t i = 0; i < init.params->count(init.plugin); ++i) {
    if (!init.params->get_info(init.plugin, i, &info)) continue;
    sluice = sluice || std::string(info.module).find("Sluice") != std::string::npos || std::string(info.name).find("Sluice") != std::string::npos;
    if (i > 0 && !(info.flags & CLAP_PARAM_IS_AUTOMATABLE) && !(info.flags & CLAP_PARAM_IS_READONLY)) closed += std::string(closed.empty() ? "" : ", ") + info.module + "/" + info.name;
  }
  const bool one = closed.find("atch") != std::string::npos && closed.find(", ") == std::string::npos;
  say("start", sluice ? one : closed.empty(), "what a host can't automate", sluice ? closed : closed.empty() ? "nothing, and no Sluice in this build" : closed);
}

#ifndef SOUND_PROBE_MAIN   // preset_probe.cpp includes this file for its host and its sounds
#define SOUND_PROBE_MAIN main
#endif
// A host's knobs in a sound whose morph is on (ADR-109): heard, read back as set, a blend landing on the value asked for,
// and the same samples at every block size. Before 2027-01-01 each such edit was refused and counted, so 17 sounds had
// dead knobs. The levels are what is moved, because every sound has a source whose level is heard.
constexpr const char* kLevels[] = {"mix.osc1", "mix.osc2", "mix.osc3", "mix.sub", "mix.noise"};
Audio turned(Host& h, double x, double y, double level, std::uint32_t block, std::string* wrong = nullptr) {
  constexpr std::uint32_t kAt[] = {0, 4801, 9613};   // the pad and the notes, a turn of each level, then another: off the block grid
  Audio a;
  a.l.resize(20000), a.r.resize(20000);
  h.deactivate(), h.activate();
  for (std::uint32_t at = 0; at < a.l.size(); at += block) {
    const std::uint32_t n = std::min<std::uint32_t>(block, std::uint32_t(a.l.size()) - at);
    Events e;
    for (const std::uint32_t t : kAt) {
      if (t < at || t >= at + n) continue;
      if (t == 0) {
        e.param(h.id("morph.x"), x), e.param(h.id("morph.y"), y);
        for (int k : kChord.keys) e.note(true, 0, k);
      } else if (level >= 0) {
        for (const char* key : kLevels) e.param(h.id(key), t == kAt[1] ? 0.9 : level), e.params.back().header.time = t - at;
      }
    }
    h.process(e, &a.l[at], &a.r[at], n);
  }
  if (wrong) silence(h, 8);   // the morph's own glide comes to rest
  for (const char* key : kLevels) {
    double v = -1;
    if (wrong && (!h.params->get_value(h.plugin, h.id(key), &v) || std::fabs(v - level) > 1e-9)) *wrong += fmt(" %s reads %.3f", key, v);
    // The engine's own stored value: what the corners blend to.
    if (wrong && std::fabs(h.bridge->engine_v(h.plugin, h.id(key)) - level) > 1e-4) *wrong += fmt(" %s plays %.4f", key, h.bridge->engine_v(h.plugin, h.id(key)));
  }
  return a;
}
bool host_turns(int size, std::string& what) {
  int morphing = 0;
  std::string deaf, wrong, blocks;
  for (int i = 0; i < size; ++i) {
    Host h;
    Patch p;
    p.preset = i;
    put(h, p);
    const std::string text = document(h);
    if (text.find("\"morph.on\": 1") == std::string::npos) continue;
    ++morphing;
    for (const auto& [x, y] : {std::pair(0.0, 0.0), std::pair(0.35, 0.62)}) {
      Host still, moved, again;
      still.load(text), moved.load(text), again.load(text);
      std::string here;
      const Audio a = turned(still, x, y, -1, kBlock), b = turned(moved, x, y, 0.25, kBlock, &here);
      if (same(a, b)) deaf += fmt(" %d", i);
      if (!here.empty()) wrong += fmt(" [%d at %.2f:%s]", i, x, here.substr(0, 90).c_str());
      if (!same(b, turned(again, x, y, 0.25, 97))) blocks += fmt(" %d", i);
    }
  }
  what = fmt("%d sounds with the morph on, at a corner and inside the pad", morphing) + (deaf.empty() ? "" : "; not heard in" + deaf) +
         (wrong.empty() ? "" : "; not the value asked for:" + wrong.substr(0, 400)) + (blocks.empty() ? "" : "; another sound at blocks of 97:" + blocks);
  return morphing > 0 && deaf.empty() && wrong.empty() && blocks.empty();
}

int SOUND_PROBE_MAIN(int argc, char** argv) {
  const std::string mode = argc > 1 ? argv[1] : "";
  if (argc == 5 && mode == "--save") {
    if (!open_factory(argv[2])) return 2;
    Host h;
    if (!std::strcmp(argv[3], "everything")) {
      everything(h);
    } else {
      if (!put(h, patch_of(h, argv[3]))) return 2;
      h.activate();
      work_on(h, true);
    }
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
  audio_thread = pthread_self();
  if (argc == 5 && mode == "--scope") {
    if (!open_factory(argv[2])) return 2;
    check_scope(argv[3], argv[4]);
    check_start();
    std::printf(failures ? "sound probe, scope: RED, %d failed\n" : "sound probe, scope: GREEN\n", failures);
    return failures ? 1 : 0;
  }
  if ((argc == 3 || argc == 8) && mode == "--tables") {
    if (!open_factory(argv[2])) return 2;
    check_tables(argv[2], argc == 8 ? argv + 3 : nullptr);
    std::printf(failures ? "sound probe, tables: RED, %d failed\n" : "sound probe, tables: GREEN\n", failures);
    return failures ? 1 : 0;
  }
  if ((argc == 3 || argc == 4) && mode == "--host") {
    if (!open_factory(argv[2])) return 2;
    int size = 0;
    { Host h; size = bank_size(h); }
    std::string what;
    const bool heard_all = host_turns(size, what);
    say("host", heard_all, "the host's level knobs", what);
    if (argc == 4) {
      if (!open_factory(argv[3])) return 2;
      const bool missed = !host_turns(size, what);
      say("host", missed, "control: a build that refuses them", what.substr(0, 200));
    }
    std::printf(failures ? "sound probe, host: RED, %d failed\n" : "sound probe, host: GREEN\n", failures);
    return failures ? 1 : 0;
  }
  if ((argc != 2 && argc != 11) || !open_factory(argv[1])) { std::fprintf(stderr, "usage: sound_probe <clap> [<9 must-fail builds>]\n"); return 2; }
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
    if (i == 1) first = text;   // Test 1: effects and routes, where Init has none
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
    for (int preset : {1, 8, 25, size - 1}) {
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
      double third = 0;
      b.params->get_value(b.plugin, b.id("osc3.on"), &third);
      if (!morph) {   // the last is a demo, whose morph is on: the host's edit is its corner's
        Events off;
        off.param(b.id("osc3.on"), 0);
        std::vector<float> l(kBlock), r(kBlock);
        b.process(off, l.data(), r.data(), kBlock);
        say("work", third == 1 && !same(x, heard(b)), what, "control: Osc 3 is part of what came back");
      }
      say("work", saved == text || saved[0] != '{', what, saved[0] == '{' ? "the host gets that text" : "this build gives a host the older text");
    }

  {
    Host a, b, c;
    everything(a);
    for (const char* osc : {"osc1", "osc2", "osc3"}) {
      Host without;
      without.load(document(a)), without.activate();
      for (int k = 0; k < 4; ++k) page(without, fmt("\"type\":\"corner\",\"index\":%d,\"values\":{\"%s.on\":0}", k, osc));
      Host with;
      with.load(document(a)), with.activate();
      silence(with, 0.1), silence(without, 0.1);
      say("work", !same(heard(with), heard(without)), "every part at once", fmt("control: %s is heard in it", osc));
    }
    const std::string text = document(a);
    const bool loads = b.load(text) && c.load(document(b)) && document(c) == text;
    const Audio x = heard(a), y = heard(b), z = heard(c);
    bool alike = true;
    for (const std::uint32_t block : {64u, 97u, 1024u}) {
      c.deactivate(), c.activate();
      alike = same(x, play(c, kChord, block)) && alike;
    }
    int routes = 0;
    for (std::size_t at = 0; (at = text.find("\"target\": \"fx/", at)) != std::string::npos; ++at) ++routes;
    say("work", loads && routes == 4, "every part at once", fmt("reloaded and duplicated: the same text, %zu bytes, %d routes onto effects", text.size(), routes));
    say("work", same(x, y) && same(x, z) && alike && peak_of(x) > 0.0005 && x.trip.empty(), "every part at once", fmt("the same samples, reloaded, duplicated and at three more block sizes (first difference %ld), peak %.3f", first_difference(x, y), peak_of(x)));
  }

  // A change of preset still on its way: the save is that preset's document.
  for (int to : {6, size - 1}) {
    Host a, b;
    Patch p;
    p.preset = 1;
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
      p.preset = 4;
      put(h, p);
      if (document(h).find("made-up") != std::string::npos) all = false, what += " (still there after another preset)";
      return all;
    };
    std::string what;
    const bool all = kept(what);
    say("kept", all, "a made-up effect, key, table and member, loaded and saved", all ? "all there, and gone once another preset is loaded" : "missing:" + what);
    if (argc == 11) {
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
    p.preset = 13;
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
    p.preset = 5;   // Test 5: dry, as a text that old says of every effect
    put(a, p);
    double at = 0;
    const int level = int(a.id("osc1.level"));
    a.params->get_value(a.plugin, a.id("osc1.level"), &at);
    Events e;
    e.param(clap_id(level), 0.33);
    a.activate();
    std::vector<float> l(kBlock), r(kBlock);
    a.process(e, l.data(), r.data(), kBlock);
    const bool loads = b.load(fmt("horde-engine-preview 2\npreset %d\n%d 0.33\n", 999 + p.preset, level));
    say("old text", loads && document(a) == document(b) && same(heard(a), heard(b)), "a build before the document", loads ? "restored: the same sound as that preset with that edit" : "refused");
  }

  {
    std::string turned_what;
    const bool heard_all = host_turns(size, turned_what);
    say("host", heard_all, "the host's level knobs", turned_what);
  }
  check_tables(argv[1], argc == 11 ? argv + 6 : nullptr);

  // One document over three running presets whose own rows, routes and glide all differ.
  {
    const std::string text = routed(first);   // the older form, whose velocity amounts are the corner's own rows
    bool alike = false, twin = false;
    const Audio a = over_three(argv[1], text, alike);
    say("over", alike && peak_of(a) > 0.001, "a sound with both routes and a spring, over three running presets", "the same samples");
    say("over", !same(a, over(1, first)), "control", "without those routes and that glide it reads as different");
    bool as_table = false;
    const Audio now = over_three(argv[1], routed(first, false), as_table);
    say("over", as_table && same(a, now), "the same routes as the document writes them now", fmt("%.1f dB from the older form's", difference_db(a, now)));
    for (int k = 2; k < 5 && argc == 11; ++k) {
      (void)over_three(argv[k], text, twin);
      say("over", !twin, "control: that part read from the bank entry", argv[k]);
    }
  }
  std::printf(failures ? "sound probe: RED, %d failed\n" : "sound probe: GREEN\n", failures);
  return failures ? 1 : 0;
}
