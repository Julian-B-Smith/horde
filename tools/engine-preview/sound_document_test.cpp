// The saved sound's test (sound_document.h, preset_library.h), host-free. tools/sound_document_check.py builds and runs
// it: once under the address and undefined-behaviour sanitizers, and once per must-fail plant.
//   sound_document_test <scratch folder> [plant number]
// Prints FAIL lines and exits 1; the comparison below is written from the struct, not from the writer, so a value the
// writer and the reader both forget is still seen.
#include <unistd.h>

#include <cmath>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <limits>

#include "mod_patch.h"
#include "preset_library.h"
#include "preset_session.h"
#include "utf8.h"

using namespace preview::sound;
namespace fs = std::filesystem;

namespace {

int g_fails = 0;
std::map<std::string, int> g_said;   // per tag, so one check's thousand lines can't hide another's one
void check(bool ok, const char* tag, const std::string& what) {
  if (ok) return;
  ++g_fails;
  if (++g_said[tag] <= 10) std::printf("FAIL [%s] %s\n", tag, what.c_str());
}

struct Rng {   // mulberry32: the same documents every run
  std::uint32_t a;
  std::uint32_t next() {
    std::uint32_t t = a += 0x6D2B79F5u;
    t = (t ^ (t >> 15)) * (t | 1);
    t ^= t + (t ^ (t >> 7)) * (t | 61);
    return t ^ (t >> 14);
  }
  int below(int n) { return int(next() % std::uint32_t(n)); }
  double unit() { return (double(next()) * 4294967296.0 + double(next())) / 18446744073709551616.0; }   // every bit used
  std::string word() {
    static const char* const bits[] = {"glass", " ", "\"", "\\", "\n", "\t", "\x01", "é", "音", "🎛", "/", "{", "a", "Z9", "\xF0\x9F\x8E\xB9"};
    std::string s;
    for (int n = below(6); n >= 0; --n) s += bits[below(15)];
    return s;
  }
};

// The size of the real thing: about 60 keys no corner holds and 200 a corner does.
Schema schema_of(int shared, int cornered) {
  Schema s;
  for (int i = 0; i < shared + cornered; ++i) {
    Key k;
    k.per_corner = i >= shared;
    k.name = (k.per_corner ? "osc" + std::to_string(1 + i % 3) + ".row" : "voice.row") + std::to_string(i);
    if (i % 5 == 1) { k.steps = 4; k.options = {"off", "saw", "FM free", "quote\"d"}; k.def = 1.0 / 3; }
    else if (i % 5 == 2) { k.steps = 16; k.first = 1; k.def = 7.0 / 15; }
    else if (i % 5 == 3 && !k.per_corner) { k.lo = 0; k.hi = 5; k.def = 0.05; }   // seconds
    else k.def = 0.25;
    s.keys.push_back(k);
  }
  s.texts = {{"osc1.ratios", "1"}, {"osc2.ratios", "1"}};
  s.table_slots = {{"osc1", {"Basic", "t0", "", {}}}, {"osc2", {"Basic", "t0", "", {}}}, {"osc3", {"Basic", "t0", "", {}}}};
  s.tables = {{"Basic", "t0", "", {}}, {"Glass Choir", "t1", "", {}}, {"Reed", "t2", "", {}}};
  return s;
}

double value_for(Rng& r, const Key& k) {
  if (k.steps > 1 && r.below(8)) return double(r.below(k.steps)) / double(k.steps - 1);
  if (!r.below(20)) return r.below(2) ? k.lo : k.hi;
  if (!r.below(40)) return 5e-324;
  return k.lo + (k.hi - k.lo) * r.unit();
}
double loose(Rng& r) { return (r.unit() - 0.5) * std::pow(10.0, r.below(40) - 20); }
Unknown unknown_for(Rng& r) {
  if (r.below(3)) return {};
  return {{"later." + std::to_string(r.below(1000)), "{\"deep\":[1,2.50,\"x\\n\",null,true]}"}, {"z later", "-0.10e+3"}};
}
std::map<std::string, RackValue> rack_values(Rng& r, int n) {
  std::map<std::string, RackValue> out;
  for (int i = 0; i < n; ++i) out["filter.key" + std::to_string(i)] = {loose(r), r.below(5) ? r.unit() : NAN};
  return out;
}

Sound random_sound(Rng& r, const Schema& schema, bool full = false) {
  Sound s = defaults(schema);
  s.name = r.word(); s.author = r.word(); s.preset = r.word();
  s.unknown = unknown_for(r); s.unknown_patch = unknown_for(r); s.unknown_morph = unknown_for(r);
  for (const Key& k : schema.keys)
    if (!k.per_corner) s.patch[k.name] = value_for(r, k);
    else for (Corner& c : s.corners) c.params[k.name] = value_for(r, k);
  for (Corner& c : s.corners) {
    c.unknown = unknown_for(r); c.unknown_params = unknown_for(r); c.unknown_texts = unknown_for(r);
    for (auto& [name, text] : c.texts) text = r.word();
    for (auto& [slot, table] : c.tables) {
      const int t = r.below(4);
      table = t < 3 ? schema.tables[std::size_t(t)] : Table{"mine " + r.word(), "h" + std::to_string(r.next()), "{\"kind\":\"gen\",\"seed\":7}", unknown_for(r)};
    }
    for (int n = full ? 16 : r.below(6); n > 0; --n) c.routes.push_back({"env" + std::to_string(r.below(4)), "osc1.row60", loose(r), unknown_for(r)});
  }
  int points = 0;
  for (const Key& k : schema.keys) {
    if (!k.per_corner || (r.below(6) && !(full && points < 64))) continue;
    KeyMorph m;
    m.mode = r.below(3) == 0 ? "follow" : r.below(2) ? "quantum" : "exempt";
    m.count = 2 * r.below(3);
    for (int n = full ? 8 : r.below(9); n > 0 && points < 64; --n, ++points) m.points.push_back({r.unit(), r.unit(), r.unit()});
    m.locked = r.below(2);
    if (m.locked) for (double& d : m.lock) d = loose(r);
    m.unknown = unknown_for(r);
    s.morph[k.name] = m;
  }
  for (int n = full ? 8 : r.below(4); n > 0; --n) {
    RackSlot slot;
    slot.module = "module" + std::to_string(n); slot.version = "ab12"; slot.origin = r.word(); slot.slot = n;
    for (RackCorner& c : slot.corners) c = {r.below(2) == 1, rack_values(r, full ? 40 : r.below(12)), r.below(2) ? r.word() : "", unknown_for(r)};
    slot.device = rack_values(r, r.below(4));
    slot.unknown = unknown_for(r);
    s.rack.push_back(slot);
  }
  if (full || r.below(3)) s.mod = "{\"routes\":[" + number_text(loose(r)) + "],\"later\":{\"a\":[true,null,\"x\"]}}";   // text to this reader: mod_patch.h's
  for (int n = full ? 8 : r.below(5); n > 0; --n) s.macros.push_back({"macro" + std::to_string(n), r.word(), r.unit(), unknown_for(r)});
  return s;
}

// The first place two sounds differ, "" for none. Bits, not ==: -0 is not 0 here, and NaN is itself.
bool bits(double a, double b) { return std::memcmp(&a, &b, sizeof a) == 0 || (std::isnan(a) && std::isnan(b)); }
std::string diff(const Sound& a, const Sound& b) {
  const auto values = [](const auto& x, const auto& y, const std::string& at) -> std::string {
    if (x.size() != y.size()) return at + ": " + std::to_string(x.size()) + " values, then " + std::to_string(y.size());
    for (const auto& [k, v] : x) { const auto it = y.find(k); if (it == y.end() || !bits(v, it->second)) return at + "." + k; }
    return "";
  };
  const auto rack = [](const auto& x, const auto& y, const std::string& at) -> std::string {
    if (x.size() != y.size()) return at + ": how many";
    for (const auto& [k, v] : x) { const auto it = y.find(k); if (it == y.end() || !bits(v.units, it->second.units) || !bits(v.v, it->second.v)) return at + "." + k; }
    return "";
  };
  if (a.name != b.name || a.author != b.author || a.preset != b.preset) return "a name";
  if (a.mod != b.mod) return "mod";
  if (a.unknown != b.unknown || a.unknown_patch != b.unknown_patch || a.unknown_morph != b.unknown_morph) return "an unknown member";
  if (auto d = values(a.patch, b.patch, "patch"); !d.empty()) return d;
  for (int i = 0; i < 4; ++i) {
    const Corner &x = a.corners[i], &y = b.corners[i];
    const std::string at = "corner " + std::to_string(i);
    if (auto d = values(x.params, y.params, at); !d.empty()) return d;
    if (x.texts != y.texts) return at + " texts";
    if (x.unknown != y.unknown || x.unknown_params != y.unknown_params || x.unknown_texts != y.unknown_texts) return at + " unknown members";
    if (x.tables.size() != y.tables.size() || x.routes.size() != y.routes.size()) return at + " tables or routes";
    for (const auto& [slot, t] : x.tables) {
      const auto it = y.tables.find(slot);
      if (it == y.tables.end() || t.name != it->second.name || t.id != it->second.id || t.recipe != it->second.recipe || t.unknown != it->second.unknown) return at + " table " + slot;
    }
    for (std::size_t k = 0; k < x.routes.size(); ++k) {
      const Route &p = x.routes[k], &q = y.routes[k];
      if (p.source != q.source || p.target != q.target || !bits(p.depth, q.depth) || p.unknown != q.unknown) return at + " route " + std::to_string(k);
    }
  }
  if (a.morph.size() != b.morph.size() || a.rack.size() != b.rack.size() || a.macros.size() != b.macros.size()) return "how many morph keys, slots or macros";
  for (const auto& [k, x] : a.morph) {
    const auto it = b.morph.find(k);
    if (it == b.morph.end()) return "morph." + k;
    const KeyMorph& y = it->second;
    if (x.mode != y.mode || x.count != y.count || x.locked != y.locked || x.points.size() != y.points.size() || x.unknown != y.unknown) return "morph." + k;
    for (std::size_t i = 0; i < x.points.size(); ++i)
      if (!bits(x.points[i].x, y.points[i].x) || !bits(x.points[i].y, y.points[i].y) || !bits(x.points[i].v, y.points[i].v)) return "morph." + k + " point";
    for (int i = 0; i < 3; ++i) if (!bits(x.lock[i], y.lock[i])) return "morph." + k + " lock";
  }
  for (std::size_t n = 0; n < a.rack.size(); ++n) {
    const RackSlot &x = a.rack[n], &y = b.rack[n];
    if (x.module != y.module || x.version != y.version || x.origin != y.origin || x.slot != y.slot || x.unknown != y.unknown) return "rack slot";
    if (auto d = rack(x.device, y.device, "rack device"); !d.empty()) return d;
    for (int c = 0; c < 4; ++c) {
      if (x.corners[c].on != y.corners[c].on || x.corners[c].chunk != y.corners[c].chunk || x.corners[c].unknown != y.corners[c].unknown) return "rack corner";
      if (auto d = rack(x.corners[c].keys, y.corners[c].keys, "rack keys"); !d.empty()) return d;
    }
  }
  for (std::size_t n = 0; n < a.macros.size(); ++n)
    if (a.macros[n].key != b.macros[n].key || a.macros[n].label != b.macros[n].label || !bits(a.macros[n].value, b.macros[n].value) || a.macros[n].unknown != b.macros[n].unknown) return "macro";
  return "";
}

std::string replaced(std::string s, const std::string& from, const std::string& to) {
  const std::size_t at = s.find(from);
  if (at == std::string::npos) { check(false, "test", "the document holds no `" + from + "` to change"); return s; }
  return s.replace(at, from.size(), to);
}

void round_trips(const Schema& schema) {
  Rng r{0x5EED};
  for (int i = 0; i < 500; ++i) {
    const Sound s = random_sound(r, schema);
    std::string text, again;
    Report wrote;
    check(write(s, schema, text, &wrote) && wrote.adjusted.empty() && wrote.defaulted.empty(), "round-trip", "a sound would not write whole");
    Sound back;
    const Report rep = read(text, schema, back);
    check(rep.ok, "round-trip", "refused: " + rep.error);
    if (!rep.ok) continue;
    const std::string d = diff(s, back);
    check(d.empty(), "round-trip", "document " + std::to_string(i) + " came back different at " + d);
    check(rep.defaulted.empty() && rep.adjusted.empty(), "round-trip", "a whole document needed a default or a correction");
    write(back, schema, again);
    check(text == again, "round-trip", "saving, loading and saving again changed the text");
  }
}

void damage(const Schema& schema) {
  Rng r{77};
  Sound s = random_sound(r, schema);
  s.morph["osc1.row60"] = {"quantum", 2, {{0.5, 0.5, 0.25}}, true, {1, 2, 3}, {}};
  s.rack.clear();
  std::string text;
  write(s, schema, text);
  const Sound before = random_sound(r, schema);
  const auto refused = [&](const std::string& bad, const std::string& what) {
    Sound out = before;
    const Report rep = read(bad, schema, out);
    check(!rep.ok && !rep.error.empty(), "damage", what + " was accepted");
    check(diff(before, out).empty(), "damage", what + " was half applied: " + diff(before, out));
  };
  for (std::size_t n = 0; n < text.size() - 1; n += 1 + text.size() / 300) refused(text.substr(0, n), "a file cut at byte " + std::to_string(n));
  refused(text.substr(0, text.size() - 2), "a file without its last brace");
  refused(text + "x", "text after the end");
  refused(replaced(text, "\"version\": 1", "\"version\": 2"), "a newer version");
  refused(replaced(text, "\"version\": 1", "\"version\": 0"), "version 0");
  refused(replaced(text, "\"version\": 1", "\"version\": \"1\""), "a version that is a text");
  refused(replaced(text, "\"version\": 1,", ""), "no version");
  refused(replaced(text, "horde-sound", "other-synth"), "another format");
  refused(replaced(text, "\"voice.row0\": ", "\"voice.row0\": true, \"x\": "), "true for a number");
  refused(replaced(text, "\"voice.row0\": ", "\"voice.row0\": NaN, \"x\": "), "NaN");
  refused(replaced(text, "\"voice.row0\": ", "\"voice.row0\": 1e999, \"x\": "), "a number past double");
  refused(replaced(text, "\"voice.row0\": ", "\"voice.row0\": 0.5, \"voice.row0\": "), "a key given twice");
  refused(replaced(text, "\"macros\": [", "\"macros\": 3, \"x\": ["), "a number for a list, last in the file");
  refused(replaced(text, "\"macros\": [", "\"mod\": 3, \"macros\": ["), "a number for the modulation");
  refused(replaced(text, "\"lock\": [1, 2, 3]", "\"lock\": [1, 2]"), "a lock of two");
  refused("{\"format\": \"horde-sound\", \"version\": 1, \"corners\": [{}, {}, {}]}", "three corners");
  refused(text + std::string(kMaxBytes, ' '), "an oversized file");
  refused(std::string(100000, '['), "deep nesting");
  refused("", "an empty file");
  refused("horde-engine-preview 2\npreset 3\n", "the old format");
}

void gentle(const Schema& schema) {
  Rng r{5};
  std::string text, again;
  Sound out;
  // Everything missing but the four corners: every key at its named default, each said once and not four times.
  Report rep = read("{\"format\":\"horde-sound\",\"version\":1,\"corners\":[{},{},{},{}]}", schema, out);
  check(rep.ok && diff(out, defaults(schema)).empty(), "defaults", "an empty sound is not the defaults");
  check(rep.defaulted.list.size() == schema.keys.size() + schema.texts.size() + schema.table_slots.size(), "defaults", "said " + std::to_string(rep.defaulted.list.size()) + " times");
  check(rep.defaulted.list.at(1) == "patch.voice.row1 = \"saw\"", "defaults", "says: " + rep.defaulted.list.at(1));

  // A key and an option from a newer build of the same version.
  Sound s = defaults(schema);
  write(s, schema, text);
  std::string newer = text;
  for (std::size_t at = 0; (at = newer.find("\"params\": {", at)) != std::string::npos; at += 40) newer.insert(at + 11, "\"osc9.new\": [1.50, {\"a\": 2}],");
  newer = replaced(replaced(newer, "\"voice.row1\": \"saw\"", "\"voice.row1\": \"granular\""), "\"voice.row0\": 0.25", "\"voice.row0\": 1.5");
  rep = read(newer, schema, out);
  check(rep.ok && rep.unknown.list == std::vector<std::string>{"params.osc9.new"}, "unknown", "an unknown key in four corners is not said once");
  check(rep.adjusted.list.size() == 2 && out.patch["voice.row1"] == 1.0 / 3 && out.patch["voice.row0"] == 1, "unknown", "an unknown option or a value out of range is not said and corrected");
  write(out, schema, again);
  std::size_t kept = 0;
  for (std::size_t at = 0; (at = again.find("\"osc9.new\": [1.50,{\"a\":2}]", at)) != std::string::npos; ++at) ++kept;
  check(kept == 4, "unknown", "an unknown key was kept in " + std::to_string(kept) + " corners of 4");

  // Tables: by id though renamed, a changed one of the same name, one nobody has.
  s.corners[1].tables["osc1"] = {"Glass Choir (old name)", "t1", "", {}};
  s.corners[1].tables["osc2"] = {"Reed", "other", "", {}};
  s.corners[2].tables["osc3"] = {"My Bells", "h9", "{\"kind\":\"gen\"}", {}};
  write(s, schema, text);
  rep = read(text, schema, out);
  check(rep.tables.list.size() == 2 && rep.tables.list[0].find("corner B osc2: table \"Reed\"") == 0 &&
        rep.tables.list[1].find("corner C osc3: table \"My Bells\" (h9) is not in this build") == 0, "tables", "a missing table is not named");
  check(diff(s, out).empty(), "tables", "a missing table's reference was not kept");

  // A table saved as its place in the list, as oscillator 3's was until 2026-12-31: the table it named, and past the list
  // the last. A document that names one holds to it.
  s = defaults(schema);
  write(s, schema, text);
  const auto numbered = [&](const std::string& table, int n) {   // corner A: no `table` member, or the one given, and the number
    const std::string named = "\"osc3\": {";
    std::string old = replaced(text, "\"params\": {", "\"params\": {\"osc3\": " + std::to_string(n) + ", ");
    const std::size_t at = old.find(named), end = old.find('}', at);
    return at == std::string::npos ? std::string() : table.empty() ? old.replace(at, end + 1 - at, "\"other\": {\"name\": \"Basic\", \"id\": \"t0\"}") : old;
  };
  rep = read(numbered("", 2), schema, out);
  const bool third = rep.ok && out.corners[0].tables["osc3"].id == "t2" && out.corners[1].tables["osc3"].id == "t0" && rep.defaulted.empty() && rep.unknown.empty();
  rep = read(numbered("", 9), schema, out);
  check(third && rep.ok && out.corners[0].tables["osc3"].id == "t2", "numbered", "a table saved as its place in the list is not the one it named");
  rep = read(numbered("kept", 2), schema, out);
  check(rep.ok && out.corners[0].tables["osc3"].id == "t0", "numbered", "a table's old place overrides its name");

  // A stepped value keeps its meaning when the list of options grows; its v would not.
  Schema grown = schema;
  for (Key& k : grown.keys) {
    if (k.steps == 4) { k.options.push_back("wavetable"); k.steps = 5; k.def = 0.25; }
    if (k.steps == 16) k.steps = 32, k.def = 7.0 / 31;
  }
  rep = read(text, grown, out);
  check(rep.ok && out.patch["voice.row1"] == 0.25 && out.patch["voice.row2"] == 7.0 / 31 && rep.adjusted.empty(), "options", "a grown option list moved a saved value");

  // A value that is not a number is left out and named; the rest is saved, and it loads.
  s = random_sound(r, schema);
  s.patch["voice.row0"] = NAN;
  s.corners[3].params["osc1.row60"] = std::numeric_limits<double>::infinity();
  s.morph["osc1.row60"] = {"quantum", 0, {{NAN, 0, 0}}, true, {0, NAN, 0}, {}};
  s.corners[0].tables["osc1"].recipe = "{broken";
  check(write(s, schema, text, &rep) && rep.adjusted.list.size() == 5, "not-a-number", "said " + std::to_string(rep.adjusted.list.size()) + " times, not 5");
  rep = read(text, schema, out);
  check(rep.ok && out.patch["voice.row0"] == 0.25 && out.morph["osc1.row60"].mode == "quantum", "not-a-number", "the rest of the sound was lost: " + rep.error);

  // MO-21: too long a list loads as none, said; the rest loads (ADR-418 H5).
  s = defaults(schema);
  s.morph["osc1.row60"].points.assign(9, {0.5, 0.5, 0.5});
  check(write(s, schema, text, &rep) && rep.adjusted.list == std::vector<std::string>{"morph.osc1.row60.points: 9 points, at most 8; none loaded"}, "honest", "nine points saved as if they would load");
  rep = read(text, schema, out);
  check(rep.ok && out.morph["osc1.row60"].points.empty() && rep.adjusted.list.size() == 1, "points", "nine points did not load as none");
  // A save that will load as another sound says so as it is written, in the words the load will use.
  s = defaults(schema);
  s.patch.erase("voice.row0");
  s.corners[2].params.erase("osc1.row60");
  s.patch["voice.row5"] = 1.5;
  s.corners[1].texts["osc1.ratios"].assign(600, '1');
  check(write(s, schema, text, &rep) && rep.ok && rep.defaulted.list == std::vector<std::string>{"patch.voice.row0 = 0.25", "params.osc1.row60 = 0.25"}, "honest", "a key the capture forgot was not said");
  check(rep.adjusted.list == std::vector<std::string>{"patch.voice.row5: 1.5 is out of range; 1 instead", "texts.osc1.ratios: longer than 512 bytes; \"1\" instead"}, "honest", "a value the load will change was not said");
  s = defaults(schema);
  s.patch["osc1.row60"] = 0.5;   // a corner's key, in the wrong place
  s.morph["voice.row0"].mode = "quantum";
  check(write(s, schema, text, &rep) && rep.adjusted.list.size() == 2, "honest", "a value put where no load looks for it was not said");
  Schema twins = schema;
  for (Key& k : twins.keys) if (k.name == "voice.row1") k.options[3] = k.options[2];
  s = defaults(twins);
  s.patch["voice.row1"] = 1;
  check(write(s, twins, text, &rep) && read(text, twins, out).ok && out.patch["voice.row1"] == 1, "options", "the second of two options with one name came back as the first");
  // Whatever write() gives out, read() takes: a recipe as deep as one may be, a slot with no name, a kept member that
  // has a written one's name.
  s = defaults(schema);
  for (const int depth : {33, 34}) {
    s.corners[0].tables["osc1"].recipe = std::string(std::size_t(depth), '[') + std::string(std::size_t(depth), ']');
    check(write(s, schema, text, &rep) && rep.adjusted.list.size() == (depth > 33 ? 1u : 0u) && read(text, schema, out).ok, "readable", "a recipe " + std::to_string(depth) + " deep: " + rep.error);
  }
  s = defaults(schema);
  s.rack.resize(1);
  check(write(s, schema, text, &rep) && rep.adjusted.list.size() == 1 && read(text, schema, out).ok && out.rack.empty(), "readable", "a slot with no module spoils the save");
  s = defaults(schema);
  s.unknown_patch = {{"voice.row0", "1"}};
  text = "kept";
  check(!write(s, schema, text, &rep) && text == "kept" && !rep.error.empty(), "readable", "a save no load would take was given out");
  s = defaults(schema);
  s.name.assign(kMaxBytes, 'x');
  text = "kept";
  check(!write(s, schema, text, &rep) && text == "kept" && !rep.error.empty(), "oversize", "a save no load would take was written");
}

// A document through a build that hosts only `filter` and `echo` (both on or off, always captured): what it can't play
// is in its next save, where it was.
void carried(const Schema& schema) {
  const auto slot = [](const std::string& module, const std::string& key, double units) {
    RackSlot r;
    r.module = module;
    for (RackCorner& c : r.corners) c.on = true, c.keys[key] = {units, 0.5};
    return r;
  };
  Sound applied = defaults(schema);
  applied.rack = {slot("newer", "a", 1), slot("filter", "cut", 100), slot("newer", "a", 2), slot("newest", "b", 3), slot("echo", "time", 4)};
  applied.rack[1].corners[2].keys["later"] = {7, 0.25};
  applied.rack[1].corners[2].chunk = "opaque";
  applied.rack[1].corners[2].unknown = {{"x", "1"}};
  applied.rack[1].device["quality"] = {2, 1};
  applied.rack[1].unknown = {{"y", "2"}};
  Sound now = applied;   // the user moved the filter's cut, then saved
  now.rack = {slot("filter", "cut", 200), slot("echo", "time", 4)};
  Sound want = applied;
  for (RackCorner& c : want.rack[1].corners) c.keys["cut"].units = 200;
  carry_rack(applied, now);
  check(diff(want, now).empty(), "carried", "an effect or a key this build lacks did not survive a save: " + diff(want, now));
  std::string text;
  Sound back;
  check(write(now, schema, text) && read(text, schema, back).ok && diff(want, back).empty(), "carried", "the carried rack does not save and load");
  now.rack = {slot("filter", "cut", 200)};
  carry_rack(defaults(schema), now);
  check(now.rack.size() == 1, "carried", "a document with no rack added a slot");
}

// The migration chain, before there is a version 2: a build whose version is 3 reads a version-1 text through two hooks.
void migrations(const Schema& schema) {
  Sound s = defaults(schema), out;
  s.patch["voice.row0"] = 0.125;
  std::string text;
  write(s, schema, text);
  Schema later = schema;
  later.keys[0].name = "voice.renamed";
  const std::vector<Migration> chain = {
      [](Json& d, std::string&) { for (auto& m : d.find("patch")->members) if (m.first == "voice.row0") m.first = "voice.second"; return true; },
      [](Json& d, std::string& why) {
        for (auto& m : d.find("patch")->members) if (m.first == "voice.second") { m.first = "voice.renamed"; return true; }
        why = "no voice.second";
        return false;
      }};
  Report rep = read(text, later, out, chain);
  check(rep.ok && rep.version == 1 && out.patch["voice.renamed"] == 0.125 && rep.defaulted.empty() && rep.unknown.empty(), "migration", "version 1 did not reach version 3");
  const Sound before = out;
  rep = read(replaced(text, "\"version\": 1", "\"version\": 2"), later, out, chain);   // its second hook finds nothing to rename
  check(!rep.ok && rep.error == "no voice.second" && diff(before, out).empty(), "migration", "a failed migration was applied");
}

// The fault this format removes. A bank as {preset -> values}; the old save is the differences from its preset.
void bank_change(const Schema& schema) {
  Rng r{11};
  std::vector<Sound> bank, revoiced;
  for (int i = 0; i < 4; ++i) bank.push_back(random_sound(r, schema));
  revoiced = {random_sound(r, schema), bank[2], bank[0], bank[1]};   // one new, the rest moved along
  Sound mine = bank[1];
  mine.patch["voice.row0"] = 0.75;
  mine.preset = "Preset 1";
  std::map<std::string, double> old_save;
  for (const auto& [k, v] : mine.patch) if (!bits(v, bank[1].patch[k])) old_save[k] = v;
  const auto old_load = [&](const std::vector<Sound>& b) { Sound s = mine; s.patch = b[1].patch; for (const auto& [k, v] : old_save) s.patch[k] = v; return s; };
  check(diff(mine, old_load(bank)).empty(), "bank", "control: the old format reads back against its own bank");
  check(!diff(mine, old_load(revoiced)).empty(), "bank", "control: the old format did not move with the bank, so this test sees nothing");

  std::string text;
  write(mine, schema, text);
  Schema moved = schema;   // the new bank's build also has new defaults and different tables
  for (Key& k : moved.keys) if (!k.steps) k.def = 0.9;
  moved.table_slots[0].second = {"Reed", "t2", "", {}};
  Sound out;
  const Report rep = read(text, moved, out);
  check(rep.ok && diff(mine, out).empty(), "bank", "a save moved with the bank or the defaults at " + diff(mine, out));
}

void fuzz(int rounds) {
  const Schema schema = schema_of(5, 7);
  Rng r{0xF022};
  int accepted = 0, worst_ms = 0;
  std::vector<std::string> seeds;
  for (int i = 0; i < 24; ++i) { std::string t; Sound s = random_sound(r, schema); if (s.rack.size() > 1) s.rack.resize(1); write(s, schema, t); seeds.push_back(t); }
  static const char* const junk[] = {"1e999", "NaN", "-", "null", "[", "]", "{", "}", "\"", "\\u", "\\ud800", ",", ":", "[[[[[[[[", "1e-400", "\xFF\xFE", "9223372036854775808", "true", "\"version\": 1,"};
  const Sound before = random_sound(r, schema);
  for (int i = 0; i < rounds; ++i) {
    std::string t = seeds[std::size_t(r.below(24))];
    for (int n = 1 + r.below(3); n > 0; --n) {
      const std::size_t at = r.next() % (t.size() + 1);
      switch (r.below(6)) {
        case 0: if (at < t.size()) t[at] = char(r.next()); break;
        case 1: t.resize(at); break;
        case 2: t.erase(at, std::size_t(r.below(40))); break;
        case 3: t.insert(at, junk[r.below(int(sizeof junk / sizeof junk[0]))]); break;
        case 4: { const std::string& o = seeds[std::size_t(r.below(24))]; t.insert(at, o.substr(r.next() % o.size(), std::size_t(r.below(200)))); break; }
        default: { std::size_t d = t.find_first_of("0123456789", at); if (d != std::string::npos) t.replace(d, 1, junk[r.below(5)]); }
      }
    }
    Sound out = before;
    const Report rep = read(t, schema, out);
    if (!rep.ok) { check(!rep.error.empty() && diff(before, out).empty(), "fuzz", "a refused text changed the sound"); continue; }
    ++accepted;
    std::string once, twice;
    Sound back;
    for (const auto& [k, v] : out.patch) check(std::isfinite(v), "fuzz", k + " is not a number");
    check(write(out, schema, once) && read(once, schema, back).ok && write(back, schema, twice) && once == twice && diff(out, back).empty(), "fuzz", "an accepted text does not save and load again");
  }
  // Shapes that could be slow rather than wrong: each as large as a text may be.
  for (const char* unit : {"\"k%d\":0,", "[],", "{},", "0,"}) {
    std::string t = unit[0] == '"' ? "{" : "[";
    char b[32];
    for (int i = 0; t.size() < kMaxBytes - 40; ++i) { std::snprintf(b, sizeof b, unit, i); t += b; }
    if (unit[0] == '"') t += "\"format\":\"horde-sound\",\"version\":1,\"corners\":[{},{},{},{}]}";
    else t.back() = ']';
    const auto from = std::chrono::steady_clock::now();
    Sound out;
    read(t, schema, out);
    worst_ms = std::max(worst_ms, int(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - from).count()));
  }
  check(accepted > rounds / 100 && accepted < rounds, "fuzz", "the fuzz reaches only one side: " + std::to_string(accepted) + " accepted");
  check(worst_ms < 5000, "fuzz", "a megabyte of junk took " + std::to_string(worst_ms) + " ms");
  std::printf("fuzz: %d damaged texts, %d still readable, none crashed; the slowest megabyte of junk took %d ms\n", rounds, accepted, worst_ms);
}

void library(const Schema& schema, const fs::path& scratch) {
  using R = PresetLibrary::Result;
  const fs::path root = scratch / "presets";
  fs::remove_all(root);
  PresetLibrary lib(root);
  Report rep;
  std::string why;
  Rng r{3};
  Sound a = random_sound(r, schema), b = random_sound(r, schema), out;
  a.name = b.name = "Pan flûte 音";
  check(lib.list().empty(), "library", "a folder that isn't there lists something");
  check(lib.save(a, schema, false, rep) == R::Ok && rep.ok, "library", "save: " + rep.error);
  check(lib.save(b, schema, false, rep) == R::Exists && !rep.error.empty(), "library", "a second save of one name was not refused");
  check(lib.load(a.name, schema, out, rep) == R::Ok && diff(a, out).empty(), "library", "the first preset was replaced or changed: " + rep.error);
  check(lib.save(b, schema, true, rep) == R::Ok && lib.load(a.name, schema, out, rep) == R::Ok && diff(b, out).empty(), "library", "a replace that was asked for did not happen");
  a.name = "Bass";
  lib.save(a, schema, false, rep);
  check(lib.list() == std::vector<std::string>{"Bass", "Pan flûte 音"}, "library", "the list is not the two presets");
  check(lib.rename("Bass", "Pan flûte 音", why) == R::Exists && lib.list().size() == 2, "library", "a rename went over another preset");
  check(lib.rename("Bass", "bass", why) == R::Ok && lib.rename("bass", "Deep bass", why) == R::Ok, "library", "rename: " + why);
  check(lib.load("Deep bass", schema, out, rep) == R::Ok && out.name == "Deep bass", "library", "a renamed preset has its old name");
  check(lib.rename("nobody", "x", why) == R::NotFound && lib.load("nobody", schema, out, rep) == R::NotFound, "library", "a missing preset is not said");
  for (const char* name : {"", "../up", "a/b", ".hidden", "tab\t", "end.", "C:x"}) {
    a.name = name;
    check(lib.save(a, schema, false, rep) == R::BadName && lib.rename("Deep bass", name, why) == R::BadName, "library", std::string("took the name `") + name + "`");
  }
  // A save that stopped between its link and its remove: the temporary file and the finished preset are one file.
  Sound mine = random_sound(r, schema), other = random_sound(r, schema);
  mine.name = "Mine", other.name = "Other";
  lib.save(mine, schema, false, rep);
  fs::create_hard_link(root / "Mine.horde", root / (".saving-" + std::to_string(getpid()) + ".tmp"));
  check(lib.save(other, schema, false, rep) == R::Ok && lib.load("Mine", schema, out, rep) == R::Ok && diff(mine, out).empty(), "leftover", "a save wrote over another preset through a leftover temporary file");
  check(lib.load("Other", schema, out, rep) == R::Ok && diff(other, out).empty(), "leftover", "the save beside a leftover is not whole: " + rep.error);
  // A rename that stopped at the same point: one file, two names. Asked for again, it finishes.
  fs::create_hard_link(root / "Other.horde", root / "Moved.horde");
  check(lib.rename("Other", "Moved", why) == R::Ok && lib.list() == std::vector<std::string>{"Deep bass", "Mine", "Moved", "Pan flûte 音"}, "leftover", "a renamed preset is still listed under its old name");
  check(lib.load("Moved", schema, out, rep) == R::Ok && out.author == other.author, "leftover", "finishing a rename lost the preset");
  if (std::FILE* f = std::fopen((root / "Broken.horde").c_str(), "wb")) { std::fputs("{\"format\": \"horde-sound\"", f); std::fclose(f); }
  const Sound before = out;
  check(lib.load("Broken", schema, out, rep) == R::Failed && diff(before, out).empty() && !rep.error.empty(), "library", "a broken file was loaded");
  if (geteuid() != 0) {   // a save that fails part way leaves the old preset: here nothing new can be made in the folder
    fs::permissions(root, fs::perms::owner_read | fs::perms::owner_exec);
    a.name = "Deep bass";
    a.author = "someone else";
    const R got = lib.save(a, schema, true, rep);
    fs::permissions(root, fs::perms::owner_all);
    check(got == R::Failed, "library", "a save into a folder that can't be written to said it worked");
    check(lib.load("Deep bass", schema, out, rep) == R::Ok && out.author != "someone else", "library", "a failed save changed the old preset");
  }
  // Deleting moves; two of one name both stay; a star belongs to a preset that is there.
  check(lib.set_favourite("Mine", true, why) == R::Ok && lib.favourite("Mine") && lib.rename("Mine", "Ours", why) == R::Ok && lib.favourite("Ours") && !lib.favourite("Mine"), "library", "a rename lost its star");
  check(lib.set_favourite("nobody", true, why) == R::NotFound && lib.set_favourite("../x", true, why) == R::BadName, "library", "a star without a preset");
  check(lib.remove("Ours", why) == R::Ok && lib.load("Ours", schema, out, rep) == R::NotFound && !lib.favourite("Ours"), "library", "a deleted preset is still there");
  check(lib.trash() == std::vector<std::string>{"Ours"}, "library", "a deleted preset is not in the Trash folder");
  other.name = "Ours";
  check(lib.save(other, schema, false, rep) == R::Ok && lib.restore("Ours", why) == R::Exists, "library", "a restore went over another preset");
  check(lib.remove("Ours", why) == R::Ok && lib.trash() == std::vector<std::string>{"Ours", "Ours (2)"}, "library", "the second deleted preset of a name");
  check(lib.restore("Ours", why) == R::Ok && lib.load("Ours", schema, out, rep) == R::Ok && (mine.name = "Ours", diff(mine, out).empty()), "library", "a restored preset changed: " + why);
  check(lib.restore("nobody", why) == R::NotFound && lib.remove("nobody", why) == R::NotFound && lib.remove("../x", why) == R::BadName, "library", "a missing preset deleted or restored");
  const std::string longest(200, 'n'), over(201, 'n');
  other.name = longest;
  check(lib.save(other, schema, false, rep) == R::Ok && lib.remove(longest, why) == R::Ok && lib.save(other, schema, false, rep) == R::Ok && lib.remove(longest, why) == R::Ok, "library", "the longest name: " + why + rep.error);
  other.name = over;
  check(lib.save(other, schema, false, rep) == R::BadName, "library", "a name past the cap");
  if (std::FILE* f = std::fopen((root / "Newer.horde").c_str(), "wb")) { std::fputs("{\"format\":\"horde-sound\",\"version\":99}", f); std::fclose(f); }
  if (std::FILE* f = std::fopen((root / "Empty.horde").c_str(), "wb")) std::fclose(f);
  if (std::FILE* f = std::fopen((root / "Huge.horde").c_str(), "wb")) { const std::string junk(kMaxBytes + 9, '['); std::fwrite(junk.data(), 1, junk.size(), f); std::fclose(f); }
  for (int pass = 0; pass < 2; ++pass)   // read, then remembered
    for (const auto& e : lib.entries(schema)) {
      const bool bad = e.name == "Newer" || e.name == "Empty" || e.name == "Huge" || e.name == "Broken";
      check(e.readable != bad && e.why.empty() == e.readable, "library", e.name + (e.readable ? " is listed as readable" : " is listed as unreadable: " + e.why));
      if (e.name == "Newer") check(e.why.find("newer") != std::string::npos, "library", "a newer file is not called one: " + e.why);
    }
  // Names our own rule refuses: a preset somebody else named, and a second deleted one of the longest name.
  check(lib.restore(longest + " (2)", why) == R::Ok && lib.load(longest + " (2)", schema, out, rep) == R::Ok, "library", "the second deleted preset of the longest name can't be restored: " + why);
  fs::copy_file(root / "Deep bass.horde", root / "What?.horde");
  check(lib.load("What?", schema, out, rep) == R::Ok && lib.set_favourite("What?", true, why) == R::Ok && lib.favourite("What?"), "library", "a preset somebody else named: " + rep.error + why);
  check(lib.remove("What?", why) == R::Ok && lib.restore("What?", why) == R::Ok && lib.rename("What?", "What", why) == R::Ok && lib.load("What", schema, out, rep) == R::Ok, "library", "deleting and renaming a preset somebody else named: " + why);
  other.name = "Who?";
  check(lib.save(other, schema, true, rep) == R::BadName && lib.remove("Trash/Ours", why) == R::BadName, "library", "a name by no rule was taken");
  // One byte that is no text: WebKit would drop the whole list.
  if (std::FILE* f = std::fopen((root / "Latin.horde").c_str(), "wb")) {
    other.name = "Latin", other.author = "Jos\xE9";
    std::string text;
    write(other, schema, text);
    std::fwrite(text.data(), 1, text.size(), f), std::fclose(f);
    check(lib.load("Latin", schema, out, rep) == R::Failed && rep.error.find("UTF-8") != std::string::npos, "library", "a file that is not text was loaded");
    other.name = "Cleaned";
    check(lib.save(other, schema, false, rep) == R::Ok && lib.load("Cleaned", schema, out, rep) == R::Ok && out.author == "Jos\xEF\xBF\xBD", "library", "a sound holding such a byte saved as a file nobody can load: " + rep.error);
  }
  for (const char* good : {"", "a", "\xC3\xA9", "\xE9\x9F\xB3", "\xF0\x9F\x8E\xB5", "\xF4\x8F\xBF\xBF"}) check(preview::valid_utf8(good) && preview::clean_utf8(good) == good, "library", "good text refused");
  for (const char* bad : {"\xE9", "\xC3", "\x80", "\xC0\x80", "\xED\xA0\x80", "\xE0\x80\x80", "\xF5\x80\x80\x80", "\xF4\x90\x80\x80", "\xE9\x9F"}) check(!preview::valid_utf8(bad) && preview::valid_utf8(preview::clean_utf8(bad)), "library", "bad text taken");
  if (geteuid() != 0) {   // the folder can't be changed, its Trash can: the delete could link and not remove
    fs::permissions(root, fs::perms::owner_read | fs::perms::owner_exec);
    const R got = lib.remove("Deep bass", why);
    fs::permissions(root, fs::perms::owner_all);
    const auto gone = lib.trash();
    check(got == R::Failed && !why.empty() && lib.load("Deep bass", schema, out, rep) == R::Ok && std::find(gone.begin(), gone.end(), "Deep bass") == gone.end(), "library", "a delete that could not remove the preset said it worked");
  }
  PresetLibrary nowhere{fs::path()};
  other.name = "x";
  check(nowhere.save(other, schema, false, rep) == R::BadName && nowhere.list().empty(), "library", "presets without a home folder");
  for (const auto& e : fs::directory_iterator(root)) check(e.path().filename().string()[0] != '.', "library", "a temporary file was left behind");
}

// The page's preset and undo messages over a stand-in plug-in: a Sound that edits change at once.
void session(const Schema& schema, const fs::path& scratch) {
  const fs::path root = scratch / "session";
  fs::remove_all(root);
  Rng r{11};
  struct Fake {
    Sound held;
    std::string document;   // the name a document gave, "" on a factory preset
  };
  Fake one{random_sound(r, schema), ""}, two{random_sound(r, schema), ""};
  const auto shell_of = [&](Fake& f) {
    PresetSession::Shell s;
    s.capture = [&](std::string& text, std::string& error) { Report rep; const bool ok = write(f.held, schema, text, &rep); error = rep.error; return ok; };
    s.apply = [&](const std::string& text, std::int64_t, std::string& error) { const Report rep = read(text, schema, f.held); error = rep.error; if (rep.ok) f.document = f.held.name; return rep.ok; };
    s.named = [&](const std::string& name) { f.held.name = f.document = name; };
    s.current = [&](std::string& name) { name = f.document.empty() ? "Factory" : f.document; return !f.document.empty(); };
    s.factory = [](int i) { return "Factory " + std::to_string(i); };
    return s;
  };
  PresetSession a(root, schema, shell_of(one)), b(root, schema, shell_of(two));
  std::int64_t seq = 0;
  const auto send = [&](PresetSession& s, const std::string& body, bool settled = true) { ++seq; return s.receive("{\"seq\":" + std::to_string(seq) + "," + body + "}", seq, settled); };
  const auto said = [&](PresetSession& s, int frames = 1) { std::string out; for (int i = 0; i < frames; ++i) s.frame(true), out += s.members(); return out; };
  const auto has = [](const std::string& text, const char* part) { return text.find(part) != std::string::npos; };
  const auto text_now = [&](Fake& f) { std::string t; write(f.held, schema, t); return t; };
  const std::string key = schema.keys[0].per_corner ? "" : schema.keys[0].name;   // a patch key
  std::string corner_key;
  for (const Key& k : schema.keys) if (k.per_corner && !k.steps) { corner_key = k.name; break; }
  const auto edit = [&](PresetSession& s, Fake& f, int c, double v) {
    send(s, "\"type\":\"corner\",\"index\":" + std::to_string(c) + ",\"values\":{\"" + corner_key + "\":0.5}");
    f.held.corners[c].params[corner_key] = v;
  };
  double lo = 0, hi = 1;
  for (const Key& k : schema.keys) if (k.name == corner_key) lo = k.lo, hi = k.hi;
  const auto at = [&](double u) { return lo + u * (hi - lo); };

  check(!send(a, "\"type\":\"set\",\"values\":{\"x\":1}") && said(a, 40).empty(), "history", "it works before the page asks");
  check(send(a, "\"type\":\"library\",\"op\":\"list\"") && has(said(a), "\"presets\":[]"), "session", "the empty list");
  send(a, "\"type\":\"undo\"");
  check(has(said(a), "nothing to undo"), "history", "an undo with no history");
  // A drag is one step; two controls are two; and a host's own move between stays.
  const std::string t0 = text_now(one);
  for (int i = 0; i < 20; ++i) edit(a, one, 0, at(0.01 * i)), said(a);
  const std::string t1 = text_now(one);
  said(a, 20);
  edit(a, one, 1, at(0.77));   // the same key and message, half a second later
  said(a, 20);
  const std::string t2 = text_now(one);
  check(t0 != t1 && t1 != t2, "history", "the edits did nothing");
  send(a, "\"type\":\"undo\"");
  check(text_now(one) == t1, "history", "an undo did not go back one step");
  one.held.corners[2].params[corner_key] = at(0.123);   // automation
  send(a, "\"type\":\"undo\"");
  check(one.held.corners[2].params[corner_key] == at(0.123), "history", "an undo took the host's own move back");
  check(one.held.corners[0].params[corner_key] == [&] { Sound s; read(t0, schema, s); return s.corners[0].params[corner_key]; }(), "history", "the second undo did not go back");
  send(a, "\"type\":\"redo\"");
  send(a, "\"type\":\"redo\"");
  send(a, "\"type\":\"redo\"");
  check(one.held.corners[1].params[corner_key] == at(0.77) && one.held.corners[2].params[corner_key] == at(0.123), "history", "redo");
  check(has(said(a), "nothing to redo"), "history", "a redo past the end is not said");
  // A gesture holds one step together however long it lasts, and the pad alone is none.
  send(a, "\"type\":\"gesture\",\"key\":\"" + corner_key + "\",\"phase\":\"begin\"");
  const std::string t3 = text_now(one);
  edit(a, one, 3, at(0.2)), said(a, 60), edit(a, one, 3, at(0.9));
  send(a, "\"type\":\"gesture\",\"key\":\"" + corner_key + "\",\"phase\":\"end\""), said(a, 2);
  send(a, "\"type\":\"undo\"");
  check(text_now(one) == t3, "history", "a gesture was more than one step");
  said(a);
  send(a, "\"type\":\"gesture\",\"key\":\"morph.x\",\"phase\":\"begin\""), send(a, "\"type\":\"gesture\",\"key\":\"morph.y\",\"phase\":\"begin\"");
  edit(a, one, 3, at(0.6));
  const std::string held_pad = said(a, 60);   // the pad still down: the edit under it is a step of its own, by its own name
  check(has(held_pad, corner_key.c_str()) && !has(held_pad, "morph.x") && has(held_pad, "\"undo\":{"), "history", "an edit made while the pad is held waits for it, or takes its name");
  send(a, "\"type\":\"gesture\",\"key\":\"morph.x\",\"phase\":\"end\""), send(a, "\"type\":\"gesture\",\"key\":\"morph.y\",\"phase\":\"end\"");
  send(a, "\"type\":\"undo\"");
  check(text_now(one) == t3, "history", "an edit made while the pad is held was not one step");
  said(a);
  send(a, "\"type\":\"morph\",\"settings\":{}"), one.held.patch["morph.x"] = 0.4;
  check(!has(said(a, 20), "\"undo\":{\"kind\":\"morph\""), "history", "the pad's move became a step");
  one.held.patch.erase("morph.x");   // not in this schema: it would come back as a member nobody knows

  // Presets: two windows on one folder.
  const std::string mine = text_now(one);
  send(a, "\"type\":\"library\",\"op\":\"save\"");
  check(has(said(a), "save it under a name"), "session", "a save with no preset");
  send(a, "\"type\":\"library\",\"op\":\"saveAs\",\"name\":\"Pan\"");
  std::string out = said(a);
  check(has(out, "\"ok\":true") && has(out, "\"name\":\"Pan\",\"user\":true,\"edited\":false"), "session", "save as: " + out);
  send(b, "\"type\":\"library\",\"op\":\"saveAs\",\"name\":\"Pan\"");
  out = said(b);
  check(has(out, "\"exists\":true") && has(out, "\"ok\":false"), "session", "another window's save went over a preset: " + out);
  const std::string others = text_now(two);
  send(b, "\"type\":\"library\",\"op\":\"load\",\"name\":\"Pan\"");
  check(text_now(one) == text_now(two), "session", "a preset did not come across whole: " + diff(one.held, two.held));
  check(has(said(b), "\"label\":\"Load Pan\""), "session", "a load is not a step");
  send(b, "\"type\":\"undo\"");
  check(text_now(two) == others, "history", "undoing a load is not the sound before it");
  send(b, "\"type\":\"library\",\"op\":\"save\"");
  check(has(said(b), "save it under a name"), "session", "a save after an undone load");
  send(b, "\"type\":\"redo\"");
  check(text_now(one) == text_now(two), "history", "redoing a load");
  edit(a, one, 0, at(0.5));
  check(has(said(a, 20), "\"edited\":true"), "session", "an edit does not mark the preset");
  send(a, "\"type\":\"library\",\"op\":\"save\"");
  check(has(said(a), "\"edited\":false"), "session", "a save leaves the mark");
  send(a, "\"type\":\"undo\"");
  check(has(said(a), "\"edited\":true"), "session", "an undo past the save is not an edit");
  send(a, "\"type\":\"library\",\"op\":\"favourite\",\"name\":\"Pan\",\"on\":true");
  check(has(said(a), "\"favourite\":true"), "session", "favourite");
  send(a, "\"type\":\"library\",\"op\":\"rename\",\"from\":\"Pan\",\"to\":\"Pan 2\"");
  check(has(said(a), "\"current\":{\"name\":\"Pan 2\",\"user\":true"), "session", "rename");
  // Renamed while a factory sound plays, picked by the host and so by no message: that sound is not the preset, and a save must not write it over the preset.
  send(a, "\"type\":\"library\",\"op\":\"save\""), said(a);
  const std::string kept = text_now(one);
  one.held = random_sound(r, schema), one.document = "";
  const std::string factory = text_now(one);
  said(a, 2);
  send(a, "\"type\":\"library\",\"op\":\"rename\",\"from\":\"Pan 2\",\"to\":\"Pan 3\"");
  check(has(said(a), "\"name\":\"Factory\",\"user\":false"), "session", "a renamed preset gave its name to a factory sound");
  send(a, "\"type\":\"library\",\"op\":\"save\"");
  check(has(said(a), "save it under a name") && text_now(one) == factory, "session", "a save after that rename");
  send(a, "\"type\":\"library\",\"op\":\"rename\",\"from\":\"Pan 3\",\"to\":\"Pan 2\"");
  send(a, "\"type\":\"library\",\"op\":\"load\",\"name\":\"Pan 2\""), said(a);
  check(text_now(one) == kept, "session", "the renamed preset is not the sound it was");
  const std::string sounding = text_now(one);
  send(a, "\"type\":\"library\",\"op\":\"delete\",\"name\":\"Pan 2\"");
  out = said(a);
  check(has(out, "\"presets\":[],\"trash\":[\"Pan 2\"]") && text_now(one) == sounding, "session", "delete: " + out);
  send(a, "\"type\":\"library\",\"op\":\"restore\",\"name\":\"Pan 2\"");
  check(has(said(a), "\"presets\":[{\"name\":\"Pan 2\""), "session", "restore");
  for (const char* odd : {"\"op\":\"explode\"", "\"op\":3", "\"op\":\"load\"", "\"op\":\"load\",\"name\":7", "\"op\":\"load\",\"name\":\"../../etc\"", "\"op\":\"rename\",\"from\":\"Pan 2\"", "\"op\":\"delete\",\"name\":\"\""}) {
    send(a, std::string("\"type\":\"library\",") + odd);
    check(has(said(a), "\"ok\":false") && text_now(one) == sounding, "session", std::string("took ") + odd);
  }
  // An edit the host has not applied yet: the ask waits for it, and says so when it never comes.
  send(a, "\"type\":\"library\",\"op\":\"list\"", false);
  a.frame(false);
  check(!has(a.members(), "\"replies\""), "session", "an ask did not wait for the edits before it");
  for (int i = 0; i < 100; ++i) a.frame(false);
  check(has(a.members(), "not running this plug-in"), "session", "an ask that can't be met is not said");
  // Behind an ask that waits, what comes after it waits too; a project opened meanwhile sends the ask away and not the edits.
  const std::string later = "{\"seq\":9001,\"type\":\"position\",\"x\":0.5,\"y\":0.5}";
  std::string back;
  check(!a.holds(later), "history", "an edit held with no ask waiting");
  send(a, "\"type\":\"undo\"", false);
  check(a.holds(later) && !a.next_held(back), "history", "an edit went ahead of the undo before it");
  a.refuse("gone");
  check(a.next_held(back) && back == later && !a.next_held(back) && has(a.members(), "\"error\":\"gone\""), "history", "a refused ask kept what was behind it");
  a.refuse("");
  // The window closes right after an edit that hasn't landed: what the host moves after it landed is not part of the step.
  a.host_loaded(), said(a);
  send(a, "\"type\":\"corner\",\"index\":0,\"values\":{\"" + corner_key + "\":0.5}");
  a.window_closed();
  check(a.closing(false), "history", "a closed window didn't wait for its last edit");
  one.held.corners[0].params[corner_key] = at(0.31);
  check(!a.closing(true), "history", "a closed window waits on");
  one.held.corners[2].params[corner_key] = at(0.456);
  a.reopen(), said(a, 20);
  send(a, "\"type\":\"undo\"");
  check(one.held.corners[2].params[corner_key] == at(0.456) && one.held.corners[0].params[corner_key] != at(0.31), "history", "an undo took back what the host moved while the window was shut");
  a.host_loaded();
  check(has(said(a), "\"history\":{\"undo\":null,\"redo\":null}"), "history", "a project's history starts with another's steps");
}

// The modulation's own text (mod_patch.h), whose reader the plug-in runs before it applies anything.
void modulation() {
  namespace mod = preview::mod;
  Rng r{77};
  const mod::FindTarget find = [](const std::string& key, mapping::Target& t) {
    if (key.rfind("row", 0) != 0) return false;
    t = mapping::engine_target(std::uint32_t(std::atoi(key.c_str() + 3)), key.c_str());
    return true;
  };
  std::string error, fullest;
  for (int round = 0; round < 200; ++round) {
    mod::Patch p;
    const auto wire = [&](const std::string& source, const std::string& target) {
      mod::RouteEdit e;
      std::string own;
      mapping::Target t;
      if (!mod::name_route(source, target, e, own) || !find(own, t)) return;
      e.has = 31, e.corner = std::int8_t(r.below(5) - 1), e.depth = r.unit(), e.lo = r.unit(), e.hi = r.unit();
      e.polarity = mapping::Polarity(r.below(3)), e.curve = mapping::Curve(r.below(3));
      mod::edit_routes(p.routes, t, e);
    };
    for (int n = round ? r.below(70) : 90; n > 0; --n) {
      const std::string source = mapping::source_row(r.below(mapping::kSources)).id, target = "row" + std::to_string(r.below(40));
      wire(source, target);
      if (r.below(3) == 0) wire(mapping::source_row(r.below(mapping::kSources)).id, source + ">" + target);
    }
    for (int q = 0; q < mapping::kParams; ++q) {
      const double same = r.unit();
      for (double& v : p.value[q]) v = mapping::from_v(mapping::row(q), q >= mod::kMacroRow ? same : r.unit());
    }
    for (std::uint32_t& s : p.seed) s = r.next();
    const std::string text = mod::write(p);
    if (!round) fullest = text;
    mod::Patch back;
    mod::Kept kept;
    std::vector<std::string> said;
    check(mod::read(text, find, back, kept, said, error) && said.empty(), "mod", "refused or adjusted: " + error + (said.empty() ? "" : said[0]));
    check(mod::write(back, &kept) == text && back.routes.size() == p.routes.size(), "mod", "not the same text again");
    for (int i = 0; i < p.routes.size(); ++i) {   // written from the table, not the text: a value both halves forget is seen
      const mapping::Route& x = p.routes[i];
      const mapping::Route* y = nullptr;
      const auto onto = [](const mapping::Routes& all, const mapping::Route& of) {   // a depth's own route, else itself
        return of.target.kind == mapping::Kind::Depth ? *all.find(of.target.id) : of;
      };
      for (int k = 0; k < back.routes.size() && !y; ++k) {
        const mapping::Route& z = back.routes[k];
        const mapping::Route a = onto(p.routes, x), b = onto(back.routes, z);
        if (z.source == x.source && z.target.kind == x.target.kind && a.source == b.source && a.target.id == b.target.id) y = &z;
      }
      bool same = y != nullptr;
      for (int c = 0; c < 4 && same; ++c) {
        const mapping::Instance &m = x.corner[c], &n = y->corner[c];
        same = m.on == n.on && (!m.on || (m.polarity == n.polarity && m.curve == n.curve && bits(m.depth, n.depth) && bits(m.lo, n.lo) && bits(m.hi, n.hi)));
      }
      check(same, "mod", "route " + std::to_string(i) + " came back changed");
    }
    for (int q = 0; q < mapping::kParams; ++q)
      for (int c = 0; c < 4; ++c) check(bits(back.value[q][c], p.value[q][c]), "mod", mapping::row(q).key);
  }
  // What this build can't use is given back; what is out of range is clamped and said; a wrong type refuses the whole.
  mod::Patch p;
  mod::Kept kept;
  std::vector<std::string> said;
  const std::string odd = "{\"routes\":[{\"source\":\"tape\",\"target\":\"row1\",\"corners\":{\"A\":{\"depth\":0.5}}},{\"source\":\"env2\",\"target\":\"gone.row\",\"corners\":{\"B\":{\"depth\":0.5}}},"
                          "{\"source\":\"env2\",\"target\":\"row2\",\"corners\":{\"A\":{\"depth\":7}}}],\"later\":[1]}";
  check(mod::read(odd, find, p, kept, said, error) && p.routes.size() == 1 && p.routes[0].corner[0].depth == 1, "mod", "an odd text: " + error);
  const std::string again = mod::write(p, &kept);
  for (const char* part : {"tape", "gone.row", "\"later\":[1]"}) check(again.find(part) != std::string::npos, "mod", std::string("lost: ") + part);
  bool depth_said = false;
  for (const std::string& line : said) depth_said = depth_said || line.find("depth") != std::string::npos;
  check(depth_said, "mod", "a clamped depth is not said");
  for (const char* bad : {"{\"routes\":3}", "{\"routes\":[{\"source\":\"env1\"}]}", "{\"lfo\":[{}]}", "{\"macros\":[0,0]}", "{\"macros\":[0,0,0,0,0,0,0,true]}", "[", "3"})
    check(!mod::read(bad, find, p, kept, said, error) && !error.empty() && mod::write(p, &kept) == again, "mod", std::string("taken, or half applied: ") + bad);
  // Damaged at random: read or refused, never a crash (the sanitizers' part).
  for (int k = 0; k < 4000; ++k) {
    std::string text = fullest;
    for (int n = 1 + r.below(4); n > 0; --n) text[std::size_t(r.below(int(text.size())))] = "{}[]\",:0-9e.x"[r.below(14)];
    mod::Patch out;
    mod::Kept lost;
    (void)mod::read(text, find, out, lost, said, error);
    said.clear();
  }
}

void size(const Schema& schema) {
  Rng r{1};
  Sound plain = defaults(schema);
  for (const Key& k : schema.keys)
    if (!k.per_corner) plain.patch[k.name] = value_for(r, k);
    else for (Corner& c : plain.corners) c.params[k.name] = value_for(r, k);
  std::string a, b;
  Report rep;
  write(plain, schema, a);
  const Sound full = random_sound(r, schema, true);
  check(write(full, schema, b, &rep), "size", "the fullest sound does not fit: " + rep.error);
  Sound out;
  const auto t0 = std::chrono::steady_clock::now();
  for (int i = 0; i < 20; ++i) write(full, schema, b);
  const auto t1 = std::chrono::steady_clock::now();
  for (int i = 0; i < 20; ++i) read(b, schema, out);
  const auto t2 = std::chrono::steady_clock::now();
  const auto us = [](auto d) { return int(std::chrono::duration_cast<std::chrono::microseconds>(d).count() / 20); };
  std::printf("size: %zu keys, four different corners: %zu bytes with no effects; %zu bytes with 8 effects of 40 keys, 64 points, 64 routes, 8 macros (limit %zu)\n",
              schema.keys.size(), a.size(), b.size(), kMaxBytes);
  std::printf("time (this build): write %d us, read %d us for the fullest\n", us(t1 - t0), us(t2 - t1));
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) { std::printf("usage: sound_document_test <scratch folder> [plant]\n"); return 2; }
  int rounds = 20000;
#ifdef HORDE_SOUND_PLANTS
  if (argc > 2) g_plant = std::atoi(argv[2]);
  rounds = 500;
#endif
  const Schema schema = schema_of(60, 200);
  round_trips(schema);
  damage(schema);
  gentle(schema);
  carried(schema);
  migrations(schema);
  bank_change(schema);
  fuzz(rounds);
  library(schema, argv[1]);
  session(schema, argv[1]);
  modulation();
  size(schema);
  std::printf(g_fails ? "sound_document_test: %d FAILED\n" : "sound_document_test: every check passed\n", g_fails);
  return g_fails ? 1 : 0;
}
