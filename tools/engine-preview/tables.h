#pragma once
// The engine's wavetables as this shell shows them: oscN.table is 0 for none, then the factory tables in order. The row is
// wider than the set, so that adding a table moves no saved song and no automation (the engine's manifest.h, kTableValues);
// a value past the set plays the last table and reads as it. An engine from before the tables has none, and still builds.
#include <algorithm>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include "horde_engine.h"
#if __has_include("wavetable/shared_tables.h")
#include "wavetable/shared_tables.h"
#define HORDE_HAS_TABLES
#endif

namespace preview::tables {

inline bool is_table_key(std::string_view key) { return key == "osc1.table" || key == "osc2.table"; }
inline bool is_position_key(std::string_view key) { return key == "osc1.tablePos" || key == "osc2.tablePos"; }
#ifdef HORDE_HAS_TABLES
inline const char* name_of(int i) { return wt::SharedTables::name_of(i); }
#else
inline const char* name_of(int) { return nullptr; }
#endif
inline int count() {
  static const int n = [] { int k = 0; while (name_of(k)) ++k; return k; }();
  return n;
}
inline const char* text(int value) { return value <= 0 || count() == 0 ? "None" : name_of(std::min(value, count()) - 1); }

// What the window runs before its page (table_page.cpp): the page's own wavetable viewer and corner tables, on these rows,
// and its Unison, whose range is kPageUnison, on the engine's.
constexpr int kPageUnison = 9;
std::string page_script();

// The engine's rows as a page written before the tables knows them. A page whose manifest is exactly this one fits, since
// the script above speaks for every difference; any other difference is still a mismatch, named in the window.
inline std::vector<horde::ParamInfo> page_rows(const std::vector<const horde::ParamInfo*>& all) {
  std::vector<horde::ParamInfo> out;
  for (const auto* p : all) {
    if (is_table_key(p->key) || is_position_key(p->key)) continue;
    out.push_back(*p);
    if (!std::strcmp(p->key, "osc1.unison") || !std::strcmp(p->key, "osc2.unison")) out.back().steps = kPageUnison, out.back().hi = kPageUnison;
  }
  return out;
}

}  // namespace preview::tables
