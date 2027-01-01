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

  // A deleted preset is moved to Trash/ inside the folder, never erased, under its name or "name (2)" where that is taken.
  Result remove(const std::string& name, std::string& error);
  Result restore(const std::string& trashed, std::string& error);   // never onto another preset
  std::vector<std::string> trash() const;                           // names, sorted
  // A favourite is an empty file of the preset's name in Favourites/: two windows starring at once can't lose one, as they
  // would rewriting a shared list. A rename takes it along; a delete drops it.
  bool favourite(const std::string& name) const;
  Result set_favourite(const std::string& name, bool on, std::string& error);
  // Whether load() would take it, why not, and its author. Remembered until the file changes: a list asks for every one.
  struct Entry { std::string name, author, why; bool readable = false, favourite = false; };
  std::vector<Entry> entries(const Schema& schema);

 private:
  // False, with `error`, for a name no folder could hold or that would leave the root: the rule for a name being given.
  bool path_of(const std::string& name, std::filesystem::path& out, std::string& error) const;
  // The same for a preset that is there. One somebody else named ("What?"), or a second deleted one of the longest name,
  // breaks the rule above, and must still load, rename and delete: `name` is then one `folder` lists, so it can't leave it.
  bool find(const std::filesystem::path& folder, const std::string& name, std::filesystem::path& out, std::string& error) const;
  std::filesystem::path root_;
};

}  // namespace preview::sound
