#pragma once
// One window's user presets and its undo history: the page's `library`, `undo` and `redo` messages in, the frame's
// `library`, `history` and `replies` members out. Host-free: the plug-in is the Shell below, so the tests drive all of it
// without one. Main thread only; it reads and writes files.
//
// ONE FORM. A preset, an undo step and a project are the same document (sound_document.h), applied by the same path, so
// a sound can't come back differently from one than from another.
//
// A STEP holds the sound before it and after it, and undo merges: only what the step changed goes back, so what the host
// automated meanwhile stays (ADR-235 item 2: playback is not history). A preset load takes the whole sound back.
// Off until the page's first library or undo message: a page that keeps its own history must not pay for a second one.
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "preset_library.h"

namespace preview::sound {

// Every member that differs between `from` and `to` as `to` has it, and the rest as `now` has it. A list is one value where
// its length changed. False where one of them isn't JSON.
bool merge(const std::string& now, const std::string& from, const std::string& to, bool keep_pad, std::string& out);

class PresetSession {
 public:
  struct Shell {
    std::function<bool(std::string& text, std::string& error)> capture;
    // A document over everything held, as a host's restore. `seq`: the message it answers. False: refused, nothing changed.
    std::function<bool(const std::string& text, std::int64_t seq, std::string& error)> apply;
    std::function<void(const std::string& name)> named;            // the sound held is now this preset, for the next save
    std::function<bool(std::string& name)> current;                // the name shown; true when a document gave it
    std::function<std::string(int index)> factory;                 // a bank entry's name
  };
  PresetSession(std::filesystem::path root, const Schema& schema, Shell shell) : library_(std::move(root)), schema_(schema), shell_(std::move(shell)) {}

  // Every page message, before its edits are queued. True when it is this class's own. `settled`: every edit sent before it
  // has been applied and no load is on its way.
  bool receive(const std::string& json, std::int64_t seq, bool settled);
  void frame(bool settled);              // once a frame, before the members below are read
  bool wants_settled() const { return !waiting_.empty() || (step_ && !step_->held); }
  void host_loaded();                    // a project was opened: its history starts here
  std::string members();                 // `"library":..,"history":..,"replies":..` with a comma before each, only what changed
  void reopen() {                        // a new page knows nothing, and the gesture an old one left open has no end
    library_due_ = history_due_ = on_;
    if (step_) step_->held = 0;
  }

 private:
  using Text = std::shared_ptr<const std::string>;
  struct Step { std::string kind, label, key; Text before, after; bool whole = false; };
  struct Open { Step step; std::string run; int held = 0; bool ended = false; std::int64_t last = 0; };
  struct Ask { std::string type, op, name, to; bool on = false; std::int64_t seq = 0, since = 0; };
  void run(const Ask& ask);
  void step(Open&& next, bool settled);
  bool close();                          // the open step into the history
  Text capture(std::string& error);
  void reply(const Ask& ask, const std::string& error, const std::string& name, bool exists = false, const std::vector<std::string>& notes = {});

  PresetLibrary library_;
  const Schema& schema_;
  Shell shell_;
  bool on_ = false, library_due_ = false, history_due_ = false;
  std::deque<Step> steps_;
  std::size_t at_ = 0;                   // steps before it are done, from it on undone
  std::ptrdiff_t clean_ = 0;             // at_ when the sound was last loaded or saved; -1: no longer in the history
  std::unique_ptr<Open> step_;
  std::deque<Ask> waiting_;
  std::int64_t frames_ = 0;
  std::string user_;                     // the preset this window loaded or saved last
  std::string sent_current_, sent_history_, replies_;
};

}  // namespace preview::sound
