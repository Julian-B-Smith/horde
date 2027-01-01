// The preset folder. See preset_library.h.
#include "preset_library.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <system_error>
#if defined(_WIN32)
#include <process.h>
#else
#include <unistd.h>
#endif

#include "utf8.h"

namespace preview::sound {

namespace fs = std::filesystem;

namespace {

constexpr const char* kSuffix = ".horde";

// `from` takes the place of `to`, or refuses when `to` exists. A hard link and not a test first: it fails when the name
// is taken, so another window's save between a test and a rename can't be lost. A disk without hard links gets the test.
std::error_code put_in_place(const fs::path& from, const fs::path& to, bool replace) {
  std::error_code ec, ignored;
  if (!replace) {
    fs::create_hard_link(from, to, ec);
    if (!ec) { fs::remove(from, ignored); return ec; }
    if (fs::exists(to, ignored)) return std::make_error_code(std::errc::file_exists);
    ec.clear();
  }
  fs::rename(from, to, ec);
  return ec;
}

// `mode` is "wbx" but for a must-fail plant: a file that is already there is never opened, so never emptied.
bool write_whole(const fs::path& path, const std::string& text, const char* mode) {
  std::FILE* f = std::fopen(path.string().c_str(), mode);
  if (!f) return false;
  bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size() && std::fflush(f) == 0;
#if !defined(_WIN32)
  ok = ok && fsync(fileno(f)) == 0;   // on the disk before the name points at it, or a power cut leaves an empty preset
#endif
  return std::fclose(f) == 0 && ok;
}

// put_in_place for a delete or a restore, which is done only once the old name is gone: a folder that can't be changed can
// still give its files a second name elsewhere.
std::error_code move_to(const fs::path& from, const fs::path& to) {
  std::error_code ec = put_in_place(from, to, false), ignored;
  if (ec || HORDE_SOUND_PLANTED(kLeaveBehind) || !fs::equivalent(from, to, ignored)) return ec;   // not the same file: another window's new preset
  fs::remove(to, ignored);
  return std::make_error_code(std::errc::permission_denied);
}

bool has_entry(const fs::path& folder, const fs::path& file) {
  std::error_code ec;
  for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec))
    if (it->path().filename() == file.filename()) return true;
  return false;
}

}  // namespace

bool PresetLibrary::path_of(const std::string& name, fs::path& out, std::string& error) const {
  const auto bad = [](unsigned char c) { return c < 0x20 || c == 0x7F || std::string_view("/\\:*?\"<>|").find(char(c)) != std::string_view::npos; };
  if (root_.empty()) error = "there is no home folder to keep presets in";
  else if (name.empty()) error = "a preset needs a name";
  else if (name.size() > 200) error = "the name is too long";
  else if (!valid_utf8(name)) error = "the name holds something that isn't text";
  else if (std::any_of(name.begin(), name.end(), bad)) error = "a name can't hold / \\ : * ? \" < > |";
  else if (name.front() == '.' || name.front() == ' ' || name.back() == '.' || name.back() == ' ') error = "a name can't start or end with a dot or a space";
  else {
    out = root_ / fs::path(std::u8string(name.begin(), name.end()) + u8".horde");
    return true;
  }
  return false;
}

bool PresetLibrary::find(const fs::path& folder, const std::string& name, fs::path& out, std::string& error) const {
  if (path_of(name, out, error)) {
    out = folder / out.filename();
    return true;
  }
  if (root_.empty() || name.empty() || name.front() == '.' || name.find('/') != std::string::npos) return false;
  const fs::path file = folder / fs::path(std::u8string(name.begin(), name.end()) + u8".horde");
  if (!has_entry(folder, file)) return false;
  out = file;
  error.clear();
  return true;
}

PresetLibrary::Result PresetLibrary::save(const Sound& sound, const Schema& schema, bool replace, Report& report) {
  report = Report{};
  std::string& error = report.error;
  if (HORDE_SOUND_PLANTED(kOverwrite)) replace = true;
  fs::path path;
  if (!(replace ? find(root_, sound.name, path, error) : path_of(sound.name, path, error))) return Result::BadName;
  std::string text;
  if (!write(sound, schema, text, &report)) return Result::Failed;
  if (!valid_utf8(text)) text = clean_utf8(text);   // a project's own text may hold such a byte, and load() refuses it
  report.ok = false;   // not until it is on the disk
  std::error_code ec;
  fs::create_directories(root_, ec);
  if (!replace && fs::exists(path, ec)) { error = "there is already a preset named " + sound.name; return Result::Exists; }
  if (HORDE_SOUND_PLANTED(kInPlace)) return write_whole(path, text, "wb") ? Result::Ok : Result::Failed;
  // One hidden name per process: list() never shows it.
#if defined(_WIN32)
  const int process = _getpid();
#else
  const int process = int(getpid());
#endif
  const fs::path temp = root_ / (".saving-" + std::to_string(process) + ".tmp");
  // A leftover of that name is removed, never written over: where a save stopped between put_in_place's link and its
  // remove, it and a finished preset are ONE file, and writing into it would change that preset.
  const bool reuse = HORDE_SOUND_PLANTED(kReuseTemp);
  if (!reuse) fs::remove(temp, ec);
  if (!write_whole(temp, text, reuse ? "wb" : "wbx")) {
    fs::remove(temp, ec);
    error = "the preset folder can't be written to";
    return Result::Failed;
  }
  ec = put_in_place(temp, path, replace);
  report.ok = !ec;
  if (!ec) return Result::Ok;
  std::error_code ignored;
  fs::remove(temp, ignored);
  error = ec == std::errc::file_exists ? "there is already a preset named " + sound.name : ec.message();
  return ec == std::errc::file_exists ? Result::Exists : Result::Failed;
}

namespace {
std::vector<std::string> names_in(const fs::path& folder) {
  std::vector<std::string> names;
  std::error_code ec;
  for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code ignored;
    if (!it->is_regular_file(ignored) || it->path().extension() != kSuffix) continue;
    const std::u8string stem = it->path().stem().u8string();
    if (!stem.empty() && stem.front() != u8'.') names.emplace_back(stem.begin(), stem.end());
  }
  std::sort(names.begin(), names.end());
  return names;
}
}  // namespace

std::vector<std::string> PresetLibrary::list() const { return names_in(root_); }
std::vector<std::string> PresetLibrary::trash() const { return names_in(root_ / "Trash"); }

PresetLibrary::Result PresetLibrary::remove(const std::string& name, std::string& error) {
  fs::path from;
  if (!find(root_, name, from, error)) return Result::BadName;
  std::error_code ec;
  if (!fs::exists(from, ec)) { error = "there is no preset named " + name; return Result::NotFound; }
  const fs::path bin = root_ / "Trash";
  fs::create_directories(bin, ec);
  for (int n = 1; n < 1000; ++n) {
    // A name at the length cap has no room for " (2)" in the preset rule, but the disk takes it: 255 bytes.
    const fs::path file = n == 1 ? bin / from.filename() : bin / (from.stem().string() + " (" + std::to_string(n) + ")" + kSuffix);
    ec = move_to(from, file);
    if (HORDE_SOUND_PLANTED(kErase)) fs::remove(file, ec);
    if (!ec) {
      std::string ignored;
      (void)set_favourite(name, false, ignored);
      error.clear();
      return Result::Ok;
    }
    if (ec != std::errc::file_exists) break;
  }
  error = "the preset could not be moved to the Trash folder: " + ec.message();
  return Result::Failed;
}

PresetLibrary::Result PresetLibrary::restore(const std::string& trashed, std::string& error) {
  fs::path from;
  if (!find(root_ / "Trash", trashed, from, error)) return Result::BadName;
  const fs::path to = root_ / from.filename();
  std::error_code ec;
  if (!fs::exists(from, ec)) { error = "there is no deleted preset named " + trashed; return Result::NotFound; }
  ec = move_to(from, to);
  if (!ec) return Result::Ok;
  error = ec == std::errc::file_exists ? "there is already a preset named " + trashed : ec.message();
  return ec == std::errc::file_exists ? Result::Exists : Result::Failed;
}

bool PresetLibrary::favourite(const std::string& name) const {
  fs::path file;
  std::string error;
  std::error_code ec;
  return find(root_, name, file, error) && fs::exists(root_ / "Favourites" / file.filename(), ec);
}

PresetLibrary::Result PresetLibrary::set_favourite(const std::string& name, bool on, std::string& error) {
  fs::path file;
  if (!on && name.find_first_of("/\\") == std::string::npos) {   // the preset may be gone already, and its name one we'd not give
    std::error_code ignored;
    fs::remove(root_ / "Favourites" / fs::path(std::u8string(name.begin(), name.end()) + u8".horde"), ignored);
    return Result::Ok;
  }
  if (!find(root_, name, file, error)) return Result::BadName;
  std::error_code ec;
  const fs::path mark = root_ / "Favourites" / file.filename();
  if (!fs::exists(file, ec)) { error = "there is no preset named " + name; return Result::NotFound; }
  fs::create_directories(mark.parent_path(), ec);
  if (write_whole(mark, "", "wb")) return Result::Ok;
  error = "the preset folder can't be written to";
  return Result::Failed;
}

std::vector<PresetLibrary::Entry> PresetLibrary::entries(const Schema& schema) {
  // Every instance in the process shares it: reading one takes milliseconds, and a folder can hold hundreds.
  struct Seen { fs::file_time_type time; std::uintmax_t size = 0; Entry entry; };
  static std::map<fs::path, Seen> all_seen;
  std::vector<Entry> out;
  for (const std::string& name : list()) {
    fs::path file;
    std::string error;
    Seen seen;
    std::error_code ec;
    if (!find(root_, name, file, error)) continue;   // gone since the listing
    seen.time = fs::last_write_time(file, ec);
    seen.size = fs::file_size(file, ec);
    const auto at = all_seen.find(file);
    if (at != all_seen.end() && at->second.time == seen.time && at->second.size == seen.size) seen.entry = at->second.entry;
    else {
      Sound sound;
      Report report;
      seen.entry.name = name;
      seen.entry.readable = load(name, schema, sound, report) == Result::Ok;
      seen.entry.why = report.error;
      seen.entry.author = sound.author;
    }
    seen.entry.favourite = favourite(name);
    out.push_back(seen.entry);
    all_seen[file] = std::move(seen);
  }
  return out;
}

PresetLibrary::Result PresetLibrary::load(const std::string& name, const Schema& schema, Sound& out, Report& report) const {
  report = Report{};
  fs::path path;
  if (!find(root_, name, path, report.error)) return Result::BadName;
  std::FILE* f = std::fopen(path.string().c_str(), "rb");
  if (!f) { report.error = "there is no preset named " + name; return Result::NotFound; }
  std::string text(kMaxBytes + 1, '\0');   // one byte past the limit is enough for read() to refuse it by size
  text.resize(std::fread(text.data(), 1, text.size(), f));
  const bool failed = std::ferror(f) != 0;
  std::fclose(f);
  if (failed) { report.error = "the preset's file can't be read"; return Result::Failed; }
  if (!valid_utf8(text) && !HORDE_SOUND_PLANTED(kAnyBytes)) { report.error = "the file is damaged: its text isn't UTF-8"; return Result::Failed; }
  Sound sound;
  report = read(text, schema, sound);
  if (!report.ok) return Result::Failed;
  sound.name = name;
  out = std::move(sound);
  return Result::Ok;
}

PresetLibrary::Result PresetLibrary::rename(const std::string& from, const std::string& to, std::string& error) {
  fs::path a, b;
  if (!find(root_, from, a, error) || !path_of(to, b, error)) return Result::BadName;
  std::error_code ec;
  if (!fs::exists(a, ec)) { error = "there is no preset named " + from; return Result::NotFound; }
  // "pad" to "Pad" is the same file on most Mac disks: that is a rename, not a preset in the way.
  if (from == to) return Result::Ok;
  const bool starred = favourite(from);
  ec = put_in_place(a, b, fs::equivalent(a, b, ec));
  // Both names can still be there: the old one's removal failed, or they were already two names of one file (a rename
  // that was cut short), which the system leaves as it is. Told by the folder's own entries: "pad" and "Pad" both
  // `exist` where there is one entry, and removing the old name there would remove the preset.
  if (!ec && has_entry(root_, a) && has_entry(root_, b)) fs::remove(a, ec);
  if (!ec) {
    std::string ignored;
    if (starred) (void)set_favourite(from, false, ignored);
    (void)set_favourite(to, starred, ignored);
    return Result::Ok;
  }
  error = ec == std::errc::file_exists ? "there is already a preset named " + to : ec.message();
  return ec == std::errc::file_exists ? Result::Exists : Result::Failed;
}

}  // namespace preview::sound
