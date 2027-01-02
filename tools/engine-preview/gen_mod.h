#pragma once
// A bank entry's `mod`, held to what the plug-in will take of it (mod_patch.h), by the programs that embed one: a wrong
// name or a closed row stops the build.
#include <string>
#include <vector>

#include "horde_engine.h"
#include "mod_patch.h"
#include "scope.h"

namespace preview::mod {
inline bool embeddable(const std::string& text, std::string& error) {
  const FindTarget find = [](const std::string& key, mapping::Target& t) {
    const horde::ParamInfo* p = horde::find_param(key.c_str());
    if (!p) return key.starts_with("fx/");
    t = mapping::engine_target(p->id, p->key);
    return p->per_voice && !scope::closed(*p) && p->law != horde::Law::Step;
  };
  Patch patch;
  Kept kept;
  std::vector<std::string> said;
  if (!read(text, find, patch, kept, said, error)) return false;
  for (const std::string& line : said)
    if (line.find("missing: its default") == std::string::npos) { error = line; return false; }
  return true;
}
}  // namespace preview::mod
