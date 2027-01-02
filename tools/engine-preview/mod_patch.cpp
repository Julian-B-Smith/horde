// The shell's modulation patch: its text and its edits. See mod_patch.h.
#include "mod_patch.h"

#include <strings.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace preview::mod {
namespace {

using mapping::Curve;
using mapping::Instance;
using mapping::Kind;
using mapping::Polarity;
using mapping::Refusal;
using mapping::Route;
using mapping::Routes;
using mapping::Row;
using mapping::Target;
using sound::Json;

constexpr const char* kCorner[kCorners] = {"A", "B", "C", "D"};
constexpr const char* kPolarity[] = {"unipolar", "bipolar", "inverse", "control"};
constexpr const char* kCurve[] = {"linear", "exponential", "logarithmic"};

struct Damage { std::string what; };

const char* short_key(int param) { return std::strchr(mapping::row(param).key, '.') + 1; }   // "lfo2.rate" -> "rate"

const Json& want(const Json& v, Json::Kind kind, const std::string& where) {
  if (v.kind != kind) throw Damage{"mod." + where + " is the wrong type"};
  return v;
}
Json quoted_of(const std::string& s) {
  Json j;
  j.kind = Json::String, j.text = s;
  return j;
}
std::string q(const std::string& s) { return sound::text_of(quoted_of(s)); }

double clamped(double x, double lo, double hi, const std::string& where, std::vector<std::string>& said) {
  const double y = std::clamp(x, lo, hi);
  if (y != x) said.push_back("mod." + where + " clamped to its range");
  return y;
}

// The members of one object: those taken by name, and the rest for the next save.
class Members {
 public:
  Members(const Json& v, std::string where) : v_(want(v, Json::Object, where)), taken_(v.members.size(), false), where_(std::move(where)) {}
  const Json* take(std::string_view name) {
    for (std::size_t i = 0; i < v_.members.size(); ++i)
      if (v_.members[i].first == name) return taken_[i] = true, &v_.members[i].second;
    return nullptr;
  }
  void rest(sound::Unknown& out, std::vector<std::string>& said) const {
    for (std::size_t i = 0; i < v_.members.size(); ++i)
      if (!taken_[i]) out.emplace_back(v_.members[i].first, sound::text_of(v_.members[i].second)), said.push_back("mod." + where_ + ": " + v_.members[i].first + " is not known here, and kept");
  }
 private:
  const Json& v_;
  std::vector<bool> taken_;
  std::string where_;
};

std::string name_of(const Routes& r, const Route& route) {
  const char* source = mapping::source_row(route.source).id;
  if (route.target.kind != Kind::Depth) return std::string(source) + ">" + route.target.key;
  const Route* onto = r.find(route.target.id);
  return std::string(source) + ">" + (onto ? name_of(r, *onto) : "?");
}
const Route* route_at(const Routes& r, int source, const Target& t) {
  for (int i = 0; i < r.size(); ++i)
    if (r[i].source == source && r[i].target.kind == t.kind && r[i].target.id == t.id) return &r[i];
  return nullptr;
}

std::string four(const double* v) { return "[" + sound::number_text(v[0]) + "," + sound::number_text(v[1]) + "," + sound::number_text(v[2]) + "," + sound::number_text(v[3]) + "]"; }
void read_four(const Json* v, double (&out)[kCorners], const std::string& where) {
  if (!v) return;
  if (want(*v, Json::Array, where).items.size() != std::size_t(kCorners)) throw Damage{"mod." + where + " is not four values"};
  for (int c = 0; c < kCorners; ++c) out[c] = want(v->items[std::size_t(c)], Json::Number, where).number();
}
std::uint32_t seed_from(const Json& v, const std::string& where, std::vector<std::string>& said) {
  return std::uint32_t(clamped(std::floor(want(v, Json::Number, where).number()), 0, 4294967295.0, where, said));
}

void read_route(const Json& v, const FindTarget& find, Patch& p, Kept& kept, std::vector<std::string>& said) {
  Members m(v, "routes");
  const Json *source = m.take("source"), *target = m.take("target"), *corners = m.take("corners");
  if (!source || !target || !corners) throw Damage{"mod.routes: a route needs a source, a target and its corners"};
  const std::string from = want(*source, Json::String, "routes.source").text, to = want(*target, Json::String, "routes.target").text, name = from + ">" + to;
  want(*corners, Json::Object, "routes.corners");
  const auto keep = [&](const std::string& why) {
    kept.routes.push_back(sound::text_of(v));
    said.push_back("route " + from + " to " + to + ": " + why + "; not played by this build, and kept in the sound");
  };
  RouteEdit e;
  std::string own;
  Target t;
  if (!name_route(from, to, e, own)) return keep("a source this build lacks");
  if (!find(own, t)) return keep("a target this build lacks");
  Members at(*corners, "routes " + name);
  bool any = false;
  for (int c = 0; c < kCorners; ++c) {
    const Json* one = at.take(kCorner[c]);
    if (!one) continue;
    const std::string where = "routes " + name + " " + kCorner[c];
    Members f(*one, where);
    e.corner = std::int8_t(c), e.has = 0;
    const auto number = [&](const char* key, double& out, RouteEdit::Has bit) {
      const Json* x = f.take(key);
      if (!x) return;
      out = clamped(want(*x, Json::Number, where + "." + key).number(), 0, 1, where + "." + key, said);
      e.has |= bit;
    };
    number("depth", e.depth, RouteEdit::kDepth), number("lo", e.lo, RouteEdit::kLo), number("hi", e.hi, RouteEdit::kHi);
    if (const Json* x = f.take("polarity")) {
      if (polarity_of(want(*x, Json::String, where).text, e.polarity)) e.has |= RouteEdit::kPolarity;
      else said.push_back("mod." + where + ": no polarity " + x->text);
    }
    if (const Json* x = f.take("curve")) {
      if (curve_of(want(*x, Json::String, where).text, e.curve)) e.has |= RouteEdit::kCurve;
      else said.push_back("mod." + where + ": no curve " + x->text);
    }
    sound::Unknown lost;   // inside a corner: said, and not kept
    f.rest(lost, said);
    const Refusal no = edit_routes(p.routes, t, e);
    if (no != Refusal::None) return any ? void(said.push_back("mod." + where + ": " + mapping::refusal_text(no))) : keep(mapping::refusal_text(no));
    any = true;
  }
  if (!any) return keep("in no corner");
  sound::Unknown own_members;
  m.rest(own_members, said);
  if (!own_members.empty()) kept.members.emplace_back(name, std::move(own_members));
}

void read_lfo(const Json& v, int n, Patch& p, Kept& kept, std::vector<std::string>& said) {
  const std::string at = "lfo" + std::to_string(n + 1);
  Members m(v, at);
  for (int k = 0; k < mapping::kLfoParams; ++k) {
    const int param = n * mapping::kLfoParams + k;
    const Row& row = mapping::row(param);
    const Json* four_of = m.take(short_key(param));
    if (!four_of) { said.push_back("mod." + std::string(row.key) + " is missing: its default"); continue; }
    if (want(*four_of, Json::Array, row.key).items.size() != std::size_t(kCorners)) throw Damage{"mod." + std::string(row.key) + " is not four values"};
    for (int c = 0; c < kCorners; ++c) {
      const Json& one = four_of->items[std::size_t(c)];
      if (!row.stepped) { p.value[param][c] = clamped(want(one, Json::Number, row.key).number(), row.lo, row.hi, row.key, said); continue; }
      int found = -1;
      for (int i = 0; i <= int(row.hi); ++i)
        if (option(param, i) == want(one, Json::String, row.key).text) found = i;
      if (found >= 0) p.value[param][c] = found;
      else said.push_back("mod." + std::string(row.key) + ": no option " + one.text + ": its default");
    }
  }
  if (const Json* points = m.take("points")) {
    mapping::Shape s;
    if (want(*points, Json::Array, at + ".points").items.size() > std::size_t(mapping::kPoints)) throw Damage{"mod." + at + ".points: more than " + std::to_string(mapping::kPoints)};
    for (const Json& one : points->items) {
      Members f(one, at + ".points");
      mapping::Shape::Point& to = s.p[s.n++];
      to.id = std::uint32_t(s.n - 1);
      if (const Json* id = f.take("id")) to.id = seed_from(*id, at + ".points.id", said);
      read_four(f.take("t"), to.t, at + ".points.t"), read_four(f.take("y"), to.y, at + ".points.y"), read_four(f.take("u"), to.u, at + ".points.u");
      sound::Unknown lost;
      f.rest(lost, said);
    }
    p.shape[n] = s;
  }
  if (const Json* seed = m.take("seed")) p.seed[n] = seed_from(*seed, at + ".seed", said);
  m.rest(kept.lfo[n], said);
}

}  // namespace

Patch::Patch() {
  for (int i = 0; i < mapping::kParams; ++i)
    for (double& v : value[i]) v = mapping::row(i).def;
  for (mapping::Shape& s : shape) s = mapping::sine_shape();
  for (int n = 0; n <= kLfos; ++n) seed[n] = n < kLfos ? std::uint32_t(n + 1) : 1;   // the core's own
}

void apply(const Patch& p, mapping::Mapping& to) {
  for (int n = 0; n < kLfos; ++n) {
    for (int k = 0; k < mapping::kLfoParams; ++k)
      for (int c = 0; c < kCorners; ++c) to.set_lfo(n, k, p.value[n * mapping::kLfoParams + k][c], c);
    to.set_shape(n, p.shape[n]);
  }
  for (int n = 0; n <= kLfos; ++n) to.set_seed(n, p.seed[n]);
  for (int i = 0; i < kMacros; ++i) to.set_macro(i, p.value[kMacroRow + i][0]);
  to.set_routes(p.routes);
}

// ---- rows ------------------------------------------------------------------------------------------------------------
double host_max(int param) { return mapping::row(param).stepped ? mapping::row(param).hi : 1; }   // a stepped row starts at 0
double host_of(int param, double units) { return mapping::row(param).stepped ? units : mapping::to_v(mapping::row(param), units); }
double units_of(int param, double host) { return mapping::row(param).stepped ? std::round(host) : mapping::from_v(mapping::row(param), host); }
std::string option(int param, int index) {
  const char* at = mapping::row(param).options;
  for (; index > 0 && at; --index) at = std::strchr(at, ','), at = at ? at + 1 : nullptr;
  if (!at || index < 0) return "";
  const char* end = std::strchr(at, ',');
  return end ? std::string(at, end) : std::string(at);
}
void row_text(int param, double host, char* out, std::size_t size) {
  const Row& row = mapping::row(param);
  host = std::clamp(host, 0.0, host_max(param));
  if (row.stepped) std::snprintf(out, size, "%s", option(param, int(std::lround(host))).c_str());
  else std::snprintf(out, size, row.unit[0] ? "%.3g %s" : "%.3g", units_of(param, host), row.unit);
}
bool row_from_text(int param, const char* text, double& host) {
  const Row& row = mapping::row(param);
  if (row.stepped) {
    for (int i = 0; i <= int(row.hi); ++i)
      if (!strcasecmp(option(param, i).c_str(), text)) return host = i, true;
    return false;
  }
  char* end = nullptr;
  const double units = std::strtod(text, &end);
  if (end == text || !std::isfinite(units)) return false;
  host = mapping::to_v(row, units);
  return true;
}

// ---- edits -----------------------------------------------------------------------------------------------------------
int source_of(std::string_view id) {
  for (int i = 0; i < mapping::kSources; ++i)
    if (id == mapping::source_row(i).id) return i;
  return -1;
}
bool polarity_of(std::string_view name, Polarity& out) {
  for (int i = 0; i < 4; ++i)
    if (name == kPolarity[i]) return out = Polarity(i), true;
  return false;
}
bool curve_of(std::string_view name, Curve& out) {
  for (int i = 0; i < 3; ++i)
    if (name == kCurve[i]) return out = Curve(i), true;
  return false;
}
bool name_route(std::string_view source, std::string_view target, RouteEdit& e, std::string& own) {
  const int from = source_of(source);
  if (from < 0) return false;
  const std::size_t over = target.find('>');
  if (over == std::string_view::npos) {
    e.source = std::uint8_t(from), e.wire = -1, own = target;
    return true;
  }
  const int moved = source_of(target.substr(0, over));
  own = target.substr(over + 1);
  if (moved < 0 || own.find('>') != std::string::npos) return false;
  e.source = std::uint8_t(moved), e.wire = std::int8_t(from);
  return true;
}

Refusal edit_routes(Routes& r, const Target& target, const RouteEdit& e) {
  const Route* at = route_at(r, e.source, target);
  int source = e.source;
  Target t = target;
  if (e.wire >= 0) {
    if (!at) return Refusal::NoRoute;
    source = e.wire, t = mapping::depth_target(at->uid);
    at = route_at(r, source, t);
  }
  if (e.remove) return at ? r.remove(at->uid, e.corner) : Refusal::NoRoute;
  // Tried on a copy: a refused setting must not leave behind the route made for it.
  Routes next = r;
  const unsigned corners = e.corner < 0 ? 15u : 1u << e.corner;
  std::uint32_t uid = 0;
  const Refusal made = next.add(source, t, corners, &uid);
  if (made != Refusal::None && made != Refusal::Exists) return made;
  for (int c = 0; e.has && c < kCorners; ++c) {
    if (!(corners >> c & 1)) continue;
    Instance in = next.find(uid)->corner[c];
    if (e.has & RouteEdit::kDepth) in.depth = e.depth;
    if (e.has & RouteEdit::kPolarity) in.polarity = e.polarity;
    if (e.has & RouteEdit::kCurve) in.curve = e.curve;
    if (e.has & RouteEdit::kLo) in.lo = e.lo;
    if (e.has & RouteEdit::kHi) in.hi = e.hi;
    if (const Refusal no = next.set(uid, c, in); no != Refusal::None) return no;
  }
  r = next;
  return Refusal::None;
}

// ---- the page's messages ---------------------------------------------------------------------------------------------
bool read_route_message(std::string_view json, RouteEdit& e, std::string& own_target, std::string& error) {
  Json doc;
  if (!sound::parse(json, doc, error)) return false;
  const auto text = [&](const char* key) { const Json* v = doc.find(key); return v && v->kind == Json::String ? v->text : std::string(); };
  const std::string op = text("op");
  if (op != "set" && op != "remove") return error = "op is neither set nor remove", false;
  e = RouteEdit{};
  e.remove = op == "remove";
  if (!name_route(text("source"), text("target"), e, own_target)) return error = "no source " + text("source") + " for " + text("target"), false;
  if (const Json* corner = doc.find("corner")) {
    const double c = corner->kind == Json::Number ? corner->number() : -1;
    if (c != 0 && c != 1 && c != 2 && c != 3) return error = "corner is not 0 to 3", false;
    e.corner = std::int8_t(c);
  }
  bool ok = true;
  const auto number = [&](const char* key, double& out, RouteEdit::Has bit) {
    const Json* v = doc.find(key);
    if (!v) return;
    if (v->kind == Json::Number) out = v->number(), e.has |= bit;
    else ok = false, error = std::string(key) + " is not a number";
  };
  number("depth", e.depth, RouteEdit::kDepth), number("lo", e.lo, RouteEdit::kLo), number("hi", e.hi, RouteEdit::kHi);
  if (doc.find("polarity")) {
    if (polarity_of(text("polarity"), e.polarity)) e.has |= RouteEdit::kPolarity;
    else ok = false, error = "no polarity " + text("polarity");
  }
  if (doc.find("curve")) {
    if (curve_of(text("curve"), e.curve)) e.has |= RouteEdit::kCurve;
    else ok = false, error = "no curve " + text("curve");
  }
  return ok;
}
bool read_shape_message(std::string_view json, int& lfo, mapping::Shape& out, std::string& error) {
  Json doc;
  if (!sound::parse(json, doc, error)) return false;
  const Json *which = doc.find("lfo"), *points = doc.find("points");
  const double n = which && which->kind == Json::Number ? which->number() : 0;
  if (n != 1 && n != 2 && n != 3 && n != 4) return error = "lfo is not 1 to 4", false;
  if (!points || points->kind != Json::Array || points->items.size() > std::size_t(mapping::kPoints)) return error = "points is not a list of at most " + std::to_string(mapping::kPoints), false;
  lfo = int(n) - 1;
  out = mapping::Shape{};
  for (Json& one : const_cast<Json*>(points)->items) {
    mapping::Shape::Point& p = out.p[out.n];
    p.id = std::uint32_t(out.n++);
    if (const Json* id = one.find("id"); id && id->kind == Json::Number) p.id = std::uint32_t(std::clamp(id->number(), 0.0, 4294967295.0));
    const auto four_of = [&](const char* key, double (&to)[kCorners], bool needed) {
      const Json* v = one.find(key);
      if (!v) return !needed;
      if (v->kind == Json::Array && v->items.size() == std::size_t(kCorners)) {
        for (int c = 0; c < kCorners; ++c) {
          if (v->items[std::size_t(c)].kind != Json::Number) return false;
          to[c] = v->items[std::size_t(c)].number();
        }
        return true;
      }
      for (double& x : to) x = v->number();
      return v->kind == Json::Number;
    };
    if (!four_of("t", p.t, true) || !four_of("y", p.y, true) || !four_of("u", p.u, false)) return error = "a point's t, y or u is not a number or four", false;
  }
  return true;
}

// ---- the text --------------------------------------------------------------------------------------------------------
std::string write(const Patch& p, const Kept* kept) {
  static const Kept none;
  const Kept& k = kept ? *kept : none;
  const auto unknown = [](const sound::Unknown& list) {
    std::string o;
    for (const auto& [name, json] : list) o += "," + q(name) + ":" + json;
    return o;
  };
  std::string o = "{\"routes\":[";
  bool first = true;
  // A depth route after the route it moves, which is the order a read needs: add() refuses a wire onto nothing.
  for (const bool wires : {false, true})
    for (int i = 0; i < p.routes.size(); ++i) {
      const Route& r = p.routes[i];
      if ((r.target.kind == Kind::Depth) != wires) continue;
      const std::string name = name_of(p.routes, r), source = mapping::source_row(r.source).id;
      o += std::string(first ? "" : ",") + "{\"source\":" + q(source) + ",\"target\":" + q(name.substr(source.size() + 1)) + ",\"corners\":{";
      first = false;
      bool any = false;
      for (int c = 0; c < kCorners; ++c) {
        const Instance& in = r.corner[c];
        if (!in.on || (HORDE_SOUND_PLANTED(kDropRouteCorner) && any)) continue;
        o += std::string(any ? "," : "") + "\"" + kCorner[c] + "\":{\"depth\":" + sound::number_text(in.depth) + ",\"polarity\":\"" + kPolarity[int(in.polarity)] + "\",\"curve\":\"" +
             kCurve[int(in.curve)] + "\",\"lo\":" + sound::number_text(in.lo) + ",\"hi\":" + sound::number_text(in.hi) + "}";
        any = true;
      }
      o += "}";
      for (const auto& [at, list] : k.members)
        if (at == name) o += unknown(list);
      o += "}";
    }
  for (const std::string& r : k.routes) o += (first ? "" : ",") + r, first = false;
  o += "],\"lfo\":[";
  for (int n = 0; n < kLfos; ++n) {
    o += n ? ",{" : "{";
    for (int i = 0; i < mapping::kLfoParams; ++i) {
      const int param = n * mapping::kLfoParams + i;
      o += "\"" + std::string(short_key(param)) + "\":";
      if (!mapping::row(param).stepped) { o += four(p.value[param]) + ","; continue; }
      for (int c = 0; c < kCorners; ++c) o += (c ? "," : "[") + q(option(param, int(p.value[param][c])));
      o += "],";
    }
    o += "\"points\":[";
    for (int i = 0; i < p.shape[n].n; ++i) {
      const mapping::Shape::Point& at = p.shape[n].p[i];
      o += std::string(i ? "," : "") + "{\"id\":" + std::to_string(at.id) + ",\"t\":" + four(at.t) + ",\"y\":" + four(at.y) + ",\"u\":" + four(at.u) + "}";
    }
    o += "],\"seed\":" + std::to_string(p.seed[n]) + unknown(k.lfo[n]) + "}";
  }
  o += "],\"macros\":[";
  for (int i = 0; i < kMacros; ++i) o += (i ? "," : "") + sound::number_text(p.value[kMacroRow + i][0]);
  return o + "],\"randomSeed\":" + std::to_string(p.seed[kLfos]) + unknown(k.unknown) + "}";
}

bool read(std::string_view text, const FindTarget& find, Patch& out, Kept& kept, std::vector<std::string>& said, std::string& error) {
  Json doc;
  if (!sound::parse(text, doc, error)) return false;
  Patch p;
  Kept k;
  std::vector<std::string> notes;
  const FindTarget known = [&](const std::string& key, Target& t) {   // the LFOs' own rows, then the shell's
    for (int i = 0; i < kMacroRow; ++i)
      if (key == mapping::row(i).key) return t = mapping::lfo_target(i / mapping::kLfoParams, i % mapping::kLfoParams), true;
    return find(key, t);
  };
  try {
    Members m(doc, "");
    if (const Json* routes = m.take("routes")) {
      want(*routes, Json::Array, "routes");
      for (const bool wires : {false, true})   // a hand-edited list may hold a wire before its route
        for (const Json& r : routes->items) {
          const Json* target = r.kind == Json::Object ? const_cast<Json&>(r).find("target") : nullptr;
          if ((target && target->text.find('>') != std::string::npos) == wires) read_route(r, known, p, k, notes);
        }
    }
    if (const Json* lfo = m.take("lfo")) {
      if (want(*lfo, Json::Array, "lfo").items.size() != std::size_t(kLfos)) throw Damage{"mod.lfo is not four LFOs"};
      for (int n = 0; n < kLfos; ++n) read_lfo(lfo->items[std::size_t(n)], n, p, k, notes);
    }
    if (const Json* macros = m.take("macros")) {
      if (want(*macros, Json::Array, "macros").items.size() != std::size_t(kMacros)) throw Damage{"mod.macros is not eight values"};
      for (int i = 0; i < kMacros; ++i)
        for (double& v : p.value[kMacroRow + i]) v = clamped(want(macros->items[std::size_t(i)], Json::Number, "macros").number(), 0, 1, mapping::row(kMacroRow + i).key, notes);
    }
    if (const Json* seed = m.take("randomSeed")) p.seed[kLfos] = seed_from(*seed, "randomSeed", notes);
    m.rest(k.unknown, notes);
  } catch (const Damage& d) {
    error = d.what;
    return false;
  }
  out = p, kept = std::move(k);
  said.insert(said.end(), notes.begin(), notes.end());
  return true;
}

void add_old_routes(const std::vector<sound::Route>& old, int corner, const double velocity[2], const FindTarget& find, Patch& p, Kept& kept, std::vector<std::string>& said) {
  struct Sum { int env; std::string key; double depth; };
  std::vector<Sum> sums;
  for (const sound::Route& r : old) {
    const int env = r.source == "env2" ? 2 : r.source == "env3" ? 3 : 0;
    Target t;
    if (!env || !find(r.target, t)) {
      std::string one;
      for (int c = corner < 0 ? 0 : corner; c < (corner < 0 ? kCorners : corner + 1); ++c)
        one += std::string(one.empty() ? "" : ",") + "\"" + kCorner[c] + "\":{\"depth\":" + sound::number_text(std::fabs(r.depth)) + ",\"polarity\":\"" + (r.depth < 0 ? "inverse" : "unipolar") + "\"}";
      one += "}";
      for (const auto& [name, json] : r.unknown) one += "," + q(name) + ":" + json;
      kept.routes.push_back("{\"source\":" + q(r.source) + ",\"target\":" + q(r.target) + ",\"corners\":{" + one + "}");
      said.push_back("route " + r.source + " to " + r.target + ": not played by this build, and kept in the sound");
      continue;
    }
    const auto at = std::find_if(sums.begin(), sums.end(), [&](const Sum& s) { return s.env == env && s.key == r.target; });
    if (at == sums.end()) sums.push_back({env, r.target, r.depth});
    else at->depth += r.depth;
  }
  for (const Sum& s : sums) {
    Target t;
    (void)find(s.key, t);
    const double a = velocity[s.env - 2], depth = std::fabs(s.depth);
    if (depth > 1) said.push_back("route env" + std::to_string(s.env) + " to " + s.key + ": its depth " + sound::number_text(depth) + " is more than the whole range, which is the most a route moves");
    RouteEdit e;
    e.corner = std::int8_t(corner);
    e.source = std::uint8_t(s.env == 2 ? mapping::kEnv2 : mapping::kEnv3), e.has = RouteEdit::kDepth | RouteEdit::kPolarity;
    e.polarity = s.depth < 0 ? Polarity::Inverse : Polarity::Unipolar;
    e.depth = depth * (1 - a);
    Refusal no = edit_routes(p.routes, t, e);
    if (no == Refusal::None && a > 0) {   // the envelope's velocity row, now the ruled source is the level before it (X58)
      e.wire = mapping::kVelocity, e.polarity = Polarity::Unipolar, e.depth = depth * a;
      no = edit_routes(p.routes, t, e);
    }
    if (no != Refusal::None) said.push_back("route env" + std::to_string(s.env) + " to " + s.key + ": " + mapping::refusal_text(no));
  }
}

}  // namespace preview::mod
