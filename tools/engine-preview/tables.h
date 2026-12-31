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

inline bool is_table_key(std::string_view key) { return key == "osc1.table" || key == "osc2.table" || key == "osc3.table"; }
// The rows a page from before them can't know: the third oscillator's, each oscillator's table and its shaping, the filters
// and every source's sends to them.
inline bool is_new_row(std::string_view key) {
  if (key.substr(0, 6) == "filter" || key.ends_with(".toFilter1") || key.ends_with(".toFilter2") || key.ends_with(".toOut")) return true;
  if (key.substr(0, 5) == "osc3." || key == "mix.osc3" || is_table_key(key)) return true;
  if (key.substr(0, 5) != "osc1." && key.substr(0, 5) != "osc2.") return false;
  key.remove_prefix(5);
  return key == "tablePos" || key == "tableSpread" || key == "tableLaw" || key.starts_with("wt.");
}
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

// The engine's rows as a page written before the tables knows them. A page whose manifest is exactly this one fits: the
// script above speaks for Osc 1's and 2's tables, and the rows the page can't show yet are the host's alone until it is
// written for them. Any other difference is still a mismatch, named in the window.
inline std::vector<horde::ParamInfo> page_rows(const std::vector<const horde::ParamInfo*>& all) {
  std::vector<horde::ParamInfo> out;
  for (const auto* p : all) {
    if (is_new_row(p->key)) continue;
    out.push_back(*p);
    if (!std::strcmp(p->key, "osc1.unison") || !std::strcmp(p->key, "osc2.unison")) out.back().steps = kPageUnison, out.back().hi = kPageUnison;
  }
  return out;
}

}  // namespace preview::tables
