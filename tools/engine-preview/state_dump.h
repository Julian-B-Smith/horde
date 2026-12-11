#pragma once
// B745 (ADR-429 M1; MODULARITY.md section 5): the runtime leg of tools/state_contract_check.py tokenises the bytes the
// product's writer actually produced, never a list of its own (a detector that reads its own declaration back confirms
// itself). When HORDE_STATE_DUMP_DIR is set (./verify full sets it around rack_check), every chunk bridge_test and smoke
// save is also written there, one file per save, named by the process id and a counter: no clock (the charter bans
// wall-clock reads in the core, and a counter sorts). Unset or empty, it does nothing. Test code only, never linked into
// a plug-in, which is why state_fields.json's census excludes this file.
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <string>

inline void dump_state(const std::string& text) {
  const char* dir = std::getenv("HORDE_STATE_DUMP_DIR");
  if (!dir || !*dir) return;
  static int n = 0;
  const std::string path = std::string(dir) + "/chunk-" + std::to_string(getpid()) + "-" + std::to_string(n++) + ".txt";
  if (std::FILE* f = std::fopen(path.c_str(), "wb")) {
    std::fwrite(text.data(), 1, text.size(), f);
    std::fclose(f);
  }
}
