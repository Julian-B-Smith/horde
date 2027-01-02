#include "sound_rows.h"

#include <algorithm>
#include <cmath>

#include "glide_voice.h"
#include "manifest/manifest.h"
#include "morph_core.h"
#include "tables.h"

namespace preview::sound {
namespace {

Key key_of(const horde::ParamInfo& row, double def, bool per_corner) {
  Key k;
  k.name = row.key;
  k.def = def;
  k.per_corner = per_corner;
  if (row.law == horde::Law::Step && row.steps > 1) {
    k.steps = row.steps;
    k.first = int(std::lround(row.lo));
    k.options = options_of(row);
  }
  return k;
}

// The blade engine's rows, most of them at rest in a sound that never used them. One was heard where its oscillator is on and
// a blade was, or where no table is chosen, which played the base wave then and plays a sine now.
bool blades_heard(const Corner& c, const Unknown& removed) {
  for (const char* osc : {"osc1.", "osc2."}) {
    const auto on = c.params.find(std::string(osc) + "on");
    if (on == c.params.end() || on->second < 0.5) continue;
    const auto table = c.tables.find(std::string(osc) + "table");
    for (const auto& [key, text] : removed) {
      if (key.compare(0, 5, osc)) continue;
      if (key.ends_with(".on") && text != "\"off\"") return true;
      if (key.ends_with(".baseWave") && text != "\"sine\"" && table != c.tables.end() && table->second.id == "none") return true;
    }
  }
  return false;
}

Schema build(const std::vector<const horde::ParamInfo*>& rows, const std::vector<double>& defaults) {
  Schema s;
  for (std::size_t m = 0; m < rows.size(); ++m) {
    if (rows[m]->reserved) continue;
    if (tables::is_table_key(rows[m]->key)) s.table_slots.emplace_back(rows[m]->key, table_of(*rows[m], defaults[m]));
    else s.keys.push_back(key_of(*rows[m], defaults[m], corner_row(*rows[m])));
  }
  for (int i = 0; i < morph::kSettings; ++i) s.keys.push_back(key_of(morph::setting_row(i), morph::default_v(i), false));
  for (const char* name : {"morph.x", "morph.y"}) {
    Key k;
    k.name = name;
    s.keys.push_back(k);
  }
  Key law;
  law.name = "morph.waypointLaw", law.steps = 2, law.options = {"tps", "tin"};
  Key clamp;
  clamp.name = "morph.waypointClamp", clamp.steps = 2, clamp.options = {"off", "on"}, clamp.def = 1;
  s.keys.push_back(law);
  s.keys.push_back(clamp);
  for (int i = kLaw; i < kGlideParams; ++i) {
    const GlideRow& row = glide_row(i);
    Key k;
    k.name = row.key;
    k.def = glide_v(i, row.def);
    if (row.stepped) {
      k.steps = int(glide_host_max(i)) + 1;
      k.first = int(std::lround(row.lo));
      for (int o = 0; o < k.steps; ++o) k.options.push_back(glide_option(i, o));
    } else {
      k.lo = row.lo, k.hi = row.hi;
    }
    s.keys.push_back(k);
  }
  if (auto engine = horde::make_engine())   // its texts before any state: what a document that names none gets
    for (int o = 0; o < 2; ++o) s.texts.push_back({o == 0 ? "osc1.ratios" : "osc2.ratios", engine->ratios(o), horde::kRatiosMaxBytes});
  s.removed = horde::removed_row;
  s.missed = blades_heard;
  for (int i = 0; i <= tables::count(); ++i) {
    Table t;
    t.name = tables::text(i);
    t.id = i == 0 ? "none" : "factory/" + t.name;   // the built-in tables carry no recipe hash (WT-45) yet; a name of theirs never changes
    s.tables.push_back(t);
  }
  return s;
}

}  // namespace

std::vector<std::string> options_of(const horde::ParamInfo& row) {
  std::vector<std::string> out;
  const std::size_t index = horde::param_index(row.id);
  const char* all = index == horde::kNoParam ? nullptr : horde::param_text(index).options;
  if (!all) return out;
  out.emplace_back();
  for (const char* c = all; *c; ++c) {
    if (*c == '|') out.emplace_back();
    else out.back() += *c;
  }
  return out;
}

bool corner_row(const horde::ParamInfo& row) { return !row.reserved && row.cls != horde::ParamClass::Device; }

const Schema& shell_schema(const std::vector<const horde::ParamInfo*>& rows, const std::vector<double>& defaults) {
  static const Schema schema = build(rows, defaults);
  return schema;
}

Table table_of(const horde::ParamInfo& row, double v) {
  const int i = std::clamp(int(std::lround(v * double(row.steps - 1))), 0, tables::count());   // past the set plays the last (tables.h)
  Table t;
  t.name = tables::text(i);
  t.id = i == 0 ? "none" : "factory/" + t.name;
  return t;
}
double table_v(const horde::ParamInfo& row, const Table& table, bool& known) {
  for (int i = 0; i <= tables::count(); ++i) {
    known = table.name == tables::text(i) && table.id == (i == 0 ? "none" : "factory/" + table.name);
    if (known) return double(i) / double(row.steps - 1);
  }
  return 0;
}

double glide_v(int param, double units) { return glide_row(param).stepped ? (units - glide_row(param).lo) / glide_host_max(param) : units; }
double glide_units(int param, double v) { return glide_row(param).stepped ? glide_row(param).lo + std::round(v * glide_host_max(param)) : v; }

std::vector<RackSlot> slots_of(const rack::FxState& fx) {
  std::vector<RackSlot> out;
  for (const rack::FxRecord& r : fx.slots) {
    RackSlot s;
    s.module = r.module, s.version = r.version, s.origin = r.origin, s.slot = r.n;
    for (int c = 0; c < 4; ++c) {
      s.corners[c].on = r.on[c];
      for (const rack::FxKey& k : r.keys[c]) s.corners[c].keys[k.address] = {k.units, k.v};
    }
    s.corners[0].chunk = r.patch;   // one per slot, in the corner the rack plays
    for (const rack::FxKey& k : r.device) s.device[k.address] = {k.units, k.v};
    out.push_back(std::move(s));
  }
  return out;
}

rack::FxState fx_of(const std::vector<RackSlot>& slots) {
  rack::FxState fx;
  for (const RackSlot& s : slots) {
    rack::FxRecord r;
    r.n = s.slot, r.module = s.module, r.version = s.version, r.origin = s.origin;
    for (int c = 0; c < 4; ++c) {
      r.on[c] = s.corners[c].on;
      for (const auto& [address, k] : s.corners[c].keys) {
        r.keys[c].push_back({address, k.units, k.v});
        r.bytes[c] += address.size() + 2 * sizeof(double);
      }
      r.bytes[c] += s.corners[c].chunk.size();
    }
    r.patch = s.corners[0].chunk;
    for (const auto& [address, k] : s.device) r.device.push_back({address, k.units, k.v});
    fx.slots.push_back(std::move(r));
  }
  return fx;
}

}  // namespace preview::sound
