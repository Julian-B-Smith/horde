// A window's user presets and undo history. See preset_session.h.
#include "preset_session.h"

#include "utf8.h"

namespace preview::sound {

namespace {

constexpr std::size_t kMostBytes = std::size_t(16) << 20;   // the history's own texts; the oldest steps go first
constexpr std::int64_t kIdle = 15;       // frames without another edit of a run before its step closes: half a second
constexpr std::int64_t kPatience = 90;   // frames an ask waits for edits a host that isn't running us will never apply

std::string json_string(const std::string& s) { Json j; j.kind = Json::String; j.text = clean_utf8(s); return text_of(j); }
std::string text_at(Json& j, const char* key) {
  const Json* v = j.find(key);
  return v && v->kind == Json::String ? v->text : std::string();
}

// `now` with what changed from `from` to `to`.
void merge_into(Json& now, Json& from, Json& to) {
  if (text_of(from) == text_of(to)) return;
  if (now.kind == Json::Object && from.kind == Json::Object && to.kind == Json::Object) {
    std::vector<std::pair<std::string, Json>> out;
    for (auto& [key, value] : now.members) {
      Json *a = from.find(key), *b = to.find(key);
      if (a && !b) continue;                       // the step added it
      if (a && b) merge_into(value, *a, *b);
      out.emplace_back(key, std::move(value));
    }
    now.members = std::move(out);
    for (auto& [key, value] : to.members)
      if (!now.find(key) && (!from.find(key) || text_of(*from.find(key)) != text_of(value))) now.members.emplace_back(key, value);
    return;
  }
  if (now.kind == Json::Array && from.kind == Json::Array && to.kind == Json::Array && now.items.size() == from.items.size() && from.items.size() == to.items.size()) {
    for (std::size_t i = 0; i < now.items.size(); ++i) merge_into(now.items[i], from.items[i], to.items[i]);
    return;
  }
  now = to;
}

}  // namespace

bool merge(const std::string& now, const std::string& from, const std::string& to, bool keep_pad, std::string& out) {
  Json n, f, t;
  std::string error;
  if (!parse(now, n, error, true) || !parse(from, f, error, true) || !parse(to, t, error, true)) return false;
  if (keep_pad)   // the pad is played, not edited: an undo never moves it
    for (Json* j : {&f, &t})
      if (Json* patch = j->find("patch")) std::erase_if(patch->members, [](const auto& m) { return m.first == "morph.x" || m.first == "morph.y"; });
  merge_into(n, f, t);
  out = text_of(n);
  return true;
}

PresetSession::Text PresetSession::capture(std::string& error) {
  auto text = std::make_shared<std::string>();
  if (!shell_.capture(*text, error)) return nullptr;
  return text;
}

void PresetSession::reply(const Ask& ask, const std::string& error, const std::string& name, bool exists, const std::vector<std::string>& notes) {
  if (!replies_.empty()) replies_ += ',';
  replies_ += "{\"seq\":" + std::to_string(ask.seq) + ",\"op\":" + json_string(ask.type == "library" ? ask.op : ask.type) + ",\"ok\":" + (error.empty() ? "true" : "false") +
              ",\"error\":" + json_string(error) + ",\"exists\":" + (exists ? "true" : "false") + ",\"name\":" + json_string(name) + ",\"notes\":[";
  for (std::size_t i = 0; i < notes.size(); ++i) replies_ += (i ? "," : "") + json_string(notes[i]);
  replies_ += "]}";
}

void PresetSession::host_loaded() {
  steps_.clear();
  step_.reset();
  at_ = 0, clean_ = 0;
  user_.clear();
  history_due_ = on_;
}

bool PresetSession::holds(const std::string& json) {
  if (waiting_.empty()) return false;
  held_.push_back(json);
  return true;
}

bool PresetSession::next_held(std::string& json) {
  if (held_.empty() || !waiting_.empty()) return false;
  json = std::move(held_.front());
  held_.pop_front();
  return true;
}

void PresetSession::refuse(const std::string& why) {
  refuse_ = why;
  while (!why.empty() && !waiting_.empty()) reply(waiting_.front(), why, waiting_.front().name), waiting_.pop_front();
}

bool PresetSession::closing(bool settled) {
  if (closing_ <= 0) return false;
  if (settled) {
    frame(true);                         // an ask the window left waiting
    if (held_.empty()) {
      if (!HORDE_SOUND_PLANTED(kStepLeftOpen)) (void)close();
      closing_ = 0;
      return false;
    }
  }
  return --closing_ > 0;
}

bool PresetSession::close() {
  if (!step_) return true;
  std::string error;
  Text after = capture(error);
  if (!after) return false;
  Step done = std::move(step_->step);
  step_.reset();
  if (*after == *done.before) return true;   // a click that changed nothing, or a refused edit
  // The pad alone moved: performance, not a step.
  std::string same, moved;
  if (!done.whole && merge(*done.before, *done.before, *done.before, true, same) && merge(*done.before, *done.before, *after, true, moved) && same == moved) return true;
  done.after = std::move(after);
  while (steps_.size() > at_) steps_.pop_back();
  if (clean_ > std::ptrdiff_t(at_)) clean_ = -1;
  const bool load = done.kind == "preset" || done.kind == "library";
  steps_.push_back(std::move(done));
  at_ = steps_.size();
  if (load) clean_ = std::ptrdiff_t(at_);
  std::size_t bytes = 0;
  for (const Step& s : steps_) bytes += s.before->size() + s.after->size();
  while (bytes > kMostBytes && steps_.size() > 1) {
    bytes -= steps_.front().before->size() + steps_.front().after->size();
    steps_.pop_front();
    --at_;
    if (clean_ >= 0) --clean_;
  }
  return true;
}

// One edit of the page: more of the open step, or the start of the next. `settled` false with a step open means its edits
// haven't all been applied yet, so no picture of the sound between the two exists: they become one step.
void PresetSession::step(Open&& next, bool settled) {
  if (step_) {
    const bool same = step_->run == next.run && !step_->ended;
    if (same || step_->held > 0 || !settled || !close()) {
      step_->last = frames_;
      step_->held += next.held;
      if (next.step.whole) step_->step.kind = next.step.kind, step_->step.label = next.step.label, step_->step.key = next.step.key, step_->step.whole = true;
      return;
    }
  }
  std::string error;
  next.step.before = capture(error);
  if (!next.step.before) return;
  next.last = frames_;
  step_ = std::make_unique<Open>(std::move(next));
}

bool PresetSession::receive(const std::string& json, std::int64_t seq, bool settled) {
  Json m;
  std::string error;
  if (json.find("\"library\"") == std::string::npos && json.find("do\"") == std::string::npos && !on_) return false;   // not ours, and off
  if (!parse(json, m, error)) return false;
  const std::string type = text_at(m, "type");
  if (type == "library" || type == "undo" || type == "redo") {
    if (!on_) on_ = library_due_ = history_due_ = true;
    Ask ask;
    ask.type = type, ask.op = text_at(m, "op"), ask.seq = seq, ask.since = frames_;
    ask.name = text_at(m, ask.op == "rename" ? "from" : "name"), ask.to = text_at(m, "to");
    if (const Json* on = m.find(ask.op == "favourite" ? "on" : "replace")) ask.on = on->kind == Json::Bool && on->text == "true";
    if (!refuse_.empty()) { reply(ask, refuse_, ask.name); return true; }
    waiting_.push_back(std::move(ask));
    // At once where it can be: an edit the page sends next must land after it, not under it.
    while (settled && !waiting_.empty()) {
      const Ask first = std::move(waiting_.front());
      waiting_.pop_front();
      run(first);
    }
    return true;
  }
  if (!on_) return false;

  Open next;
  Step& s = next.step;
  s.kind = type;
  if (type == "gesture") {
    s.key = s.label = text_at(m, "key");
    if (s.key == "morph.x" || s.key == "morph.y") return false;   // the pad is no step, and an edit made while it is held is its own
    if (text_at(m, "phase") == "end") {
      if (step_ && step_->held > 0 && --step_->held == 0) step_->ended = true, step_->last = frames_;
      return false;
    }
    next.held = 1;
    s.kind = "set";
  } else if (type == "set" || type == "corner") {
    Json* values = m.find("values");
    if (!values || values->members.empty()) return false;
    s.key = values->members.size() == 1 ? values->members[0].first : "";
    s.label = s.key.empty() ? std::to_string(values->members.size()) + " controls" : s.key;
    for (const auto& member : values->members) next.run += member.first + ' ';
  } else if (type == "morph") {
    s.label = "Morph settings";
  } else if (type == "modes") {
    s.label = "Morph modes";
  } else if (type == "waypoints" || type == "lock") {
    s.key = text_at(m, "key"), s.label = (type == "lock" ? "Morph lock, " : "Morph waypoints, ") + s.key;
  } else if (type == "waypointLaw") {
    s.label = "Morph waypoints";
  } else if (type == "route") {
    s.key = text_at(m, "target");
    s.label = (text_at(m, "op") == "remove" ? "Remove route, " : "Route, ") + text_at(m, "source") + " to " + s.key;
    next.run = s.label;
  } else if (type == "shape") {
    const Json* lfo = m.find("lfo");
    s.key = "lfo" + (lfo ? lfo->text : std::string()), s.label = "Shape, " + s.key;
  } else if (type == "save") {
    const Json* index = m.find("index");
    s.label = std::string("Save to corner ") + (index && index->number() >= 0 && index->number() <= 3 ? char('A' + int(index->number())) : '?');
  } else if (type == "preset") {
    const Json* index = m.find("index");
    if (!index) return false;
    s.label = "Load " + shell_.factory(int(index->number())), s.whole = true;
    user_.clear();                    // the sound is no longer that preset's
    next.run = std::to_string(seq);   // the same preset twice is two loads
  } else {
    return false;   // the pad, what the page draws, a hello
  }
  next.run = type + ' ' + s.key + ' ' + next.run;
  if (const std::string named = text_at(m, "step"); !named.empty()) s.label = named, next.run = "step " + named;
  step(std::move(next), settled);
  return false;
}

void PresetSession::frame(bool settled) {
  ++frames_;
  while (!waiting_.empty()) {
    if (!settled && frames_ - waiting_.front().since < kPatience) return;
    const Ask ask = std::move(waiting_.front());
    waiting_.pop_front();
    if (settled) run(ask);
    else reply(ask, "the last changes have not reached the sound yet, because the host is not running this plug-in. Start playback, then try again", ask.name);
  }
  if (step_ && settled && step_->held == 0 && (step_->ended || step_->step.whole || frames_ - step_->last > kIdle)) (void)close();
}

void PresetSession::run(const Ask& ask) {
  std::string error;
  std::vector<std::string> notes;
  const auto take = [&](const Report& r) {
    for (const Notes* n : {&r.tables, &r.defaulted, &r.adjusted, &r.unknown}) notes.insert(notes.end(), n->list.begin(), n->list.end());
  };
  if (!close()) { reply(ask, "the sound could not be read", ask.name); return; }

  if (ask.type != "library") {
    const bool undo = ask.type == "undo";
    if (undo ? at_ == 0 : at_ == steps_.size()) { reply(ask, undo ? "there is nothing to undo" : "there is nothing to redo", ""); return; }
    const Step& s = steps_[undo ? at_ - 1 : at_];
    const std::string &from = undo ? *s.after : *s.before, &to = undo ? *s.before : *s.after;
    std::string text = to;
    if (!s.whole && !HORDE_SOUND_PLANTED(kUndoAll)) {
      const Text now = capture(error);
      if (!now || !merge(*now, from, to, true, text)) { reply(ask, error.empty() ? "the sound could not be read" : error, s.label); return; }
    }
    if (!shell_.apply(text, ask.seq, error)) { reply(ask, error, s.label); return; }
    if (s.whole) user_.clear();   // which preset the sound came from is no longer sure, so Save asks for a name
    at_ += undo ? -1 : 1;
    reply(ask, "", s.label);
    return;
  }

  using Result = PresetLibrary::Result;
  Result result = Result::Ok;
  std::string name = ask.name;
  if (ask.op == "list") {
    library_due_ = history_due_ = true;
  } else if (ask.op == "load") {
    Sound sound;
    Report report;
    result = library_.load(name, schema_, sound, report);
    error = report.error;
    take(report);
    std::string text;
    if (result == Result::Ok && !write(sound, schema_, text, &report)) result = Result::Failed, error = report.error;
    if (result == Result::Ok) {
      Open load;
      load.step.kind = "library", load.step.label = "Load " + name, load.step.whole = true;
      step(std::move(load), true);
      if (!shell_.apply(text, ask.seq, error)) result = Result::Failed, step_.reset();
      else user_ = name, (void)close(), clean_ = std::ptrdiff_t(at_);
    }
  } else if (ask.op == "save" || ask.op == "saveAs") {
    const bool over = ask.op == "save";
    if (over) {
      std::string held;
      const bool document = shell_.current(held);
      if (document && !user_.empty() && held == user_) name = held;
      else { reply(ask, "this sound isn't one of your presets yet: save it under a name", ""); return; }
    }
    const Text now = capture(error);
    Sound sound;
    Report report;
    if (now) report = read(*now, schema_, sound);
    if (!now || !report.ok) { reply(ask, error.empty() ? report.error : error, name); return; }
    sound.name = name;
    result = library_.save(sound, schema_, over || ask.on, report);
    error = report.error;
    if (result == Result::Ok) {
      if (!over && !ask.on) { std::string ignored; (void)library_.set_favourite(name, false, ignored); }   // a mark a file of that name left behind
      shell_.named(name);
      user_ = name;
      clean_ = std::ptrdiff_t(at_);
      take(report);
    } else if (error.empty()) error = "the preset could not be saved";
  } else if (ask.op == "rename") {
    result = library_.rename(name, ask.to, error);
    if (result == Result::Ok) {
      if (user_ == name) {
        // The sound takes the new name only while it still has the old one: named over any other sound, the next save
        // would write that over this preset.
        std::string held;
        if ((shell_.current(held) && held == name) || HORDE_SOUND_PLANTED(kRenameNames)) user_ = ask.to, shell_.named(ask.to);
        else user_.clear();
      }
      name = ask.to;
    }
  } else if (ask.op == "delete") {
    result = library_.remove(name, error);
    if (result == Result::Ok && user_ == name) user_.clear();
  } else if (ask.op == "restore") {
    result = library_.restore(name, error);
  } else if (ask.op == "favourite") {
    result = library_.set_favourite(name, ask.on, error);
  } else {
    reply(ask, "horde doesn't know the request \"" + ask.op + "\"", name);
    return;
  }
  if (result != Result::Ok && error.empty()) error = "that didn't work";
  if (ask.op != "load") library_due_ = true;
  reply(ask, result == Result::Ok ? "" : error, name, result == Result::Exists, notes);
}

std::string PresetSession::members() {
  if (!on_) return "";
  std::string out, held;
  const bool document = shell_.current(held);
  // A project's own name is a preset's only while this window knows it loaded or saved that preset.
  const std::string current = "{\"name\":" + json_string(held) + ",\"user\":" + (document && held == user_ && !user_.empty() ? "true" : "false") + ",\"edited\":" +
                              (std::ptrdiff_t(at_) != clean_ ? "true" : "false") + '}';
  if (library_due_) {
    out += ",\"library\":{\"presets\":[";
    bool first = true;
    for (const PresetLibrary::Entry& e : library_.entries(schema_)) {
      out += (first ? "" : ",") + std::string("{\"name\":") + json_string(e.name) + ",\"author\":" + json_string(e.author) + ",\"favourite\":" + (e.favourite ? "true" : "false") +
             ",\"readable\":" + (e.readable ? "true" : "false") + ",\"why\":" + json_string(e.why) + '}';
      first = false;
    }
    out += "],\"trash\":[";
    first = true;
    for (const std::string& name : library_.trash()) out += (first ? "" : ",") + json_string(name), first = false;
    out += "],\"current\":" + current + '}';
  } else if (current != sent_current_) {
    out += ",\"library\":{\"current\":" + current + '}';
  }
  const auto step = [](const Step& s) { return "{\"kind\":" + json_string(s.kind) + ",\"key\":" + json_string(s.key) + ",\"label\":" + json_string(s.label) + '}'; };
  const std::string history = "{\"undo\":" + (at_ > 0 ? step(steps_[at_ - 1]) : std::string("null")) + ",\"redo\":" + (at_ < steps_.size() ? step(steps_[at_]) : std::string("null")) + '}';
  if (history_due_ || history != sent_history_) out += ",\"history\":" + history;
  if (!replies_.empty()) out += ",\"replies\":[" + replies_ + ']';
  sent_current_ = current, sent_history_ = history;
  replies_.clear();
  library_due_ = history_due_ = false;
  return out;
}

}  // namespace preview::sound
