// Build step (not shipped): writes Init and the test patches (test_bank.json) as C++ the plug-in puts in front of the
// demos, each levelled (level.h) and lowered by its own trim.
//   gen_tests <test_bank.json> <out.inc>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "demo_bank.h"
#include "gen_mod.h"
#include "glide_voice.h"
#include "horde_engine.h"
#include "level.h"
#include "choc/text/choc_JSON.h"
#include "manifest/manifest.h"

namespace {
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
}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) { std::fprintf(stderr, "usage: gen_tests <test_bank.json> <out.inc>\n"); return 2; }
  std::ifstream in(argv[1]);
  std::stringstream text;
  text << in.rdbuf();
  std::vector<preview::demo::TestPatch> tests;
  std::string error;
  if (!preview::demo::read_tests(text.str(), tests, error)) { std::fprintf(stderr, "gen_tests: %s\n", error.c_str()); return 1; }

  std::ofstream out(argv[2]);
  char number[64];
  // Every corner of a pad patch is levelled as a sound of its own, so the pad doesn't travel in loudness.
  const auto level = [&](const preview::demo::TestPatch& t, std::string& state) {
    preview::level::Levelled how;
    const bool ok = preview::level::to_bank(state, t.trim_db, how);
    std::printf("gen_tests: %-28s out.level %.2f dB (trim %.1f%s%s)%s\n", t.name.c_str(), how.out_level_db, t.trim_db, how.clamped ? ", CLAMPED" : "", how.peak ? ", stopped by its peak" : "", ok ? "" : " REFUSED");
    return ok;
  };
  for (auto& t : tests) {
    if (!level(t, t.state)) return 1;
    for (std::string& corner : t.corners)
      if (!corner.empty() && !level(t, corner)) return 1;
    if (!t.mod.empty() && !preview::mod::embeddable(t.mod, error)) { std::fprintf(stderr, "gen_tests: %s: %s\n", t.name.c_str(), error.c_str()); return 1; }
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
  std::string glides = "static const TestGlide* const kTestGlides[] = {";
  out << "struct TestGlide { int param; double units; };   // param: a preview::GlideParam; a patch's list ends at -1\n";
  for (std::size_t i = 0; i < tests.size(); ++i) {
    const auto patch = patches[std::uint32_t(i)];
    std::string set;
    if (patch.hasObjectMember("glideSet") && !glide_text_of(patch["glideSet"], set, error)) { std::fprintf(stderr, "gen_tests: %s: %s\n", tests[i].name.c_str(), error.c_str()); return 1; }
    out << "static const TestGlide kTestGlide" << i << "[] = {" << set << "{-1, 0}};\n";
    glides += "kTestGlide" + std::to_string(i) + ", ";
  }
  out << glides << "nullptr};\n";
  out << "static const EmbeddedPreset kTests[] = {\n";
  for (std::size_t i = 0; i < tests.size(); ++i) {
    std::snprintf(number, sizeof number, "%.17g", tests[i].glide_s);
    out << "{R\"HORDEBANK(" << tests[i].name << ")HORDEBANK\", R\"HORDEBANK(" << tests[i].state << ")HORDEBANK\", " << number << ", "
        << (tests[i].glide_always ? "true" : "false") << ", " << (tests[i].corners[0].empty() ? "nullptr" : "&kTestMorph" + std::to_string(i)) << ", R\"HORDEBANK(" << tests[i].fx << ")HORDEBANK\", kTestMoves" << i << ", " << tests[i].moves.size() << ", R\"HORDEBANK(" << tests[i].mod << ")HORDEBANK\"},\n";
  }
  out << "};\ninline constexpr int kTestSize = " << tests.size() << ";\n";
  return out.good() ? 0 : 1;
}
