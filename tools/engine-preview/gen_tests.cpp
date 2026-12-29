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
#include "horde_engine.h"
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
  std::vector<horde::BankPreset> levelled(tests.size() + 1, some[std::size_t(reference)]);
  for (const auto& t : tests) {
    horde::BankPreset p;
    p.name = t.name;
    p.state = t.state;
    levelled.push_back(p);
  }
  horde::LevelReport report;
  if (!horde::level_bank(levelled, report)) { std::fprintf(stderr, "gen_tests: level_bank refused\n"); return 1; }

  std::ofstream out(argv[2]);
  char number[64];
  for (std::size_t i = 0; i < tests.size(); ++i) {
    std::string& state = tests[i].state;
    const auto& how = report.presets[tests.size() + 1 + i];
    const double db = level_db(levelled[tests.size() + 1 + i].state, tests[i].trim_db, state);
    if (!std::isfinite(db)) return 1;
    std::printf("gen_tests: %-28s out.level %.2f dB (trim %.1f%s%s)\n", tests[i].name.c_str(), db, tests[i].trim_db, how.clamped ? ", CLAMPED" : "", how.shortfall_db > 0 ? ", stopped by its peak" : "");
    out << "static const TableMove kTestMoves" << i << "[] = {";
    for (const auto& m : tests[i].moves) {
      std::snprintf(number, sizeof number, "%.17g", m.amount);
      out << "{" << m.env << ", " << m.osc << ", " << number << "}, ";
    }
    out << "{0, 0, 0}};\n";
  }
  out << "static const EmbeddedPreset kTests[] = {\n";
  for (std::size_t i = 0; i < tests.size(); ++i) {
    std::snprintf(number, sizeof number, "%.17g", tests[i].glide_s);
    out << "{R\"HORDEBANK(" << tests[i].name << ")HORDEBANK\", R\"HORDEBANK(" << tests[i].state << ")HORDEBANK\", nullptr, 0, " << number << ", "
        << (tests[i].glide_always ? "true" : "false") << ", nullptr, R\"HORDEBANK(" << tests[i].fx << ")HORDEBANK\", kTestMoves" << i << ", " << tests[i].moves.size() << "},\n";
  }
  out << "};\ninline constexpr int kTestSize = " << tests.size() << ";\n";
  return out.good() ? 0 : 1;
}
