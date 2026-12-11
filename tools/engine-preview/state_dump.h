#pragma once
// B745 (ADR-429 M1; MODULARITY.md section 5): the runtime leg of tools/state_contract_check.py tokenises the bytes the
// product's writer actually produced, never a list of its own (a detector that reads its own declaration back confirms
// itself). When HORDE_STATE_DUMP_DIR is set (./verify full sets it around rack_check), every chunk bridge_test and smoke
// save is also written there, one file per save, chunk-<pid>-<n>-<origin>.txt: no clock (the charter bans wall-clock
// reads in the core, and a counter sorts). <origin> names the build that saved it (the .clap's file name, or
// bridge_test), so the check can leave out a must-fail plant build's saves, which are wrong by design. Beside them,
// params-<pid>-<origin>.tsv holds that build's host parameters, one `id<TAB>name` line each, once per build per
// process, so the check can tell an engine-row id no host parameter has (a reserved row, or no row). Unset or empty, it
// does nothing. Test
// code only, never linked into a plug-in, which is why state_fields.json's census excludes this file.
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <utility>
#include <vector>

inline const char* state_dump_dir() {
  const char* dir = std::getenv("HORDE_STATE_DUMP_DIR");
  return dir && *dir ? dir : nullptr;
}

// A file-name-safe origin: the build's own name, anything else an underscore.
inline std::string state_dump_origin(const std::string& path) {
  std::string name = path.substr(path.find_last_of('/') == std::string::npos ? 0 : path.find_last_of('/') + 1);
  if (name.size() > 5 && name.compare(name.size() - 5, 5, ".clap") == 0) name.resize(name.size() - 5);
  for (char& c : name)
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.')) c = '_';
  return name.empty() ? std::string("unnamed") : name;
}

inline void dump_state(const std::string& text, const std::string& origin) {
  const char* dir = state_dump_dir();
  if (!dir) return;
  static int n = 0;
  const std::string path = std::string(dir) + "/chunk-" + std::to_string(getpid()) + "-" + std::to_string(n++) + "-" + origin + ".txt";
  if (std::FILE* f = std::fopen(path.c_str(), "wb")) {
    std::fwrite(text.data(), 1, text.size(), f);
    std::fclose(f);
  }
}

inline void dump_params(const std::string& origin, const std::vector<std::pair<std::uint32_t, std::string>>& params) {
  const char* dir = state_dump_dir();
  if (!dir) return;
  static std::set<std::string> done;
  if (!done.insert(origin).second) return;
  const std::string path = std::string(dir) + "/params-" + std::to_string(getpid()) + "-" + origin + ".tsv";
  if (std::FILE* f = std::fopen(path.c_str(), "wb")) {
    for (const auto& [id, name] : params) std::fprintf(f, "%u\t%s\n", unsigned(id), name.c_str());
    std::fclose(f);
  }
}
