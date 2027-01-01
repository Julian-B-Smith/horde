#pragma once
// A slot whose module plays one of its own whole patches, not only a set of keys. The rack saves numbers per key; such a
// module's sound is a structure, so the slot also keeps ONE opaque text of it, which only the module reads.
//
// - THE PICK is a stepped key of the module (PatchHost::patch_key): saved, undoable, morphed by nothing, and no automation
//   target (KeyRow::automate): a new patch is built on the main thread, so it sounds at no fixed time.
// - THE TEXT is horde's frame around the module's own bytes: "<frame version> <pick> <bytes>". It names the pick it is
//   the sound of, so a text left over from another pick (sound_document.h's carry_rack keeps the last one it was given)
//   is never played for it: the pick then wins, and the load says so.
// - It is bounded: kMaxPatchText here, and the slot's budget row over text and keys together (chunk.cpp, RS-6.12).
// - A text given by a load is saved back byte for byte until another patch is picked, even when this build's module
//   can't read it (a later module's): the pick plays, the load says so, and the next build that can read it still has it.
// - DECODING is the main thread's (service): the module builds the patch there and hands it to its own audio side, which
//   swaps it in over a short fade. The audio thread only asks whether there is anything to do (due).
// - A PRESET LOAD brings a whole module, its patch already built (Rack::build_patches), and the slot changes to it at the
//   load's own boundary. Built into the module that plays, the preset would start on the patch before, and what that one
//   echoed would ring on for as long as its feedback lasts.
#include <atomic>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "rack/slot_table.h"

namespace rack {

class Rack;

constexpr std::size_t kMaxPatchText = 16384;   // the reader's own bound, above every budget row

// What an adapter of such a module implements beside admission::Module. Main thread, all but wants_main.
class PatchHost {
 public:
  virtual ~PatchHost() = default;
  virtual const char* patch_key() const = 0;
  // Each builds a patch and hands it to the audio side, at the values its keys hold. False: refused, `why` says it, and
  // what played plays on.
  virtual bool select(int pick, std::string& why) = 0;
  virtual bool load(std::string_view bytes, std::string& why) = 0;
  virtual std::string bytes() = 0;       // of the patch last handed over; "" when it can't be saved
  virtual void collect() = 0;            // deletes what the audio side is done with
  virtual bool wants_main() const = 0;   // any thread: collect has something to do
};

// "<version> <pick> <bytes>", and back. False: not a frame this build reads.
std::string frame_patch(int pick, std::string_view bytes);
bool read_patch_frame(std::string_view text, int& pick, std::string_view& bytes);
// The text on one line of the chunk: everything outside printable ASCII, the space and '%' as %XX.
std::string escape_patch(std::string_view text);
bool unescape_patch(std::string_view line, std::string& text);

// A slot's module and the text it plays, changed as one by a preset load, so a save never pairs one patch with another's.
struct PatchSeat {
  PatchHost* host = nullptr;
  std::string text;
  int unread = -1;              // the pick that was playing when its text could not be read: the text is kept for it alone
  std::atomic<int> built{-1};   // the pick the module was last handed; -1: none, or a text waits
};

class PatchSlots {
 public:
  PatchSlots();
  ~PatchSlots();
  // At the rack's prepare: the slot's module, and its pick's key index. A text given before it waits for it here.
  void bind(int slot, PatchHost* host, int key);
  // A load's text for the slot ("": none, so its pick loads). The next service builds it, unless it already plays.
  void give(int slot, std::string text);
  // The slot's text as a save writes it: "" when it has none, or when another patch was picked since it was built.
  std::string text(const Rack& rack, int slot) const;
  void copy_texts(const PatchSlots& from);   // for a save that works on a copy of the rack
  // Main thread: `pick` built into a seat no audio runs yet. False: refused, and nothing is said (the slot's own service
  // says it).
  static bool build(const Rack& rack, int slot, int pick, PatchSeat& seat, std::vector<std::string>& report);
  int key(int slot) const { return slot_[slot].key; }   // its pick's key index; -1: no patches of its own
  // The audio thread, or the main one while nothing processes: the seat a preset load brings. Returns the one before.
  PatchSeat* take(int slot, PatchSeat* seat);
  // Main thread: builds every slot's picked patch where it isn't the one built, and frees what the audio side returned.
  void service(const Rack& rack, std::vector<std::string>& report);
  // Audio thread: a service is due. Two atomic reads a slot.
  bool due(const Rack& rack) const;

 private:
  struct Slot {
    int key = -1;
    // Owned. The main thread reads it once per call and works on that seat to the end: one a load takes away meanwhile
    // lives on in the load (Staged), which the main thread deletes.
    std::atomic<PatchSeat*> seat{nullptr};
  };
  static bool hand(const Rack& rack, int slot, int want, PatchSeat& seat, std::vector<std::string>& report);
  Slot slot_[kMaxSlots];
};

}  // namespace rack
