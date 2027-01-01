// Build step (not shipped): writes the demo bank (B645, demo_bank.json) as C++ the plug-in embeds after the test patches,
// each with its four corners, its morph and its modulation.
//   gen_bank <demo_bank.json> <out.inc>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "demo_bank.h"
#include "gen_mod.h"
#include "horde_engine.h"

int main(int argc, char** argv) {
  if (argc != 3) { std::fprintf(stderr, "usage: gen_bank <demo_bank.json> <out.inc>\n"); return 2; }
  std::ifstream in(argv[1]);
  std::stringstream text;
  text << in.rdbuf();
  std::vector<preview::demo::Demo> demos;
  std::string error;
  if (!preview::demo::read(text.str(), demos, error)) { std::fprintf(stderr, "gen_bank: %s\n", error.c_str()); return 1; }
  for (const auto& d : demos)
    if (!d.mod.empty() && !preview::mod::embeddable(d.mod, error)) { std::fprintf(stderr, "gen_bank: %s: %s\n", d.name.c_str(), error.c_str()); return 1; }

  std::ofstream out(argv[2]);
  char number[64];
  for (std::size_t d = 0; d < demos.size(); ++d) {
    out << "static const DemoSetting kDemoSettings" << d << "[] = {";
    for (const auto& [key, v] : demos[d].settings) {
      std::snprintf(number, sizeof number, "%.17g", v);
      out << "{\"" << key << "\", " << number << "}, ";
    }
    out << "{nullptr, 0}};\n";
    out << "static const DemoMode kDemoModes" << d << "[] = {";
    for (const auto& m : demos[d].modes) out << "{\"" << m.key << "\", \"" << m.mode << "\", " << m.count << "}, ";
    out << "{nullptr, nullptr, 0}};\n";
    // A raw string with a delimiter no state document contains, since a state is JSON and may quote anything.
    out << "static const char* const kDemoCorners" << d << "[4] = {";
    for (int c = 0; c < 4; ++c) out << "R\"HORDEBANK(" << demos[d].corners[c] << ")HORDEBANK\", ";
    out << "};\n";
    out << "static const EmbeddedMorph kDemoMorph" << d << " = {R\"HORDEBANK(" << demos[d].description << ")HORDEBANK\", kDemoCorners" << d
        << ", kDemoSettings" << d << ", " << demos[d].settings.size() << ", kDemoModes" << d << ", " << demos[d].modes.size() << "};\n";
  }
  out << "static const EmbeddedPreset kDemos[] = {\n";
  for (std::size_t d = 0; d < demos.size(); ++d) {
    // A demo plays corner A's state as its own (what the saved chunk is written against); its corners ride beside it.
    // Its name says which section it is in: every list that shows the bank (the page, the host's Preset, the window)
    // shows one flat list of names.
    std::snprintf(number, sizeof number, "%.17g", demos[d].glide_s);
    out << "{R\"HORDEBANK(Demo (morph): " << demos[d].name << ")HORDEBANK\", R\"HORDEBANK(" << demos[d].corners[0] << ")HORDEBANK\", " << number << ", "
        << (demos[d].glide_always ? "true" : "false") << ", &kDemoMorph" << d << ", \"\", nullptr, 0, R\"HORDEBANK(" << demos[d].mod << ")HORDEBANK\"},\n";
  }
  out << "};\n";
  std::printf("gen_bank: %zu demos\n", demos.size());
  return out.good() ? 0 : 1;
}
