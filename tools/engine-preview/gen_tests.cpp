// Build step (not shipped): writes the test patches (test_bank.json) as C++ the plug-in puts in front of the bank, each
// levelled to the bank by the bank's own step (OU-2, level_bank) and lowered by its own trim. Apart from gen_bank, so
// trying a value costs a few renders and not the whole bank's levelling.
//   gen_tests <test_bank.json> <out.inc>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#define HORDE_BANK_WITHOUT_TESTS   // this program makes what bank.h would include
#include "bank.h"
#include "demo_bank.h"
#include "glide_voice.h"
#include "horde_engine.h"
#include "mod_patch.h"
#include "scope.h"
#include "choc/text/choc_JSON.h"
#include "manifest/manifest.h"

namespace {
double level_db(const std::string& state, double by, std::string& out) {   // out.level moved by `by` dB
  auto e = horde::make_engine();
  if (!e || !e->prepare(44100, 64) || !e->load_state(state).ok) return NAN;
  const horde::ParamInfo* row = horde::find_param("out.level");
  horde::Event ev;
  ev.type = horde::EventType::Param;
  ev.param_id = row->id;
  const double db = horde::value_in_unit(*row, e->param_v(row->id)) + by;
  ev.value = horde::v_of_value(*row, db);
  if (by != 0) e->flush(&ev, 1);
  out = e->save_state();
  return db;
}
// A test patch's own glide (glideSet: glide_row keys without "glide.", in units or option names), kept here and not in
// demo_bank's reader: the whole bank is levelled again when that changes.
bool glide_text_of(const choc::value::ValueView& set, std::string& out, std::string& error) {
  char line[64];
  for (std::uint32_t i = 0; i < set.size(); ++i) {
    const auto member = set.getObjectMemberAt(i);
    int param = -1;
    for (int k = preview::kLaw; k < preview::kGlideParams; ++k)
      if (std::string("glide.") + std::string(member.name) == preview::glide_row(k).key) param = k;
    if (param < 0) { error = "no glide setting " + std::string(member.name); return false; }
    double units = NAN, host = 0;
    if (!member.value.isString()) units = member.value.getWithDefault<double>(NAN);
    else if (preview::glide_from_text(param, std::string(member.value.getString()).c_str(), host)) units = preview::glide_units_of(param, host);
    if (!(units >= preview::glide_row(param).lo && units <= preview::glide_row(param).hi)) { error = std::string(member.name) + ": out of range"; return false; }
    std::snprintf(line, sizeof line, "{%d, %.17g}, ", param, units);
    out += line;
  }
  return true;
}
// A test patch's own modulation, in the document's form (mod_patch.h), read here so a wrong name stops the build.
bool mod_text_of(const choc::value::ValueView& mod, std::string& out, std::string& error) {
  out = choc::json::toString(mod);
  const preview::mod::FindTarget find = [](const std::string& key, mapping::Target& t) {
    const horde::ParamInfo* p = horde::find_param(key.c_str());
    if (!p) return key.starts_with("fx/");
    t = mapping::engine_target(p->id, p->key);
    return p->per_voice && !preview::scope::closed(*p) && p->law != horde::Law::Step;
  };
  preview::mod::Patch patch;
  preview::mod::Kept kept;
  std::vector<std::string> said;
  if (!preview::mod::read(out, find, patch, kept, said, error)) return false;
  for (const std::string& line : said)
    if (line.find("missing: its default") == std::string::npos) { error = line; return false; }
  return true;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) { std::fprintf(stderr, "usage: gen_tests <test_bank.json> <out.inc>\n"); return 2; }
  std::ifstream in(argv[1]);
  std::stringstream text;
  text << in.rdbuf();
  std::vector<preview::demo::TestPatch> tests;
  std::string error;
  if (!preview::demo::read_tests(text.str(), tests, error)) { std::fprintf(stderr, "gen_tests: %s\n", error.c_str()); return 1; }

  // The bank's target loudness, read off the levelled bank itself: every preset sits on it but the few whose peak or
  // range stopped them short, so the median of nine is one that does.
  std::vector<horde::BankPreset> some;
  for (int i = 0; i < 9; ++i) {
    horde::BankPreset p;
    p.state = kBank[i].state;
    for (int r = 0; r < kBank[i].n_routes; ++r) p.routes.push_back({kBank[i].routes[r].env, kBank[i].routes[r].key, kBank[i].routes[r].octaves});
    some.push_back(p);
  }
  horde::LevelReport bank;
  std::vector<horde::BankPreset> spare = some;
  if (!horde::level_bank(spare, bank)) return 1;
  int on_target = 0, reference = -1;
  for (int i = 0; i < 9; ++i)
    if (std::fabs(bank.presets[std::size_t(i)].loudness_lufs - bank.median_lufs) < 0.01) ++on_target, reference = i;
  if (on_target < 5) { std::fprintf(stderr, "gen_tests: only %d of nine presets on one loudness: no target\n", on_target); return 1; }
  // Enough copies of that preset that it is the median whatever the tests measure.
  // Every corner of a pad patch is levelled as a sound of its own, so the pad doesn't travel in loudness.
  std::vector<std::string*> states;
  std::vector<std::size_t> of;   // each state's patch
  for (std::size_t i = 0; i < tests.size(); ++i) {
    states.push_back(&tests[i].state), of.push_back(i);
    for (std::string& corner : tests[i].corners)
      if (!corner.empty()) states.push_back(&corner), of.push_back(i);
  }
  std::vector<horde::BankPreset> levelled(states.size() + 1, some[std::size_t(reference)]);
  for (std::size_t k = 0; k < states.size(); ++k) {
    horde::BankPreset p;
    p.name = tests[of[k]].name + (k ? " " + std::to_string(k) : "");
    p.state = *states[k];
    levelled.push_back(p);
  }
  horde::LevelReport report;
  if (!horde::level_bank(levelled, report)) { std::fprintf(stderr, "gen_tests: level_bank refused\n"); return 1; }

  std::ofstream out(argv[2]);
  char number[64];
  for (std::size_t k = 0; k < states.size(); ++k) {
    const auto& how = report.presets[states.size() + 1 + k];
    const double trim = tests[of[k]].trim_db, db = level_db(levelled[states.size() + 1 + k].state, trim, *states[k]);
    if (!std::isfinite(db)) return 1;
    std::printf("gen_tests: %-28s out.level %.2f dB (trim %.1f%s%s)\n", tests[of[k]].name.c_str(), db, trim, how.clamped ? ", CLAMPED" : "", how.shortfall_db > 0 ? ", stopped by its peak" : "");
  }
  for (std::size_t i = 0; i < tests.size(); ++i) {
    out << "static const TableMove kTestMoves" << i << "[] = {";
    for (const auto& m : tests[i].moves) {
      std::snprintf(number, sizeof number, "%.17g", m.amount);
      out << "{" << m.env << ", " << m.osc << ", " << number << "}, ";
    }
    out << "{0, 0, 0}};\n";
    if (tests[i].corners[0].empty()) continue;
    out << "static const DemoSetting kTestSettings" << i << "[] = {";
    for (const auto& [key, v] : tests[i].settings) {
      std::snprintf(number, sizeof number, "%.17g", v);
      out << "{\"" << key << "\", " << number << "}, ";
    }
    out << "{nullptr, 0}};\nstatic const char* const kTestCorners" << i << "[4] = {";
    for (const std::string& corner : tests[i].corners) out << "R\"HORDEBANK(" << corner << ")HORDEBANK\", ";
    out << "};\nstatic const EmbeddedMorph kTestMorph" << i << " = {\"\", kTestCorners" << i << ", kTestSettings" << i << ", " << tests[i].settings.size() << ", nullptr, 0};\n";
  }
  const choc::value::Value doc = choc::json::parse(text.str());
  const auto patches = doc["patches"];
  std::string mods = "static const char* const kTestMods[] = {";   // "" for a patch without
  std::string glides = "static const TestGlide* const kTestGlides[] = {";
  out << "struct TestGlide { int param; double units; };   // param: a preview::GlideParam; a patch's list ends at -1\n";
  for (std::size_t i = 0; i < tests.size(); ++i) {
    const auto patch = patches[std::uint32_t(i)];
    std::string set;
    if (patch.hasObjectMember("glideSet") && !glide_text_of(patch["glideSet"], set, error)) { std::fprintf(stderr, "gen_tests: %s: %s\n", tests[i].name.c_str(), error.c_str()); return 1; }
    out << "static const TestGlide kTestGlide" << i << "[] = {" << set << "{-1, 0}};\n";
    glides += "kTestGlide" + std::to_string(i) + ", ";
    std::string mod;
    if (patch.hasObjectMember("mod") && !mod_text_of(patch["mod"], mod, error)) { std::fprintf(stderr, "gen_tests: %s: %s\n", tests[i].name.c_str(), error.c_str()); return 1; }
    mods += "R\"HORDEBANK(" + mod + ")HORDEBANK\", ";
  }
  out << glides << "nullptr};\n" << mods << "\"\"};\n";
  out << "static const EmbeddedPreset kTests[] = {\n";
  for (std::size_t i = 0; i < tests.size(); ++i) {
    std::snprintf(number, sizeof number, "%.17g", tests[i].glide_s);
    out << "{R\"HORDEBANK(" << tests[i].name << ")HORDEBANK\", R\"HORDEBANK(" << tests[i].state << ")HORDEBANK\", nullptr, 0, " << number << ", "
        << (tests[i].glide_always ? "true" : "false") << ", " << (tests[i].corners[0].empty() ? "nullptr" : "&kTestMorph" + std::to_string(i)) << ", R\"HORDEBANK(" << tests[i].fx << ")HORDEBANK\", kTestMoves" << i << ", " << tests[i].moves.size() << "},\n";
  }
  out << "};\ninline constexpr int kTestSize = " << tests.size() << ";\n";
  return out.good() ? 0 : 1;
}
