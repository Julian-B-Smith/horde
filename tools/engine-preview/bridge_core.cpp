// GUI 3's bridge, its pure half (B628). See bridge_core.h for what it owes and section 3 of
// docs/proposals/gui-on-engine.md for the schema both sides signed.
#include "bridge_core.h"

#include <CommonCrypto/CommonDigest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "choc/text/choc_JSON.h"
#include "rack/descriptor.h"
#include "utf8.h"

namespace preview::bridge {

namespace {

const char* class_name(horde::ParamClass c) {
  switch (c) {
    case horde::ParamClass::Morphable: return "morphable";
    case horde::ParamClass::Structural: return "structural";
    case horde::ParamClass::Device: return "device";
  }
  return "?";
}

const char* law_name(horde::Law l) {
  switch (l) {
    case horde::Law::Lin: return "lin";
    case horde::Law::Log: return "log";
    case horde::Law::Pow: return "pow";
    case horde::Law::LinWraps: return "linwraps";
    case horde::Law::LogOffZone: return "logoffzone";
    case horde::Law::Db: return "db";
    case horde::Law::Step: return "step";
  }
  return "?";
}

const char* stage_name(horde::EnvStage s) {
  switch (s) {
    case horde::EnvStage::Idle: return "idle";
    case horde::EnvStage::Attack: return "attack";
    case horde::EnvStage::Hold: return "hold";
    case horde::EnvStage::Decay: return "decay";
    case horde::EnvStage::Sustain: return "sustain";
    case horde::EnvStage::Release: return "release";
  }
  return "idle";
}

std::string g17(double x) {
  char b[40];
  std::snprintf(b, sizeof b, "%.17g", x);
  return b;
}

// Snapshot numbers: shortest text that reads back to the same double, so a v the page sent comes back equal (device.js
// compares with ===). Non-finite has no JSON form; it never reaches here from the engine's frame, and reads as null.
void put_num(std::string& out, double x) {
  if (!std::isfinite(x)) { out += "null"; return; }
  char b[40];
  for (int digits = 15; digits <= 17; ++digits) {
    std::snprintf(b, sizeof b, "%.*g", digits, x);
    if (std::strtod(b, nullptr) == x) break;
  }
  out += b;
}
// A float32 from the GUI frame: seven digits hold all it has.
void put_float(std::string& out, float x) {
  if (!std::isfinite(x)) { out += "null"; return; }
  char b[24];
  std::snprintf(b, sizeof b, "%.7g", double(x));
  out += b;
}

void put_strings(std::string& out, const std::vector<std::string>& list) {
  out += '[';
  for (std::size_t i = 0; i < list.size(); ++i) {
    if (i) out += ',';
    out += quoted(list[i]);
  }
  out += ']';
}

bool number_of(const choc::value::ValueView& v, double& out) {
  if (!v.isInt() && !v.isFloat()) return false;
  out = v.get<double>();
  return std::isfinite(out);
}

}  // namespace

std::string quoted(std::string_view text) {
  const std::string s = clean_utf8(text);   // or the window drops the frame (utf8.h)
  std::string out = "\"";
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') { out += '\\'; out += char(c); }
    else if (c < 0x20) {
      char b[8];
      std::snprintf(b, sizeof b, "\\u%04x", c);
      out += b;
    } else {
      out += char(c);
    }
  }
  return out + "\"";
}

// ---- the manifest hash ------------------------------------------------------------------------------------------
std::string manifest_line(const horde::ParamInfo& p) {
  return std::string(p.key) + '\t' + class_name(p.cls) + '\t' + law_name(p.law) + '\t' + g17(p.lo) + '\t' + g17(p.hi) + '\t' +
         std::to_string(p.steps) + '\t' + g17(p.default_value) + '\n';
}

std::string manifest_text(const std::vector<const horde::ParamInfo*>& rows) {
  std::vector<const horde::ParamInfo*> kept;
  for (const auto* p : rows)
    if (!p->reserved) kept.push_back(p);
  // Bytewise, as the page's sort must be too: std::strcmp compares unsigned bytes, never the locale's collation.
  std::sort(kept.begin(), kept.end(), [](const auto* a, const auto* b) { return std::strcmp(a->key, b->key) < 0; });
  std::string text;
  for (const auto* p : kept) text += manifest_line(*p);
  return text;
}

std::string sha256_hex(std::string_view bytes) {
  // CommonCrypto is part of the system on macOS, the only platform this plug-in builds for: no new dependency.
  unsigned char digest[CC_SHA256_DIGEST_LENGTH];
  CC_SHA256(bytes.data(), CC_LONG(bytes.size()), digest);
  static const char* const kHex = "0123456789abcdef";
  std::string out;
  for (unsigned char d : digest) {
    out += kHex[d >> 4];
    out += kHex[d & 15];
  }
  return out;
}

std::string manifest_hash(const std::vector<const horde::ParamInfo*>& rows) { return sha256_hex(manifest_text(rows)); }

KeyMap::KeyMap(std::vector<const horde::ParamInfo*> rows, Closed closed) : closed_(closed), rows_(std::move(rows)) {
  by_key_.resize(rows_.size());
  for (std::size_t i = 0; i < rows_.size(); ++i) by_key_[i] = int(i);
  std::sort(by_key_.begin(), by_key_.end(), [&](int a, int b) { return std::strcmp(rows_[std::size_t(a)]->key, rows_[std::size_t(b)]->key) < 0; });
}

int KeyMap::find(std::string_view key) const {
  auto it = std::lower_bound(by_key_.begin(), by_key_.end(), key, [&](int i, std::string_view k) { return std::string_view(rows_[std::size_t(i)]->key) < k; });
  const int found = it != by_key_.end() && std::string_view(rows_[std::size_t(*it)]->key) == key ? *it : -1;
#ifdef HORDE_PREVIEW_PLANT_KEYMAP_SHIFT   // smoke.cpp's must-fail build for the mapping audit: every key lands one row off
  if (found >= 0) return (found + 1) % int(rows_.size());
#endif
  return found;
}

// ---- the rack's keys on the page (B711, B714) --------------------------------------------------------------------
double test_host(const TestRow& row, double v) {
  const double span = row.max - row.min;
  v = std::clamp(v, 0.0, 1.0);
  // The product in a statement of its own: written as min + v * span, clang (-ffp-contract=on) may fuse it into one fma,
  // and then the host value would differ by an ulp from the same rule computed anywhere the compiler chose otherwise.
  const double scaled = row.stepped ? std::round(v * span) : v * span;
  // Clamped after: min + 1 x span can round a ulp past max, and the plug-in's own clamp would then store another value
  // than this one, so the frame could no longer hand the page's v back exactly.
  const double published = std::clamp(row.min + scaled, row.min, row.max);
  return row.units ? rack::host_of_units(row.law, published) : published;
}
double test_v(const TestRow& row, double host) {
  const double published = row.units ? rack::units_of_host(row.law, host) : host;
  return row.max > row.min ? (published - row.min) / (row.max - row.min) : 0.0;
}

std::string test_rows_json(const std::vector<TestRow>& rows) {
  std::string out = std::string("{\"value\":") + quoted(kTestValueRule) + ",\"rows\":[";
  bool first = true;
  for (const TestRow& r : rows) {
    if (!r.published) continue;
    out += std::string(first ? "" : ",") + "{\"key\":" + quoted(r.key) + ",\"id\":" + std::to_string(r.id) + ",\"name\":" + quoted(r.name) + ",\"min\":";
    first = false;
    put_num(out, r.min);
    out += ",\"max\":";
    put_num(out, r.max);
    out += ",\"default\":";
    put_num(out, r.def);
    out += std::string(",\"stepped\":") + (r.stepped ? "true" : "false");
    if (r.stepped) {
      out += ",\"labels\":";
      put_strings(out, r.labels);
    }
    out += ",\"unit\":" + quoted(r.unit) + '}';
  }
  return out + "]}";
}

std::string rack_param_name(const rack::SlotRow& row, int key) { return rack::param_name(row, key); }

bool is_mod_key(std::string_view key) { return (key.starts_with("lfo") && key.size() > 5 && key[4] == '.') || key.starts_with("macro"); }
bool is_rack_key(std::string_view key) { return key.starts_with(kTestPrefix) || key.starts_with(kRackPrefix) || key.starts_with(kGlidePrefix) || is_mod_key(key); }

std::vector<TestRow> test_rows(const rack::SlotTable& table) {
  std::vector<TestRow> out;
  // A slot's switch or key in the host's own form (v, or a stepped key's option index), as its host parameter has it.
  const auto host_row = [&](int s, int k) {
    const rack::SlotRow& row = table.slots[std::size_t(s)];
    TestRow r;
    r.name = rack_param_name(row, k);
    if (k < 0) {
      r.id = row.on_id;
      r.max = 1;
      r.stepped = true;
      r.labels = {"off", "on"};
      return r;
    }
    const rack::KeyRow& key = row.keys[std::size_t(k)];
    r.id = key.host_id;
    r.max = rack::host_max(key.law);
    r.def = rack::host_of_units(key.law, key.def);
    r.stepped = rack::stepped(key.law);
    r.labels = rack::host_labels(key);
    return r;
  };
  for (std::size_t s = 0; s < table.slots.size(); ++s) {
    const rack::SlotRow& row = table.slots[s];
    TestRow on = host_row(int(s), -1);
    on.key = rack::switch_name(row.n);
    out.push_back(on);
    for (std::size_t k = 0; k < row.keys.size(); ++k) {
      TestRow r = host_row(int(s), int(k));
      r.key = rack::key_name(row.n, row.keys[k].address);
      out.push_back(r);
    }
  }
  for (const rack::Alias& a : table.aliases) {
    TestRow r = host_row(a.slot, a.key);
    r.key = a.preview;
    r.published = true;
    if (a.plain && a.key >= 0) {
      const rack::KeyRow& key = table.slots[std::size_t(a.slot)].keys[std::size_t(a.key)];
      r.units = true;
      r.law = key.law;
      r.min = key.law.lo;
      r.max = key.law.hi;
      r.def = key.def;
      r.unit = r.stepped ? "" : key.unit;
      if (r.stepped) r.max = key.law.lo + double(key.law.n - 1) * ((key.law.hi - key.law.lo) / double(key.law.n - 1));
    }
    out.push_back(r);
  }
  return out;
}

TestKeys::TestKeys(std::vector<TestRow> rows) : rows_(std::move(rows)) {}

int TestKeys::find(std::string_view key) const {
  // A linear search: tens of rows, on the main thread, once per key a page message names.
  int found = -1;
  for (std::size_t i = 0; i < rows_.size() && found < 0; ++i)
    if (rows_[i].key == key) found = int(i);
#ifdef HORDE_PREVIEW_PLANT_KEYMAP_SHIFT   // the same must-fail build as KeyMap's: every test key lands one row off too
  if (found >= 0) return (found + 1) % int(rows_.size());
#endif
  return found;
}

// ---- messages ---------------------------------------------------------------------------------------------------
Message parse_message(std::string_view json, const KeyMap& keys, const TestKeys* tests) {
  Message m;
  choc::value::Value doc;
  try {
    doc = choc::json::parse(json);
  } catch (const std::exception& e) {
    m.error = std::string("not JSON: ") + e.what();
    return m;
  }
  if (!doc.isObject() || !doc.hasObjectMember("type") || !doc["type"].isString()) {
    m.error = "no type";
    return m;
  }
  m.type = std::string(doc["type"].getString());
  double seq = 0;
  // Without a numeric seq there is nothing to acknowledge, so the message can't be answered; it is refused whole.
  if (!doc.hasObjectMember("seq") || !number_of(doc["seq"], seq) || seq != std::floor(seq)) {
    m.error = "no numeric seq";
    return m;
  }
  m.seq = std::int64_t(seq);

  if (m.type == "set") {
    m.kind = Kind::Set;
    if (doc.hasObjectMember("values") && doc["values"].isObject()) {
      const auto values = doc["values"];
      for (std::uint32_t i = 0; i < values.size(); ++i) {
        const auto member = values.getObjectMemberAt(i);
        double v = 0;
        if (is_rack_key(member.name)) {   // B711, B714: a rack key's, never the engine's
          const int test = tests ? tests->find(member.name) : -1;
          if (test >= 0 && number_of(member.value, v)) m.test_values.push_back({test, v});
          else m.unknown.emplace_back(member.name);
          continue;
        }
        const int row = keys.find(member.name);
        if (row < 0) m.unknown.emplace_back(member.name);
        else if (keys.closed(row)) m.reserved.emplace_back(member.name);
        else if (number_of(member.value, v)) m.values.push_back({row, v});
        else m.unknown.emplace_back(member.name);   // a value that isn't a finite number is as unusable as an unknown key
      }
    }
  } else if (m.type == "gesture") {
    m.kind = Kind::Gesture;
    if (doc.hasObjectMember("key") && doc["key"].isString()) m.gesture_key = std::string(doc["key"].getString());
    const std::string phase = doc.hasObjectMember("phase") && doc["phase"].isString() ? std::string(doc["phase"].getString()) : "";
    m.gesture_begin = phase == "begin";
    const bool phased = phase == "begin" || phase == "end";
    if (is_rack_key(m.gesture_key)) {
      const int test = tests ? tests->find(m.gesture_key) : -1;
      if (test >= 0 && phased) m.gesture_test = test;   // an unknown one goes nowhere, as on an unknown engine key
      return m;
    }
    const int row = keys.find(m.gesture_key);
    // A gesture on a key the engine lacks (a rack or midi row, or a typo) reaches neither the engine nor the host.
    if (row >= 0 && !keys.closed(row) && phased) m.gesture_row = row;
  } else if (m.type == "want") {
    m.kind = Kind::Want;
    if (doc.hasObjectMember("osc") && doc["osc"].isArray()) {
      for (bool& one : m.want.osc) one = false;
      const auto osc = doc["osc"];
      for (std::uint32_t i = 0; i < osc.size(); ++i) {
        double n = 0;
        if (number_of(osc[i], n) && (n == 1 || n == 2 || n == 3)) m.want.osc[int(n) - 1] = true;
      }
    }
    if (doc.hasObjectMember("members") && doc["members"].isBool()) m.want.members = doc["members"].getBool();
    if (doc.hasObjectMember("cycles") && doc["cycles"].isBool()) m.want.cycles = doc["cycles"].getBool();
    if (doc.hasObjectMember("summed") && doc["summed"].isBool()) m.want.summed = doc["summed"].getBool();
    if (doc.hasObjectMember("morph") && doc["morph"].isBool()) m.want.morph = doc["morph"].getBool();
  } else if (m.type == "morph") {
    // D.2's settings by key, in v, as the page's device.js sends them: only the keys that changed. A key D.2 lacks
    // (morph.x and morph.y included, until round 61 makes them rows) is reported, never guessed at.
    m.kind = Kind::Morph;
    if (doc.hasObjectMember("settings") && doc["settings"].isObject()) {
      const auto settings = doc["settings"];
      for (std::uint32_t i = 0; i < settings.size(); ++i) {
        const auto member = settings.getObjectMemberAt(i);
        const int at = morph::find_setting(member.name);
        double v = 0;
        if (at >= 0 && number_of(member.value, v)) m.settings.emplace_back(at, std::clamp(v, 0.0, 1.0));
        else m.unknown.emplace_back(member.name);
      }
    }
  } else if (m.type == "position") {
    m.kind = Kind::Position;
    double x = 0, y = 0;
    if (doc.hasObjectMember("x") && doc.hasObjectMember("y") && number_of(doc["x"], x) && number_of(doc["y"], y)) {
      m.has_position = true;
      m.x = std::clamp(x, 0.0, 1.0);   // PA-7's rule for host values: a value outside [0, 1] is clamped to it
      m.y = std::clamp(y, 0.0, 1.0);
    }
  } else if (m.type == "modes") {
    // The whole menu, every time (device.js sendModes): a key it doesn't name is Follow at As the morph.
    m.kind = Kind::Modes;
    const auto key_of = [&](std::string_view key, bool& reserved) {
      reserved = false;
      if (key == "osc1.ratios") return kRatiosKey[0];
      if (key == "osc2.ratios") return kRatiosKey[1];
      const int row = keys.find(key);
      if (row >= 0 && keys.closed(row)) reserved = true;
      return row;
    };
    const auto entry = [&](std::string_view key) -> Message::KeyMode* {
      bool reserved = false;
      const int k = key_of(key, reserved);
      if (k == -1 || reserved) {
        (reserved ? m.reserved : m.unknown).emplace_back(key);
        return nullptr;
      }
      for (auto& e : m.modes)
        if (e.key == k) return &e;
      m.modes.push_back({k, {}});
      return &m.modes.back();
    };
    if (doc.hasObjectMember("modes") && doc["modes"].isObject()) {
      const auto modes = doc["modes"];
      for (std::uint32_t i = 0; i < modes.size(); ++i) {
        const auto member = modes.getObjectMemberAt(i);
        horde::KeyMode mode;
        if (!member.value.isString() || !morph::mode_of(member.value.getString(), mode)) {
          m.unknown.emplace_back(member.name);   // a mode the menu doesn't have
          continue;
        }
        if (Message::KeyMode* e = entry(member.name)) e->choice.mode = mode;
      }
    }
    if (doc.hasObjectMember("counts") && doc["counts"].isObject()) {
      const auto counts = doc["counts"];
      for (std::uint32_t i = 0; i < counts.size(); ++i) {
        const auto member = counts.getObjectMemberAt(i);
        double n = 0;
        if (!number_of(member.value, n) || (n != 0 && n != 2 && n != 4)) {
          m.unknown.emplace_back(member.name);
          continue;
        }
        if (Message::KeyMode* e = entry(member.name)) e->choice.count = n == 2 ? horde::KeyCount::Two : n == 4 ? horde::KeyCount::Four : horde::KeyCount::AsMorph;
      }
    }
  } else if (m.type == "corner") {
    // Values written into one corner: the seam a corner edit needs (IF-12's corners are four arrays the morph system
    // holds; the page keeps its own today and sends none). Keys as `set`'s, by the same rules.
    m.kind = Kind::Corner;
    double n = -1;
    if (doc.hasObjectMember("index") && number_of(doc["index"], n) && n == std::floor(n) && n >= 0 && n <= 3) m.index = int(n);
    if (doc.hasObjectMember("values") && doc["values"].isObject()) {
      const auto values = doc["values"];
      for (std::uint32_t i = 0; i < values.size(); ++i) {
        const auto member = values.getObjectMemberAt(i);
        const int row = keys.find(member.name);
        double v = 0;
        if (const int mod = tests && is_mod_key(member.name) ? tests->find(member.name) : -1; mod >= 0 && number_of(member.value, v)) {
          m.test_values.push_back({mod, std::clamp(v, 0.0, 1.0)});   // an LFO's row has four corners, as an engine row does
          continue;
        }
        if (row < 0) m.unknown.emplace_back(member.name);
        else if (keys.closed(row)) m.reserved.emplace_back(member.name);
        else if (number_of(member.value, v)) m.values.push_back({row, std::clamp(v, 0.0, 1.0)});
        else m.unknown.emplace_back(member.name);
      }
    }
  } else if (m.type == "save") {
    m.kind = Kind::Save;   // MO-25: what is heard now, into corner `index`
    double n = -1;
    if (doc.hasObjectMember("index") && number_of(doc["index"], n) && n == std::floor(n) && n >= 0 && n <= 3) m.index = int(n);
  } else if (m.type == "waypoints" || m.type == "lock") {
    // One key's MO-21 list, or its MO-24 lock. The key as `modes` names it; the resolver judges the values (MO-21's
    // limits, MO-24's finite offsets) and counts what it refuses, so nothing is judged twice here.
    m.kind = m.type == "lock" ? Kind::Lock : Kind::Waypoints;
    if (doc.hasObjectMember("key") && doc["key"].isString()) {
      const std::string_view key = doc["key"].getString();
      const int row = key == "osc1.ratios" ? kRatiosKey[0] : key == "osc2.ratios" ? kRatiosKey[1] : keys.find(key);
      if (row == -1) m.unknown.emplace_back(key);
      else if (row >= 0 && keys.closed(row)) m.reserved.emplace_back(key);
      else m.key = row;
    }
    if (m.kind == Kind::Waypoints) {
      m.readable = doc.hasObjectMember("points") && doc["points"].isArray();
      const auto points = m.readable ? doc["points"] : choc::value::ValueView();
      for (std::uint32_t i = 0; m.readable && i < points.size(); ++i) {
        const auto p = points[i];
        horde::Waypoint w;
        m.readable = p.isObject() && p.hasObjectMember("x") && p.hasObjectMember("y") && p.hasObjectMember("v") && number_of(p["x"], w.x) &&
                     number_of(p["y"], w.y) && number_of(p["v"], w.v);
        m.points.push_back(w);
      }
    } else if (doc.hasObjectMember("offsets") && doc["offsets"].isArray() && doc["offsets"].size() == 3) {
      m.has_offsets = true;
      for (std::uint32_t i = 0; i < 3; ++i) m.readable = m.readable && number_of(doc["offsets"][i], m.offsets[i]);
    } else {
      m.readable = !doc.hasObjectMember("offsets") || doc["offsets"].isVoid();   // null, or absent: no lock
    }
  } else if (m.type == "route") {
    m.kind = Kind::Route;
  } else if (m.type == "shape") {
    m.kind = Kind::Shape;
  } else if (m.type == "waypointLaw") {
    m.kind = Kind::WaypointLaw;
    const std::string law = doc.hasObjectMember("law") && doc["law"].isString() ? std::string(doc["law"].getString()) : "";
    m.readable = (law == "tps" || law == "tin") && doc.hasObjectMember("clamp") && doc["clamp"].isBool();
    if (m.readable) {
      m.law = law == "tin" ? horde::WaypointLaw::Tin : horde::WaypointLaw::Tps;
      m.clamp = doc["clamp"].getBool();
    }
  } else if (m.type == "preset") {
    m.kind = Kind::Preset;
    double n = 0;
    if (doc.hasObjectMember("index") && number_of(doc["index"], n)) m.index = int(n);
  } else if (m.type == "plugin") {
    m.kind = Kind::Plugin;
    double n = 0;
    if (doc.hasObjectMember("voices") && number_of(doc["voices"], n)) m.voices = int(n);
  } else if (m.type == "hello") {
    m.kind = Kind::Hello;
    if (doc.hasObjectMember("manifest_hash") && doc["manifest_hash"].isString()) {
      m.has_hash = true;
      m.page_hash = std::string(doc["manifest_hash"].getString());
    }
    if (doc.hasObjectMember("manifest") && doc["manifest"].isString()) m.page_manifest = std::string(doc["manifest"].getString());
  } else {
    // The stub throws on these when nothing stands behind them; here they are acknowledged and dropped (section 3).
    m.kind = Kind::Held;
    m.unknown_type = !(m.type == "rack" || m.type == "midi" || m.type == "clear");
  }
  return m;
}

// ---- the mismatch banner ----------------------------------------------------------------------------------------
namespace {
// key -> line, from a manifest text.
std::vector<std::pair<std::string, std::string>> lines_by_key(std::string_view text) {
  std::vector<std::pair<std::string, std::string>> out;
  std::size_t at = 0;
  while (at < text.size()) {
    std::size_t end = text.find('\n', at);
    if (end == std::string_view::npos) end = text.size();
    const std::string_view line = text.substr(at, end - at);
    const std::size_t tab = line.find('\t');
    out.emplace_back(std::string(line.substr(0, tab)), std::string(line));
    at = end + 1;
  }
  std::sort(out.begin(), out.end());
  return out;
}
}  // namespace

Mismatch check_hello(const Message& hello, const std::string& engine_hash, const std::string& engine_text) {
  Mismatch m;
  if (!hello.has_hash || hello.page_hash == engine_hash) return m;   // a page that sends no hash isn't checked
  m.any = true;
  m.expected = engine_hash;
  m.got = hello.page_hash;
  if (hello.page_manifest.empty()) return m;
  const auto ours = lines_by_key(engine_text), theirs = lines_by_key(hello.page_manifest);
  std::size_t i = 0, j = 0;
  while (i < ours.size() || j < theirs.size()) {
    if (j == theirs.size() || (i < ours.size() && ours[i].first < theirs[j].first)) m.keys.push_back(ours[i++].first);
    else if (i == ours.size() || theirs[j].first < ours[i].first) m.keys.push_back(theirs[j++].first);
    else {
      if (ours[i].second != theirs[j].second) m.keys.push_back(ours[i].first);
      ++i, ++j;
    }
  }
  return m;
}

// ---- the saved state --------------------------------------------------------------------------------------------
const char* const kStateMagic1 = "horde-engine-preview 1";
const char* const kStateMagic2 = "horde-engine-preview 2";
const char* const kStateMagic3 = "horde-engine-preview 3";
const char* const kStateMagic4 = "horde-engine-preview 4";
const char* const kStateMagic5 = "horde-engine-preview 5";
const char* const kStateMagic6 = "horde-engine-preview 6";
const char* const kStateMagic7 = "horde-engine-preview 7";

std::string write_state(const SavedState& s) {
  // Version 2 whenever the morph holds nothing a load wouldn't rebuild and the rack is dry: an untouched patch's chunk
  // is unchanged. Versions 5 and 6 are never written again: their lines are the rack's `fx` now.
  std::string text = std::string(!s.fx.empty() ? kStateMagic7 : s.morph.empty() ? kStateMagic2 : kStateMagic4) + "\n";
  text += "preset " + std::to_string(s.preset) + "\n";
  for (const auto& [id, v] : s.values) {
    text += std::to_string(id) + ' ';
    put_num(text, v);   // the shortest that reads back exactly: a state reloads to the same v
    text += '\n';
  }
  morph::write_lines(s.morph, text);
  rack::write_fx(s.fx, text);
  return text;
}

bool read_state(std::string_view text, SavedState& out, const rack::SlotTable* table, LoadReport* report) {
  LoadReport local;
  LoadReport& r = report ? *report : local;
  r = LoadReport{};
  const std::size_t first = text.find('\n');
  const std::string magic(text.substr(0, first));
  constexpr std::string_view kStem = "horde-engine-preview ";
  if (magic.compare(0, kStem.size(), kStem) != 0) {
    r.refused = "not a horde-engine-preview chunk (its first line reads \"" + magic.substr(0, 40) + "\")";
    return false;
  }
  char* end = nullptr;
  const long version = std::strtol(magic.c_str() + kStem.size(), &end, 10);
  if (end == magic.c_str() + kStem.size() || *end || version < 1 || version > 7) {
    r.refused = "chunk version \"" + magic.substr(kStem.size(), 12) + "\" is unknown to this build (it reads 1 to 7)";
    return false;
  }
  r.version = int(version);
  SavedState s;
  std::size_t at = first;
  while (at != std::string_view::npos && at + 1 < text.size()) {
    const std::size_t line_end = text.find('\n', at + 1);
    const std::string line(text.substr(at + 1, line_end == std::string_view::npos ? std::string_view::npos : line_end - at - 1));
    int n = 0;
    unsigned id = 0;
    double v = 0;
    if (version == 7 && rack::read_fx_line(line, s.fx)) {}
    else if (version >= 5 && version <= 6 && table && rack::read_legacy_line(*table, int(version), line, s.fx)) {}
    else if (morph::read_line(line, s.morph)) {}   // first: "morph corner 1 4097 0.5" would otherwise not read as a row only by luck
    else if (std::sscanf(line.c_str(), "preset %d", &n) == 1) s.preset = n;
    else if (std::sscanf(line.c_str(), "voices %d", &n) == 1) {}   // the retired Voices limit: read, ignored (no `continue`: `at` must move)
    else if (std::sscanf(line.c_str(), "%u %lf", &id, &v) == 2 && std::isfinite(v)) s.values.emplace_back(id, v);
    at = line_end;
  }
  r.migrated = s.fx.migrated;
  out = std::move(s);
  return true;
}

std::string load_json(const LoadReport& r) {
  std::string out = "{\"version\":" + std::to_string(r.version) + ",\"migrated\":" + (r.migrated ? "true" : "false");
  if (!r.refused.empty()) out += ",\"refused\":{\"reason\":" + quoted(r.refused) + "}";
  for (std::size_t i = 0; i < r.notes.size(); ++i) out += (i ? "," : ",\"notes\":[") + quoted(r.notes[i]);
  return out + (r.notes.empty() ? "}" : "]}");
}

std::vector<std::pair<std::uint32_t, double>> differences(const std::vector<std::uint32_t>& ids, const std::vector<double>& current,
                                                          const std::vector<double>& loaded) {
  std::vector<std::pair<std::uint32_t, double>> out;
  for (std::size_t i = 0; i < ids.size() && i < current.size() && i < loaded.size(); ++i)
    if (current[i] != loaded[i]) out.emplace_back(ids[i], current[i]);   // exact: the same v reloads to the same sound
  return out;
}

// ---- the polyphony cap -------------------------------------------------------------------------------------------
double capped_count_v(const horde::ParamInfo& row, double v, int cap) {
  if (row.steps < 2) return v;
  const double span = double(row.steps - 1);
  return row.lo + std::round(v * span) > cap ? (cap - row.lo) / span : v;
}

// ---- snapshots --------------------------------------------------------------------------------------------------
std::string observe_json(const FrameInputs& in, const Want& want) {
  const horde::GuiFrame* f = in.frame;
  // Section 3 rule 5: silence carries the last frame and "nothing sounding". While the engine is silent the plug-in
  // skips it, and the last frame it published may still show the tail's final voices.
  bool sounding = false;
  if (f && !in.engine_silent)
    for (const auto& v : f->voice) sounding = sounding || v.sounding;

  std::string out = "{\"sounding\":";
  out += sounding ? "true" : "false";
  out += ",\"voices\":[";
  bool first_voice = true;
  for (int i = 0; f && sounding && i < horde::kMaxVoices; ++i) {
    const horde::GuiVoice& v = f->voice[i];
    if (!v.sounding) continue;
    if (!first_voice) out += ',';
    first_voice = false;
    out += "{\"level\":";
    put_float(out, v.level);
    // RC-8 carries one stage per voice (the governing envelope's); the others aren't in the frame, and read as null.
    out += ",\"env\":[\"";
    out += stage_name(v.stage);
    out += "\",null,null,null],\"notes\":";
    const NoteSlot* n = in.notes ? &in.notes[i] : nullptr;
    if (n && n->active) {
      out += "{\"key\":" + std::to_string(n->key) + ",\"vel\":";
      put_num(out, n->velocity);
      out += ",\"gate\":";
      out += n->gate ? "true" : "false";
      out += '}';
    } else {
      out += "null";
    }
    out += ",\"osc\":[";
    for (int o = 0; o < horde::kOscillators; ++o) {
      if (o) out += ',';
      if (!want.osc[o]) { out += "null"; continue; }
      out += "{\"R\":";
      put_float(out, v.R[o]);
      out += ",\"psi\":";
      put_float(out, v.psi[o]);
      out += ",\"frame\":";
      put_float(out, v.frame[o]);
      if (want.members) {
        const int n_members = std::clamp(in.unison[o], 0, horde::kMaxMembers);
        out += ",\"phases\":[";
        for (int k = 0; k < n_members; ++k) {
          if (k) out += ',';
          put_float(out, v.member_phase[o][k]);
        }
        out += "],\"levels\":[";
        for (int k = 0; k < n_members; ++k) {
          if (k) out += ',';
          put_float(out, v.member_level[o][k]);
        }
        out += ']';
      }
      out += ",\"blades\":[";
      for (int b = 0; o < 2 && b < 2; ++b) {   // Osc 3 has no blades
        if (b) out += ',';
        out += "{\"pos\":";
        put_float(out, v.window_position[o][b]);
        out += ",\"width\":";
        put_float(out, v.window_width[o][b]);
        out += '}';
      }
      out += "]}";
    }
    out += "]}";
  }
  out += "],\"meters\":{";
  static const char* const kSources[] = {"osc1", "osc2", "sub", "noise", "osc3"};
  static_assert(std::size(kSources) == horde::kSources, "a source without a name");
  for (int s = 0; s < horde::kSources; ++s) {
    out += quoted(kSources[s]) + ":{\"peak\":";
    put_float(out, f ? f->meters.source[s].peak : 0.0f);
    out += ",\"clip\":";
    out += f && f->meters.source[s].clip ? "true" : "false";
    out += "},";
  }
  out += "\"out\":{\"peak\":";
  put_float(out, in.out_tapped ? in.out_peak : (f ? f->meters.output.peak : 0.0f));
  out += ",\"clip\":";
  out += f && f->meters.output.clip ? "true" : "false";
  out += '}';
  if (in.slot_meters) out += ",\"slots\":" + *in.slot_meters;   // B714: each rack slot's in and out, and its guard's count
  out += "},\"latches\":{\"clip\":";
  out += f && f->clip_latch ? "true" : "false";
  out += ",\"nonFinite\":";
  out += f && f->nonfinite_latch ? "true" : "false";
  // IF-9's operation counters, under the stub's names (engine-stub.js observe), so the page reads them unchanged.
  const horde::Counters c = f ? f->counters : horde::Counters{};
  out += "},\"counters\":{\"memberSamples\":" + std::to_string(c.member_samples) + ",\"edgesCorrected\":" + std::to_string(c.edges_corrected) +
         ",\"edgesLeftOver\":" + std::to_string(c.edges_left_over) + ",\"envelopeSteps\":" + std::to_string(c.envelope_steps) +
         ",\"voicesSounding\":" + std::to_string(sounding ? c.voices_sounding : 0u) + "}";
  if (want.summed && in.scope) {
    out += ",\"summed\":{\"rate\":";
    put_num(out, in.scope_rate);
    out += ",\"samples\":[";
    char b[24];
    for (int k = 0; k < in.scope_n; ++k) {
      // Nine digits: a float reads back exactly, so a test can hold the window to the output sample for sample.
      std::snprintf(b, sizeof b, "%s%.9g", k ? "," : "", std::isfinite(in.scope[k]) ? double(in.scope[k]) : 0.0);
      out += b;
    }
    out += "]}";
  }
  return out + "}";
}

std::string morph_json(const MorphFrame& m) {
  std::string out = "{\"x\":";
  put_num(out, m.x);
  out += ",\"y\":";
  put_num(out, m.y);
  out += ",\"dropped\":" + std::to_string(m.dropped) + ",\"unknown\":" + std::to_string(m.unknown);
  const auto pairs = [&](const std::vector<std::pair<std::string, double>>& list) {
    out += '{';
    for (std::size_t i = 0; i < list.size(); ++i) {
      if (i) out += ',';
      out += quoted(list[i].first) + ':';
      put_num(out, list[i].second);
    }
    out += '}';
  };
  if (m.settings) {
    out += ",\"settings\":{";
    for (int i = 0; i < morph::kSettings; ++i) {
      if (i) out += ',';
      out += quoted(morph::setting_row(i).key) + ':';
      put_num(out, m.settings[i]);
    }
    out += '}';
  }
  if (m.modes) {
    std::string modes, counts;
    for (const auto& [key, choice] : *m.modes) {
      if (choice.mode != horde::KeyMode::Follow) modes += (modes.empty() ? "" : ",") + quoted(key) + ":\"" + morph::mode_name(choice.mode) + '"';
      if (choice.count != horde::KeyCount::AsMorph) counts += (counts.empty() ? "" : ",") + quoted(key) + ':' + std::to_string(morph::count_number(choice.count));
    }
    out += ",\"modes\":{" + modes + "},\"counts\":{" + counts + '}';
  }
  if (m.corners[0] || m.corners[1] || m.corners[2] || m.corners[3]) {
    static const std::vector<std::pair<std::string, double>> kNone;
    out += ",\"corners\":[";
    for (int c = 0; c < 4; ++c) {
      if (c) out += ',';
      pairs(m.corners[c] ? *m.corners[c] : kNone);
    }
    out += ']';
  }
  if (m.ratios) {
    out += ",\"ratios\":[";
    for (int c = 0; c < 4; ++c) out += std::string(c ? "," : "") + '[' + quoted(m.ratios[c][0]) + ',' + quoted(m.ratios[c][1]) + ']';
    out += ']';
  }
  if (m.heard) {
    out += ",\"heard\":";
    pairs(*m.heard);
  }
  if (m.texts) out += ",\"texts\":[" + quoted(m.texts[0]) + ',' + quoted(m.texts[1]) + ']';
  if (m.levels) {
    out += ",\"levels\":[";
    for (int s = 0; s < horde::kSources; ++s) {
      if (s) out += ',';
      put_num(out, m.levels[s]);   // NaN reads as null: an engine without the morph level (horde_engine.h)
    }
    out += ']';
  }
  if (m.counters) {
    out += ",\"counters\":{\"refusedWaypoints\":" + std::to_string(m.counters->refused_waypoints) + ",\"refusedLocks\":" +
           std::to_string(m.counters->refused_locks) + ",\"droppedInputs\":" + std::to_string(m.counters->dropped_inputs) +
           ",\"droppedEvents\":" + std::to_string(m.counters->dropped_events) + '}';
  }
  if (m.waypoints) {
    out += ",\"waypoints\":{";
    for (std::size_t k = 0; k < m.waypoints->size(); ++k) {
      out += std::string(k ? "," : "") + quoted((*m.waypoints)[k].first) + ":[";
      const auto& pts = (*m.waypoints)[k].second;
      for (std::size_t i = 0; i < pts.size(); ++i) {
        out += i ? ",[" : "[";
        put_num(out, pts[i].x);
        out += ',';
        put_num(out, pts[i].y);
        out += ',';
        put_num(out, pts[i].v);
        out += ']';
      }
      out += ']';
    }
    out += '}';
  }
  if (m.law) out += std::string(",\"waypointLaw\":{\"law\":\"") + (*m.law == horde::WaypointLaw::Tin ? "tin" : "tps") + "\",\"clamp\":" + (m.clamp ? "true" : "false") + '}';
  if (m.locks) {
    out += ",\"locks\":{";
    for (std::size_t k = 0; k < m.locks->size(); ++k) {
      out += std::string(k ? "," : "") + quoted((*m.locks)[k].first) + ":[";
      for (int i = 0; i < 3; ++i) {
        if (i) out += ',';
        put_num(out, (*m.locks)[k].second[std::size_t(i)]);
      }
      out += ']';
    }
    out += '}';
  }
  if (m.sets) {
    out += ",\"sets\":[";
    for (std::size_t g = 0; g < m.sets->size(); ++g) {
      const HeardGroup& h = (*m.sets)[g];
      out += std::string(g ? "," : "") + "{\"group\":" + quoted(h.group ? h.group : "") + ",\"voice\":" + std::to_string(h.voice) + ",\"settings\":[";
      for (int k = 0; k < h.n; ++k) {
        out += std::string(k ? "," : "") + "{\"id\":" + std::to_string(h.id[k]) + ",\"target\":";
        put_num(out, h.target[k]);
        out += ",\"heard\":";
        put_num(out, h.heard[k]);
        out += '}';
      }
      out += "]}";
    }
    out += ']';
  }
  return out + '}';
}

std::string snapshot_json(const Pieces& p) {
  std::string out = "{\"ack\":" + std::to_string(p.ack) + ",\"observe\":" + (p.observe.empty() ? std::string("null") : p.observe);
  if (p.params) {
    out += ",\"params\":{";
    bool first = true;
    for (const auto& [key, v] : *p.params) {
      if (!first) out += ',';
      first = false;
      out += quoted(key) + ':';
      put_num(out, v);
    }
    out += '}';
  }
  if (!p.events.empty()) out += ",\"events\":" + p.events;
  if (!p.mod.empty()) out += ",\"mod\":" + p.mod;
  if (!p.mod_live.empty()) out += ",\"modLive\":" + p.mod_live;
  if (!p.mod_refused.empty()) out += ",\"modRefused\":" + p.mod_refused;
  if (p.preset_names) {
    out += ",\"presets\":{\"names\":";
    put_strings(out, *p.preset_names);
    out += ",\"index\":" + std::to_string(p.preset_index) + '}';
  }
  if (p.plugin_build) out += ",\"plugin\":{\"build\":" + quoted(*p.plugin_build) + '}';
  if (p.state) out += ",\"state\":" + quoted(*p.state);
  if (p.load) out += ",\"load\":" + *p.load;
  if (p.build || p.engine_hash) {
    out += ",\"hello\":{\"build\":" + quoted(p.build ? *p.build : "") + ",\"manifest_hash\":" + quoted(p.engine_hash ? *p.engine_hash : "");
    if (p.test_rows) out += ",\"preview\":" + test_rows_json(*p.test_rows);
    if (p.slots) out += ",\"slots\":" + *p.slots;
    out += '}';
  }
  if (p.mismatch) {
    if (p.mismatch->any) {
      out += ",\"mismatch\":{\"expected\":" + quoted(p.mismatch->expected) + ",\"got\":" + quoted(p.mismatch->got) + ",\"keys\":";
      put_strings(out, p.mismatch->keys);
      out += '}';
    } else {
      out += ",\"mismatch\":null";   // after a hello that matched: the page clears any banner
    }
  }
  if (p.refused_unknown || p.refused_reserved || p.refused_types) {
    static const std::vector<std::string> kNone;
    out += ",\"refused\":{\"unknown\":";
    put_strings(out, p.refused_unknown ? *p.refused_unknown : kNone);
    out += ",\"reserved\":";
    put_strings(out, p.refused_reserved ? *p.refused_reserved : kNone);
    out += ",\"types\":";
    put_strings(out, p.refused_types ? *p.refused_types : kNone);
    out += '}';
  }
  if (!p.morph.empty()) out += ",\"morph\":" + p.morph;   // last, and only when asked: every other member is unchanged
  return out + '}';
}

}  // namespace preview::bridge
