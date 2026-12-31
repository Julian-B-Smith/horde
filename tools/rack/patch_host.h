#pragma once
// A slot whose module plays one of its own whole patches, not only a set of keys. The rack saves numbers per key; such a
// module's sound is a structure, so the slot also keeps ONE opaque text of it, which only the module reads.
//
// - THE PICK is an ordinary stepped key of the module (PatchHost::patch_key): host-visible, saved, morphed by nothing.
// - THE TEXT is horde's frame around the module's own bytes: "<frame version> <pick> <bytes>". It names the pick it is
//   the sound of, so a text left over from another pick (sound_document.h's carry_rack keeps the last one it was given)
//   is never played for it: the pick then wins, and the load says so.
// - It is bounded: kMaxPatchText here, and the slot's budget row over text and keys together (chunk.cpp, RS-6.12).
// - A text given by a load is saved back byte for byte until another patch is picked, even when this build's module
//   can't read it (a later module's): the pick plays, the load says so, and the next build that can read it still has it.
// - DECODING is the main thread's (service): the module builds the patch there and hands it to its own audio side, which
//   swaps it in over a short fade. The audio thread only asks whether there is anything to do (due).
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

class PatchSlots {
 public:
  // At the rack's prepare: the slot's module, and its pick's key index. A text given before it waits for it here.
  void bind(int slot, PatchHost* host, int key);
  // A load's text for the slot ("": none, so its pick loads). The next service builds it, unless it already plays.
  void give(int slot, std::string text);
  // The slot's text as a save writes it: "" when it has none, or when another patch was picked since it was built.
  std::string text(const Rack& rack, int slot) const;
  void copy_texts(const PatchSlots& from);   // for a save that works on a copy of the rack
  // Main thread: builds every slot's picked patch where it isn't the one built, and frees what the audio side returned.
  void service(const Rack& rack, std::vector<std::string>& report);
  // Audio thread: a service is due. Two atomic reads a slot.
  bool due(const Rack& rack) const;

 private:
  struct Slot {
    PatchHost* host = nullptr;
    int key = -1;
    std::string text;
    int unread = -1;              // the pick that was playing when its text could not be read: the text is kept for it alone
    std::atomic<int> built{-1};   // the pick the module was last handed; -1: none, or a text waits
  };
  Slot slot_[kMaxSlots];
};

}  // namespace rack
