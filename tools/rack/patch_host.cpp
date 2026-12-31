// See patch_host.h.
#include "rack/patch_host.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "rack/rack.h"

namespace rack {

namespace {
constexpr std::string_view kFrame = "1 ";
constexpr std::size_t kKeysRoom = 2048;   // the chunk's lines of a slot's keys, and the frame
int pick_of(const Rack& rack, int slot, int key) { return int(std::lround(rack.units(slot, key))); }
int hex(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
}  // namespace

std::string frame_patch(int pick, std::string_view bytes) {
  return std::string(kFrame) + std::to_string(pick) + " " + std::string(bytes);
}

bool read_patch_frame(std::string_view text, int& pick, std::string_view& bytes) {
  if (text.substr(0, kFrame.size()) != kFrame) return false;
  text.remove_prefix(kFrame.size());
  const std::size_t space = text.find(' ');
  if (space == 0 || space == std::string_view::npos || space > 6) return false;
  pick = 0;
  for (char c : text.substr(0, space)) {
    if (c < '0' || c > '9') return false;
    pick = 10 * pick + (c - '0');
  }
  bytes = text.substr(space + 1);
  return !bytes.empty();
}

std::string escape_patch(std::string_view text) {
  static const char* const digits = "0123456789ABCDEF";
  std::string out;
  for (unsigned char c : text)
    if (c > 0x20 && c < 0x7f && c != '%') out += char(c);
    else out += '%', out += digits[c >> 4], out += digits[c & 15];
  return out;
}

bool unescape_patch(std::string_view line, std::string& text) {
  text.clear();
  for (std::size_t i = 0; i < line.size(); ++i) {
    if (line[i] != '%') { text += line[i]; continue; }
    if (i + 2 >= line.size()) return false;
    const int a = hex(line[i + 1]), b = hex(line[i + 2]);
    if (a < 0 || b < 0) return false;
    text += char(16 * a + b);
    i += 2;
  }
  return true;
}

void PatchSlots::bind(int slot, PatchHost* host, int key) {
  if (slot < 0 || slot >= kMaxSlots) return;
  Slot& s = slot_[slot];
  s.host = host;
  s.key = key;
  s.built.store(-1, std::memory_order_relaxed);
}

void PatchSlots::give(int slot, std::string text) {
  if (slot < 0 || slot >= kMaxSlots) return;
  Slot& s = slot_[slot];
  if (text == s.text) return;   // it plays already, or waits already: an undo that changed only keys builds nothing
  s.text = std::move(text);
  s.unread = -1;
  s.built.store(-1, std::memory_order_relaxed);
}

std::string PatchSlots::text(const Rack& rack, int slot) const {
  if (slot < 0 || slot >= kMaxSlots) return "";
  const Slot& s = slot_[slot];
  int pick = 0;
  std::string_view bytes;
  if (s.key < 0) return s.text;   // no module yet: as given
  if (!read_patch_frame(s.text, pick, bytes)) return s.unread < 0 || s.unread == pick_of(rack, slot, s.key) ? s.text : "";
  return pick == pick_of(rack, slot, s.key) ? s.text : "";
}

void PatchSlots::copy_texts(const PatchSlots& from) {
  for (int i = 0; i < kMaxSlots; ++i) slot_[i].text = from.slot_[i].text, slot_[i].key = from.slot_[i].key, slot_[i].unread = from.slot_[i].unread;
}

void PatchSlots::service(const Rack& rack, std::vector<std::string>& report) {
  for (int i = 0; i < rack.slots(); ++i) {
    Slot& s = slot_[i];
    if (!s.host) continue;
    s.host->collect();
    const int want = pick_of(rack, i, s.key);
    if (s.built.load(std::memory_order_relaxed) == want) continue;
    const std::string who = "fx[" + rack.table()->slots[std::size_t(i)].module + "]: ";
    const std::string number = std::to_string(want + 1);
    std::string why;
    bool done = false;
    if (!s.text.empty()) {
      int pick = 0;
      std::string_view bytes;
      if (!read_patch_frame(s.text, pick, bytes)) {
        why = "its form is unknown to this build";
        if (s.unread < 0) s.unread = want;
        else if (s.unread != want) s.text.clear();
      }
      else if (pick != want) s.text.clear();   // of the pick before: this one is loaded fresh
      else done = s.host->load(bytes, why);
      if (!done && !s.text.empty()) report.push_back(who + "the saved patch can't be read (" + why + "); patch " + number + " plays as this build has it, and the saved one is kept");
    }
    if (!done) {
      why.clear();
      if (!s.host->select(want, why)) report.push_back(who + "patch " + number + " was refused (" + why + "); the one before plays on");
      else if (s.text.empty()) {
        const std::string bytes = s.host->bytes();
        // The budget counts the slot's keys beside it, and a save over it would load dry.
        const std::size_t budget = rack.effective_budget(i), room = std::min(kMaxPatchText, budget) - kKeysRoom;
        if (!bytes.empty() && budget > kKeysRoom && bytes.size() <= room) s.text = frame_patch(want, bytes);
        else report.push_back(who + "patch " + number + " can't be saved whole; a save names it by its number");
      }
    }
    s.built.store(want, std::memory_order_relaxed);
  }
}

bool PatchSlots::due(const Rack& rack) const {
  for (int i = 0; i < rack.slots(); ++i) {
    const Slot& s = slot_[i];
    if (s.host && (s.built.load(std::memory_order_relaxed) != pick_of(rack, i, s.key) || s.host->wants_main())) return true;
  }
  return false;
}

}  // namespace rack
