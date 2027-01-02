// The saved sound's reader and writer. See sound_document.h for the layout, the rules and the wiring plan.
#include "sound_document.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <locale.h>
#include <set>
#if defined(__APPLE__)
#include <xlocale.h>
#endif

namespace preview::sound {

#ifdef HORDE_SOUND_PLANTS
int g_plant = kNoPlant;
#endif

namespace {

// The second is a whole document's, the first a part another module wrote (a table's recipe), which sits five levels
// down: with one limit for both, a save could hold a recipe its own load refuses.
constexpr int kMaxDepth = 32, kMaxDocumentDepth = 48;
constexpr const char* kCornerName[4] = {"A", "B", "C", "D"};

// The C locale's strtod whatever the host set: one that calls setlocale would otherwise read "0.5" as 0.
double to_double(const char* s) {
#if defined(_WIN32)
  static const _locale_t c = _create_locale(LC_ALL, "C");
  return _strtod_l(s, nullptr, c);
#else
  static const locale_t c = newlocale(LC_ALL_MASK, "C", nullptr);
  return strtod_l(s, nullptr, c);
#endif
}

std::string quoted(std::string_view s) {
  constexpr char kHex[] = "0123456789abcdef";
  std::string o = "\"";
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') { o += '\\'; o += char(c); }
    else if (c == '\n') o += "\\n";
    else if (c < 0x20) { o += "\\u00"; o += kHex[c >> 4]; o += kHex[c & 15]; }
    else o += char(c);
  }
  return o + '"';
}

// RFC 8259's grammar and nothing else.
class Reader {
 public:
  Reader(std::string_view s, int max_depth) : s_(s), max_depth_(max_depth) {}
  std::string error;
  bool document(Json& out) {
    space();
    if (!value(out, 0)) return false;
    space();
    return at_ == s_.size() || fail("text after the document");
  }

 private:
  std::string_view s_;
  int max_depth_;
  std::size_t at_ = 0;

  char peek() const { return at_ < s_.size() ? s_[at_] : '\0'; }
  bool fail(const char* why) {
    if (error.empty()) error = at_ >= s_.size() ? "the text ends early" : std::string(why) + " at byte " + std::to_string(at_);
    return false;
  }
  void space() { while (at_ < s_.size() && (s_[at_] == ' ' || s_[at_] == '\t' || s_[at_] == '\n' || s_[at_] == '\r')) ++at_; }
  bool word(Json& v, Json::Kind kind, std::string_view w) {
    if (s_.substr(at_, w.size()) != w) return fail("not a value");
    v.kind = kind;
    v.text = w;
    at_ += w.size();
    return true;
  }
  bool digits() {
    const std::size_t from = at_;
    while (peek() >= '0' && peek() <= '9') ++at_;
    return at_ > from || fail("a number without digits");
  }
  bool number(Json& v) {
    const std::size_t from = at_;
    if (peek() == '-') ++at_;
    if (peek() == '0') ++at_;
    else if (!digits()) return false;
    if (peek() == '.') { ++at_; if (!digits()) return false; }
    if (peek() == 'e' || peek() == 'E') {
      ++at_;
      if (peek() == '+' || peek() == '-') ++at_;
      if (!digits()) return false;
    }
    v.kind = Json::Number;
    v.text = s_.substr(from, at_ - from);
    return std::isfinite(v.number()) || fail("a number too large to hold");
  }
  bool hex4(unsigned& cp) {
    cp = 0;
    for (int k = 0; k < 4; ++k, ++at_) {
      const char h = peek();
      const int d = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1;
      if (d < 0) return fail("a bad \\u escape");
      cp = cp * 16 + unsigned(d);
    }
    return true;
  }
  static void utf8(std::string& o, unsigned cp) {
    if (cp < 0x80) { o += char(cp); return; }
    if (cp < 0x800) o += char(0xC0 | (cp >> 6));
    else {
      if (cp < 0x10000) o += char(0xE0 | (cp >> 12));
      else { o += char(0xF0 | (cp >> 18)); o += char(0x80 | ((cp >> 12) & 0x3F)); }
      o += char(0x80 | ((cp >> 6) & 0x3F));
    }
    o += char(0x80 | (cp & 0x3F));
  }
  bool string(std::string& o) {
    for (++at_; at_ < s_.size();) {
      const unsigned char c = static_cast<unsigned char>(s_[at_]);
      if (c < 0x20) return fail("a control character in a string");
      ++at_;
      if (c == '"') return true;
      if (c != '\\') { o += char(c); continue; }
      const char e = peek();
      constexpr std::string_view kEscaped = "\"\\/bfnrt", kMeant = "\"\\/\b\f\n\r\t";
      if (const std::size_t hit = kEscaped.find(e); e && hit != std::string_view::npos) { o += kMeant[hit]; ++at_; continue; }
      if (e != 'u') return fail("a bad escape");
      ++at_;
      unsigned cp = 0, low = 0;
      if (!hex4(cp)) return false;
      if (cp >= 0xDC00 && cp < 0xE000) return fail("half a character");
      if (cp >= 0xD800 && cp < 0xDC00) {
        if (s_.substr(at_, 2) != "\\u") return fail("half a character");
        at_ += 2;
        if (!hex4(low)) return false;
        if (low < 0xDC00 || low >= 0xE000) return fail("half a character");
        cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
      }
      utf8(o, cp);
    }
    return fail("a string without its end");
  }
  bool array(Json& v, int depth) {
    v.kind = Json::Array;
    ++at_;
    space();
    if (peek() == ']') { ++at_; return true; }
    for (;;) {
      space();
      if (!value(v.items.emplace_back(), depth + 1)) return false;
      space();
      if (peek() == ']') { ++at_; return true; }
      if (peek() != ',') return fail("a list without its end");
      ++at_;
    }
  }
  bool object(Json& v, int depth) {
    v.kind = Json::Object;
    ++at_;
    space();
    if (peek() == '}') { ++at_; return true; }
    for (;;) {
      space();
      if (peek() != '"') return fail("a member without a name");
      auto& member = v.members.emplace_back();
      if (!string(member.first)) return false;
      space();
      if (peek() != ':') return fail("a member without a value");
      ++at_;
      space();
      if (!value(member.second, depth + 1)) return false;
      space();
      if (peek() == '}') break;
      if (peek() != ',') return fail("an object without its end");
      ++at_;
    }
    ++at_;
    // Sorted, not pairwise: a damaged megabyte of members must not take minutes.
    std::vector<std::string_view> names;
    for (const auto& m : v.members) names.push_back(m.first);
    std::sort(names.begin(), names.end());
    const auto twice = std::adjacent_find(names.begin(), names.end());
    if (twice == names.end()) return true;
    error = "the key " + quoted(twice->substr(0, 80)) + " is given twice";
    return false;
  }
  bool value(Json& v, int depth) {
    if (depth > max_depth_) return fail("nested too deep");
    switch (peek()) {
      case '{': return object(v, depth);
      case '[': return array(v, depth);
      case '"': v.kind = Json::String; return string(v.text);
      case 't': return word(v, Json::Bool, "true");
      case 'f': return word(v, Json::Bool, "false");
      case 'n': return word(v, Json::Null, "null");
      default: return number(v);
    }
  }
};

// ---- the document's reader ---------------------------------------------------------------------------------------------
// Damage found below the grammar: thrown out of read() alone, so no half-read value can be returned by a forgotten test.
struct Damage { std::string what; };

const Json& want(const Json& v, Json::Kind kind, const std::string& where) {
  constexpr const char* kWord[] = {"null", "true or false", "a number", "a text", "a list", "an object"};
  if (v.kind != kind) throw Damage{where + " must be " + kWord[kind]};
  return v;
}

// One object's members, taken by name; what nobody took is unknown to this build and is kept.
class Fields {
 public:
  Fields(const Json& object, std::string where) : object_(want(object, Json::Object, where)), where_(std::move(where)) {
    for (const auto& m : object_.members) left_.emplace(m.first, &m.second);
  }
  const Json* take(const std::string& name) {
    const auto it = left_.find(name);
    if (it == left_.end()) return nullptr;
    const Json* v = it->second;
    left_.erase(it);
    return v;
  }
  std::string text(const std::string& name, const std::string& fallback) {
    const Json* v = take(name);
    return v ? want(*v, Json::String, at(name)).text : fallback;
  }
  double number(const std::string& name) {
    const Json* v = take(name);
    if (!v) throw Damage{at(name) + " is missing"};
    return want(*v, Json::Number, at(name)).number();
  }
  std::size_t drop(bool (*gone)(std::string_view), Unknown* was = nullptr) {
    return gone ? std::erase_if(left_, [&](const auto& m) {
      const bool drop = gone(m.first);
      if (drop && was) was->emplace_back(m.first, text_of(*m.second));
      return drop;
    }) : 0;
  }
  std::string at(const std::string& name) const { return where_.empty() ? name : where_ + "." + name; }
  void rest(Unknown& keep, Notes& said) {
    if (HORDE_SOUND_PLANTED(kForgetUnknown)) return;
    for (const auto& m : object_.members) {
      if (!left_.count(m.first)) continue;
      keep.emplace_back(m.first, text_of(m.second));
      said.add(at(m.first.substr(0, 80)));
    }
  }

 private:
  const Json& object_;
  std::string where_;
  std::map<std::string_view, const Json*> left_;
};

std::string shown(const Key& k, double v);

double read_value(const Key& k, const Json& j, const std::string& where, Report& rep) {
  const auto refuse = [&](const std::string& got) {
    rep.adjusted.add(where + ": " + got + " is not a value this build knows; " + shown(k, k.def) + " instead");
    return k.def;
  };
  double v = 0;
  if (k.steps > 1 && j.kind == Json::Object) {   // a v off the option grid
    Fields f(j, where);
    v = f.number("v");
  } else if (k.steps > 1 && j.kind == Json::String) {
    const auto hit = std::find(k.options.begin(), k.options.end(), j.text);
    if (hit == k.options.end()) return refuse(quoted(j.text.substr(0, 80)));
    return double(hit - k.options.begin()) / double(k.steps - 1);
  } else {
    v = want(j, Json::Number, where).number();
    if (k.steps > 1) {
      const double i = v - k.first;
      if (i != std::floor(i) || i < 0 || i >= k.steps) return refuse(j.text.substr(0, 40));
      return i / double(k.steps - 1);
    }
  }
  const double in = std::clamp(v, k.lo, k.hi);
  if (in != v) rep.adjusted.add(where + ": " + number_text(v) + " is out of range; " + number_text(in) + " instead");
  return in;
}

void read_values(const Json* object, const Schema& schema, bool per_corner, const std::string& where, std::map<std::string, double>& out,
                 Unknown& unknown, Report& rep, std::map<std::string, int>* table_numbers = nullptr, Unknown* removed = nullptr) {
  static const Json kEmpty = [] { Json j; j.kind = Json::Object; return j; }();
  Fields f(object ? *object : kEmpty, where);
  for (const Key& k : schema.keys) {
    if (k.per_corner != per_corner) continue;
    const Json* v = f.take(k.name);
    if (!v) rep.defaulted.add(f.at(k.name) + " = " + shown(k, k.def));
    out[k.name] = v ? read_value(k, *v, f.at(k.name), rep) : k.def;
  }
  // Oscillator 3's table was a plain row until 2026-12-31, saved as its place in the list, so that is still read.
  if (table_numbers && !HORDE_SOUND_PLANTED(kNumberedTable))
    for (const auto& [slot, table] : schema.table_slots)
      if (const Json* v = f.take(slot)) (*table_numbers)[slot] = int(std::lround(std::clamp(want(*v, Json::Number, f.at(slot)).number(), 0.0, 1e6)));
  rep.removed += f.drop(schema.removed, removed);
  f.rest(unknown, rep.unknown);
}

void check_table(const Schema& schema, const Table& t, const std::string& where, Report& rep) {
  if (HORDE_SOUND_PLANTED(kQuietTable)) return;
  bool same_name = false;
  for (const Table& known : schema.tables) {
    if (!t.id.empty() && known.id == t.id) return;
    if (known.name != t.name) continue;
    if (t.id.empty()) return;
    same_name = true;
  }
  rep.tables.add(where + ": table " + quoted(t.name) + " (" + (t.id.empty() ? "no id" : t.id) + ") " +
                 (same_name ? "is a different table from the one of that name here" : "is not in this build or library") +
                 (t.recipe.empty() ? "" : "; the sound carries its recipe"));
}

Corner read_corner(const Json& j, int c, const Schema& schema, Report& rep) {
  // The places a report names leave the corner out, so a key missing from all four is said once.
  Corner out;
  Fields f(j, "corners");
  std::map<std::string, int> numbers;
  Unknown removed;
  read_values(f.take("params"), schema, true, "params", out.params, out.unknown_params, rep, &numbers, &removed);

  static const Json kEmpty = [] { Json e; e.kind = Json::Object; return e; }();
  const Json* texts = f.take("texts");
  Fields tf(texts ? *texts : kEmpty, "texts");
  for (const TextKey& k : schema.texts) {
    const Json* v = tf.take(k.name);
    std::string text = v ? want(*v, Json::String, tf.at(k.name)).text : k.def;
    if (!v) rep.defaulted.add(tf.at(k.name) + " = " + quoted(k.def));
    if (text.size() > k.max_bytes) {
      rep.adjusted.add(tf.at(k.name) + ": longer than " + std::to_string(k.max_bytes) + " bytes; " + quoted(k.def) + " instead");
      text = k.def;
    }
    out.texts[k.name] = std::move(text);
  }
  tf.rest(out.unknown_texts, rep.unknown);

  if (const Json* tables = f.take("tables"))
    for (const auto& [slot, v] : want(*tables, Json::Object, "tables").members) {
      Fields t(v, "tables." + slot);
      Table table;
      table.name = t.text("name", "");
      table.id = t.text("id", "");
      if (const Json* recipe = t.take("recipe")) table.recipe = text_of(*recipe);
      t.rest(table.unknown, rep.unknown);
      check_table(schema, table, std::string("corner ") + kCornerName[c] + " " + slot, rep);
      out.tables[slot] = std::move(table);
    }
  if (!schema.tables.empty())   // a place past the list plays its last, as the engine reads one
    for (const auto& [slot, i] : numbers) out.tables.emplace(slot, schema.tables[std::min(std::size_t(i), schema.tables.size() - 1)]);
  for (const auto& [slot, table] : schema.table_slots)
    if (out.tables.emplace(slot, table).second) rep.defaulted.add("tables." + slot + " = " + quoted(table.name));

  rep.missed = rep.missed || (schema.missed && schema.missed(out, removed));

  if (const Json* routes = f.take("routes"))
    for (const Json& v : want(*routes, Json::Array, "routes").items) {
      Fields r(v, "routes");
      Route route;
      route.source = r.text("source", "");
      route.target = r.text("target", "");
      route.depth = r.number("depth");
      r.rest(route.unknown, rep.unknown);
      out.routes.push_back(std::move(route));
    }
  f.rest(out.unknown, rep.unknown);
  return out;
}

KeyMorph read_key_morph(const Json& j, const std::string& where, const Schema& schema, Report& rep) {
  KeyMorph out;
  Fields f(j, where);
  out.mode = f.text("mode", "follow");
  if (out.mode != "follow" && out.mode != "quantum" && out.mode != "exempt") {
    rep.adjusted.add(where + ".mode: " + quoted(out.mode.substr(0, 80)) + " is not a mode this build knows; \"follow\" instead");
    out.mode = "follow";
  }
  if (const Json* count = f.take("count")) {
    const double n = want(*count, Json::Number, where + ".count").number();
    if (n == 0 || n == 2 || n == 4) out.count = int(n);
    else rep.adjusted.add(where + ".count: " + count->text.substr(0, 40) + " is not 0, 2 or 4; 0 instead");
  }
  if (const Json* points = f.take("points")) {
    for (const Json& p : want(*points, Json::Array, where + ".points").items) {
      if (want(p, Json::Array, where + ".points").items.size() != 3) throw Damage{where + ".points: a point is [x, y, v]"};
      double n[3];
      for (int i = 0; i < 3; ++i) n[i] = want(p.items[std::size_t(i)], Json::Number, where + ".points").number();
      out.points.push_back({n[0], n[1], n[2]});
    }
    if (out.points.size() > std::size_t(std::max(0, schema.max_points))) {   // whole, as MO-21 refuses a list; ADR-418 H5
      rep.adjusted.add(where + ".points: " + std::to_string(out.points.size()) + " points, at most " + std::to_string(schema.max_points) + "; none loaded");
      out.points.clear();
    }
  }
  if (const Json* lock = f.take("lock")) {
    if (want(*lock, Json::Array, where + ".lock").items.size() != 3) throw Damage{where + ".lock is [B, C, D]"};
    out.locked = true;
    for (int i = 0; i < 3; ++i) out.lock[i] = want(lock->items[std::size_t(i)], Json::Number, where + ".lock").number();
  }
  f.rest(out.unknown, rep.unknown);
  return out;
}

std::map<std::string, RackValue> read_rack_values(const Json* j, const std::string& where) {
  std::map<std::string, RackValue> out;
  if (!j) return out;
  for (const auto& [name, v] : want(*j, Json::Object, where).members) {
    const std::string at = where + "." + name;
    const std::size_t n = want(v, Json::Array, at).items.size();
    if (n != 1 && n != 2) throw Damage{at + " is [units, v]"};
    out[name] = {want(v.items[0], Json::Number, at).number(), n == 2 ? want(v.items[1], Json::Number, at).number() : NAN};
  }
  return out;
}

RackSlot read_slot(const Json& j, Report& rep) {
  Fields f(j, "rack");
  RackSlot out;
  out.module = f.text("module", "");
  if (out.module.empty()) throw Damage{"a rack slot names no module"};
  const std::string where = "rack." + out.module;
  out.version = f.text("version", "");
  out.origin = f.text("origin", "-");
  if (const Json* n = f.take("slot")) {
    const double d = want(*n, Json::Number, where + ".slot").number();
    if (d != std::floor(d) || std::abs(d) > 1e6) throw Damage{where + ".slot must be a whole number"};
    out.slot = int(d);
  }
  const Json* corners = f.take("corners");
  if (!corners || want(*corners, Json::Array, where + ".corners").items.size() != 4) throw Damage{where + " needs four corners"};
  for (int c = 0; c < 4; ++c) {
    Fields k(corners->items[std::size_t(c)], where + ".corners");
    RackCorner& at = out.corners[c];
    const Json* on = k.take("on");
    if (!on) rep.defaulted.add(where + ".on = false");
    at.on = on && want(*on, Json::Bool, where + ".on").text == "true";
    at.keys = read_rack_values(k.take("keys"), where + ".keys");
    at.chunk = k.text("chunk", "");
    k.rest(at.unknown, rep.unknown);
  }
  out.device = read_rack_values(f.take("device"), where + ".device");
  f.rest(out.unknown, rep.unknown);
  return out;
}

void read_sound(const Json& doc, const Schema& schema, Sound& s, Report& rep) {
  Fields f(doc, "");
  f.take("format");
  f.take("version");
  s.name = f.text("name", "");
  s.author = f.text("author", "");
  s.preset = f.text("preset", "");
  read_values(f.take("patch"), schema, false, "patch", s.patch, s.unknown_patch, rep);
  // Every document has four corners, so fewer is damage, not an older layout.
  const Json* corners = f.take("corners");
  if (!corners || want(*corners, Json::Array, "corners").items.size() != 4) throw Damage{"a sound needs four corners"};
  for (int c = 0; c < 4; ++c) s.corners[c] = read_corner(corners->items[std::size_t(c)], c, schema, rep);
  if (const Json* morph = f.take("morph")) {
    Fields m(*morph, "morph");
    const auto take = [&](const std::string& name) {
      if (const Json* v = m.take(name)) s.morph[name] = read_key_morph(*v, "morph." + name, schema, rep);
    };
    for (const Key& k : schema.keys) if (k.per_corner) take(k.name);
    for (const TextKey& k : schema.texts) take(k.name);
    for (const auto& [slot, table] : schema.table_slots) take(slot);   // a table is chosen per corner, so it morphs as a key does
    (void)m.drop(schema.removed);   // how a value that is gone followed the morph
    m.rest(s.unknown_morph, rep.unknown);
  }
  if (const Json* rack = f.take("rack"))
    for (const Json& v : want(*rack, Json::Array, "rack").items) s.rack.push_back(read_slot(v, rep));
  if (const Json* macros = f.take("macros"))
    for (const Json& v : want(*macros, Json::Array, "macros").items) {
      Fields m(v, "macros");
      Macro macro;
      macro.key = m.text("key", "");
      macro.label = m.text("label", "");
      macro.value = m.number("value");
      m.rest(macro.unknown, rep.unknown);
      s.macros.push_back(std::move(macro));
    }
  if (const Json* mod = f.take("mod")) s.mod = text_of(want(*mod, Json::Object, "mod"));
  f.rest(s.unknown, rep.unknown);
}

// ---- the writer ----------------------------------------------------------------------------------------------------------
std::string shown(const Key& k, double v) {
  if (k.steps > 1) {
    const double i = std::round(v * double(k.steps - 1));
    if (!(i >= 0 && i < k.steps) || i / double(k.steps - 1) != v) return "{\"v\": " + number_text(v) + "}";
    if (std::size_t(i) < k.options.size()) {   // two options of one name: the first is read by it, the other by its v
      const std::string& name = k.options[std::size_t(i)];
      return std::find(k.options.begin(), k.options.end(), name) == k.options.begin() + std::ptrdiff_t(i) ? quoted(name) : "{\"v\": " + number_text(v) + "}";
    }
    return number_text(i + k.first);
  }
  return number_text(v);
}

// One object or list, a member to a line, so a preset reads, and two versions of it compare, line by line.
class Block {
 public:
  Block(std::string& text, int depth, char open) : text_(text), depth_(depth), close_(open == '{' ? '}' : ']') { text_ += open; }
  std::string& item() {
    if (any_) text_ += ',';
    any_ = true;
    line(depth_ + 1);
    return text_;
  }
  std::string& member(std::string_view name) {
    item();
    return text_ += quoted(name) + ": ";
  }
  void unknown(const Unknown& list) { for (const auto& [name, json] : list) member(name) += json; }
  void end() {
    if (any_) line(depth_);
    text_ += close_;
  }

 private:
  void line(int depth) { text_ += '\n'; text_.append(std::size_t(depth), ' '); }
  std::string& text_;
  int depth_;
  char close_;
  bool any_ = false;
};

void write_values(std::string& t, int depth, const std::map<std::string, double>& values, const std::map<std::string_view, const Key*>& keys,
                  const Unknown& unknown, const std::string& where, bool drop_last, Notes& said) {
  Block b(t, depth, '{');
  for (auto it = values.begin(); it != values.end(); ++it) {
    if (drop_last && std::next(it) == values.end()) break;
    if (!std::isfinite(it->second)) {
      said.add(where + "." + it->first + " is not a number; left out");
      continue;
    }
    const auto key = keys.find(it->first);
    b.member(it->first) += key == keys.end() ? number_text(it->second) : shown(*key->second, it->second);
  }
  b.unknown(unknown);
  b.end();
}

void write_rack_values(std::string& t, int depth, const std::map<std::string, RackValue>& values, const std::string& where, Notes& said) {
  Block b(t, depth, '{');
  for (const auto& [name, v] : values) {
    if (!std::isfinite(v.units)) {
      said.add(where + "." + name + " is not a number; left out");
      continue;
    }
    b.member(name) += "[" + number_text(v.units) + (std::isfinite(v.v) ? ", " + number_text(v.v) : "") + "]";
  }
  b.end();
}

// Another module's member, laid out as this file lays out its own: a list or object of plain values on one line.
void write_tree(std::string& t, int depth, const Json& v) {
  const auto plain = [](const Json& x) { return x.items.empty() && x.members.empty(); };
  const bool flat = std::all_of(v.items.begin(), v.items.end(), plain) && std::all_of(v.members.begin(), v.members.end(), [&](const auto& m) { return plain(m.second); });
  if (flat || (v.kind != Json::Array && v.kind != Json::Object)) { t += text_of(v); return; }
  Block b(t, depth, v.kind == Json::Array ? '[' : '{');
  for (const Json& i : v.items) write_tree(b.item(), depth + 1, i);
  for (const auto& [name, m] : v.members) write_tree(b.member(name), depth + 1, m);
  b.end();
}

std::string inline_unknown(const Unknown& list) {
  std::string o;
  for (const auto& [name, json] : list) o += ", " + quoted(name) + ": " + json;
  return o;
}

}  // namespace

double Json::number() const { return to_double(text.c_str()); }
Json* Json::find(std::string_view key) {
  for (auto& m : members) if (m.first == key) return &m.second;
  return nullptr;
}

bool parse(std::string_view text, Json& out, std::string& error, bool document) {
  Reader r(text, document ? kMaxDocumentDepth : kMaxDepth);
  Json v;
  if (!r.document(v)) { error = r.error; return false; }
  out = std::move(v);
  return true;
}

std::string text_of(const Json& v) {
  std::string o;
  switch (v.kind) {
    case Json::Null: return "null";
    case Json::Bool: case Json::Number: return v.text;
    case Json::String: return quoted(v.text);
    case Json::Array:
      for (const Json& i : v.items) o += (o.empty() ? "" : ",") + text_of(i);
      return "[" + o + "]";
    case Json::Object:
      for (const auto& [name, m] : v.members) o += (o.empty() ? "" : ",") + quoted(name) + ":" + text_of(m);
      return "{" + o + "}";
  }
  return o;
}

std::string number_text(double d) {
  if (HORDE_SOUND_PLANTED(kRound)) d = std::round(d * 1e6) / 1e6;
  char b[40];
  return std::string(b, std::to_chars(b, b + sizeof b, d).ptr);   // no locale: a comma would not be JSON
}

void Notes::add(const std::string& what) {
  if (std::find(list.begin(), list.end(), what) != list.end()) return;
  if (list.size() < 512) list.push_back(what);
  else ++more;
}

Sound defaults(const Schema& schema) {
  Sound s;
  for (const Key& k : schema.keys) {
    if (!k.per_corner) s.patch[k.name] = k.def;
    else for (Corner& c : s.corners) c.params[k.name] = k.def;
  }
  for (Corner& c : s.corners) {
    for (const TextKey& k : schema.texts) c.texts[k.name] = k.def;
    for (const auto& [slot, table] : schema.table_slots) c.tables[slot] = table;
  }
  return s;
}

void carry_rack(const Sound& applied, Sound& captured) {
  if (HORDE_SOUND_PLANTED(kDropModule)) return;
  std::set<std::string> hosted;   // read before anything is carried: a document may hold two slots of a module we lack
  for (const RackSlot& r : captured.rack) hosted.insert(r.module);
  std::size_t at = 0;   // where the next carried slot goes: after the one it followed
  for (const RackSlot& from : applied.rack) {
    if (!hosted.count(from.module)) {
      captured.rack.insert(captured.rack.begin() + std::ptrdiff_t(at++), from);
      continue;
    }
    const auto to = std::find_if(captured.rack.begin(), captured.rack.end(), [&](const RackSlot& r) { return r.module == from.module; });
    at = std::size_t(to - captured.rack.begin()) + 1;
    for (int c = 0; c < 4; ++c) {
      RackCorner& corner = to->corners[c];
      corner.keys.insert(from.corners[c].keys.begin(), from.corners[c].keys.end());   // insert: a key the capture has stays
      if (corner.chunk.empty()) corner.chunk = from.corners[c].chunk;
      corner.unknown = from.corners[c].unknown;
    }
    to->device.insert(from.device.begin(), from.device.end());
    to->unknown = from.unknown;
  }
}

Report read(std::string_view text, const Schema& schema, Sound& out) { return read(text, schema, out, {}); }

Report read(std::string_view text, const Schema& schema, Sound& out, const std::vector<Migration>& migrations) {
  Report rep;
  const int current = int(migrations.size()) + 1;
  if (text.size() > kMaxBytes) {
    rep.error = "the text is " + std::to_string(text.size()) + " bytes, over the " + std::to_string(kMaxBytes) + " a sound may take";
    return rep;
  }
  Json doc;
  if (!parse(text, doc, rep.error, true)) return rep;
  const Json* format = doc.find("format");
  if (doc.kind != Json::Object || !format || format->kind != Json::String || format->text != "horde-sound") {
    rep.error = "this is not a horde sound";
    return rep;
  }
  const Json* version = doc.find("version");
  const double n = version && version->kind == Json::Number ? version->number() : 0;
  if (n != std::floor(n) || n < 1 || n > current) {
    rep.error = n > current ? "saved by a newer horde (version " + version->text.substr(0, 20) + "; this build reads up to " + std::to_string(current) + ")"
                            : std::string("the sound's version is missing or not one there has been");
    return rep;
  }
  rep.version = int(n);
  for (int v = rep.version; v < current; ++v)
    if (!migrations[std::size_t(v - 1)](doc, rep.error)) {
      if (rep.error.empty()) rep.error = "version " + std::to_string(v) + " could not be brought up to date";
      return rep;
    }
  Sound next;
  try {
    read_sound(doc, schema, next, rep);
  } catch (const Damage& d) {
    if (HORDE_SOUND_PLANTED(kHalfApply)) out = std::move(next);
    Report refused;   // the notes so far describe a sound nobody has
    refused.error = d.what;
    refused.version = rep.version;
    return refused;
  }
  out = std::move(next);
  rep.ok = true;
  return rep;
}

bool write(const Sound& s, const Schema& schema, std::string& out, Report* report) {
  Report local;
  Report& rep = report ? *report : local;
  rep = Report{};
  rep.version = kVersion;
  std::map<std::string_view, const Key*> keys;
  for (const Key& k : schema.keys) keys.emplace(k.name, &k);
  Notes& said = rep.adjusted;
  std::string t;
  Block top(t, 0, '{');
  top.member("format") += "\"horde-sound\"";
  top.member("version") += std::to_string(kVersion);
  top.member("name") += quoted(s.name);
  top.member("author") += quoted(s.author);
  top.member("preset") += quoted(s.preset);
  write_values(top.member("patch"), 1, s.patch, keys, s.unknown_patch, "patch", false, said);

  Block corners(top.member("corners"), 1, '[');
  for (int i = 0; i < 4; ++i) {
    const Corner& c = s.corners[HORDE_SOUND_PLANTED(kSwapCorner) && i < 2 ? 1 - i : i];
    Block b(corners.item(), 2, '{');
    write_values(b.member("params"), 3, c.params, keys, c.unknown_params, "params", HORDE_SOUND_PLANTED(kDropKey) && i == 2, said);
    Block texts(b.member("texts"), 3, '{');
    for (const auto& [name, text] : c.texts) texts.member(name) += quoted(text);
    texts.unknown(c.unknown_texts);
    texts.end();
    Block tables(b.member("tables"), 3, '{');
    for (const auto& [slot, table] : c.tables) {
      std::string& m = tables.member(slot) += "{\"name\": " + quoted(table.name) + ", \"id\": " + quoted(table.id);
      Json recipe;   // another module's text: read first, so a bad one can't spoil the whole save
      std::string why;
      if (!table.recipe.empty() && parse(table.recipe, recipe, why)) m += ", \"recipe\": " + text_of(recipe);
      else if (!table.recipe.empty()) said.add("table " + quoted(table.name) + ": its recipe can't be read (" + why + "); left out");
      m += inline_unknown(table.unknown) + "}";
    }
    tables.end();
    Block routes(b.member("routes"), 3, '[');
    for (const Route& r : c.routes) {
      if (!std::isfinite(r.depth)) { said.add("routes." + r.source + " to " + r.target + ": its depth is not a number; left out"); continue; }
      routes.item() += "{\"source\": " + quoted(r.source) + ", \"target\": " + quoted(r.target) + ", \"depth\": " + number_text(r.depth) +
                       inline_unknown(r.unknown) + "}";
    }
    routes.end();
    b.unknown(c.unknown);
    b.end();
  }
  corners.end();

  Block morph(top.member("morph"), 1, '{');
  for (const auto& [name, k] : s.morph) {
    std::string& m = morph.member(name) += "{\"mode\": " + quoted(k.mode) + ", \"count\": " + std::to_string(k.count);
    const bool points_ok = std::all_of(k.points.begin(), k.points.end(), [](const Point& p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.v); });
    const bool lock_ok = std::all_of(k.lock, k.lock + 3, [](double d) { return std::isfinite(d); });
    if (!points_ok) said.add("morph." + name + ".points: one is not a number; the list is left out");
    if (k.locked && !lock_ok) said.add("morph." + name + ".lock is not a number; left out");
    m += ", \"points\": [";
    if (points_ok)
      for (std::size_t i = 0; i < k.points.size(); ++i)
        m += std::string(i ? ", " : "") + "[" + number_text(k.points[i].x) + ", " + number_text(k.points[i].y) + ", " + number_text(k.points[i].v) + "]";
    m += ']';
    if (k.locked && lock_ok) m += ", \"lock\": [" + number_text(k.lock[0]) + ", " + number_text(k.lock[1]) + ", " + number_text(k.lock[2]) + "]";
    m += inline_unknown(k.unknown) + "}";
  }
  morph.unknown(s.unknown_morph);
  morph.end();

  Block rack(top.member("rack"), 1, '[');
  for (const RackSlot& r : s.rack) {
    const std::string where = "rack." + r.module;
    if (r.module.empty()) { said.add("a rack slot names no module; left out"); continue; }
    Block b(rack.item(), 2, '{');
    b.member("module") += quoted(r.module);
    b.member("version") += quoted(r.version);
    b.member("origin") += quoted(r.origin);
    b.member("slot") += std::to_string(r.slot);
    Block four(b.member("corners"), 3, '[');
    for (const RackCorner& c : r.corners) {
      Block k(four.item(), 4, '{');
      k.member("on") += c.on ? "true" : "false";
      write_rack_values(k.member("keys"), 5, c.keys, where + ".keys", said);
      if (!c.chunk.empty()) k.member("chunk") += quoted(c.chunk);
      k.unknown(c.unknown);
      k.end();
    }
    four.end();
    write_rack_values(b.member("device"), 3, r.device, where + ".device", said);
    b.unknown(r.unknown);
    b.end();
  }
  rack.end();

  Block macros(top.member("macros"), 1, '[');
  for (const Macro& m : s.macros) {
    if (!std::isfinite(m.value)) { said.add("macros." + m.key + " is not a number; left out"); continue; }
    macros.item() += "{\"key\": " + quoted(m.key) + ", \"label\": " + quoted(m.label) + ", \"value\": " + number_text(m.value) + inline_unknown(m.unknown) + "}";
  }
  macros.end();
  if (!s.mod.empty()) {
    Json mod;
    std::string why;
    if (parse(s.mod, mod, why) && mod.kind == Json::Object) write_tree(top.member("mod"), 1, mod);
    else said.add("mod can't be read (" + why + "); left out");
  }
  top.unknown(s.unknown);
  top.end();
  t += '\n';
  if (t.size() > kMaxBytes) {
    rep.error = "the sound takes " + std::to_string(t.size()) + " bytes, over the " + std::to_string(kMaxBytes) + " a load accepts";
    return false;
  }
  // The last word on "a save is always one that loads": the reader itself. What it would refuse here (a kept member
  // that has the name of one being written) is a fault in the caller, heard now and not when the project is opened.
  // So is what it would change: a key the caller forgot, a value or a list past what a load takes.
  Sound back;
  if (const Report heard = read(t, schema, back); !heard.ok) {
    rep.error = "the sound would not load again: " + heard.error;
    return false;
  } else if (!HORDE_SOUND_PLANTED(kQuietSave)) {
    rep.defaulted = heard.defaulted;
    for (const std::string& what : heard.adjusted.list) said.add(what);
    said.more += heard.adjusted.more;
    const auto lost = [&](const auto& had, const auto& has, const std::string& where) {   // misspelt, or held in the wrong place
      for (const auto& m : had) if (!has.count(m.first)) said.add(where + m.first + ": not a key this build reads there; a load would not play it");
    };
    lost(s.patch, back.patch, "patch.");
    lost(s.morph, back.morph, "morph.");
    for (int c = 0; c < 4; ++c) lost(s.corners[c].params, back.corners[c].params, "params."), lost(s.corners[c].texts, back.corners[c].texts, "texts.");
  }
  if (HORDE_SOUND_PLANTED(kTruncate)) t.resize(t.size() * 3 / 4);
  out = std::move(t);
  return rep.ok = true;
}

}  // namespace preview::sound
