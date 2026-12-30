#pragma once
// A folder of saved sounds (sound_document.h), one file each: "<name>.horde". Main thread only.
// The root is passed in, so a test never touches the user's own folder. A preset's name IS its file's name: a file
// renamed in the Finder is renamed, and no second copy of the name inside it can disagree (load sets Sound::name).
// Nothing is ever replaced unless the caller says so, and a file is whole or absent: it is written beside its place
// under a new hidden file, flushed to the disk, then put in place in one step.
#include <filesystem>
#include <string>
#include <vector>

#include "sound_document.h"

namespace preview::sound {

class PresetLibrary {
 public:
  enum class Result { Ok, Exists, BadName, NotFound, Failed };
  explicit PresetLibrary(std::filesystem::path root) : root_(std::move(root)) {}

  // Saves under sound.name. Exists: there is one, and `replace` was not said; nothing changed. `report` is write()'s,
  // its `error` saying why anything but Ok.
  Result save(const Sound& sound, const Schema& schema, bool replace, Report& report);
  std::vector<std::string> list() const;   // names, sorted; a file another program left is not a preset
  // Ok, or what read() refused in report.error; `out` is untouched then.
  Result load(const std::string& name, const Schema& schema, Sound& out, Report& report) const;
  Result rename(const std::string& from, const std::string& to, std::string& error);   // never onto another preset

 private:
  // False, with `error`, for a name no folder could hold or that would leave the root.
  bool path_of(const std::string& name, std::filesystem::path& out, std::string& error) const;
  std::filesystem::path root_;
};

}  // namespace preview::sound
