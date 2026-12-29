#pragma once
// The saved sound (ROADMAP B719 stage B; ADR-418 r5; SPEC-ENGINE IF-14): ONE readable JSON document, used for a Live
// project, a user preset, a factory preset and an undo snapshot. Host-free: no plug-in, no engine, no files, no clock.
// Main thread only: it allocates.
//
// WHY. The preview's chunk (bridge_core.h, versions 1 to 7) stores differences from a numbered factory preset, from a
// module's defaults and from D.2's, so re-voicing the bank or moving a default changes every old project. Here every
// value is written outright and by name. Nothing a read returns depends on a bank, and write() names every value.
//
// THE LAYOUT, version 1. Members in this order; keys inside a map sorted by name, so the same sound is the same bytes:
//   format "horde-sound", version 1
//   name, author, preset    the sound's own name and author; `preset` is only the name a menu shows (IF-14 (a))
//   patch    {key: value}   every key no corner holds: Device rows, polyphony, glide, the morph's settings and position
//   corners  [A, B, C, D]   each {params {key: value}, texts {name: text}, tables {slot: {name, id, recipe}},
//                           routes [{source, target, depth}]}
//   morph    {key: {mode, count, points [[x, y, v]...], lock [B, C, D]}}   only keys that hold a choice (MO-11, 21, 24)
//   rack     [{module, version, origin, slot, corners [{on, keys, chunk} x4], device {}}]   in chain order
//            a rack key is [units, v]: what the module hears, and what the host reads (tools/rack/chunk.h says why both)
//   macros   [{key, label, value}]
// A continuous value is a number in its key's own scale (an engine row's v). A stepped one is its option's NAME, or its
// NUMBER where the key has no names (polyphony 8, seed 1024): v = i/(n - 1) would move when an option is added.
// A v off its option grid is written {"v": x}, so it still reads back exactly.
//
// READING. All or nothing: damage (truncated, a wrong type, a number that is not finite, a key given twice, over
// kMaxBytes, another format, a version this build doesn't read) refuses the whole text and leaves `out` as it was.
// Otherwise: a missing key takes its named default, an option or number the key can't hold does too or is clamped, a
// table this build doesn't have keeps its reference, and a member this build doesn't know is kept and written back.
// Each of those is said once in the report, whichever corners it is in. No checksum: people may edit these by hand, so
// a digit changed to another digit is a different sound, not damage.
//
// ---- THE WIRING PLAN (preview_plugin.cpp; not done here, another lane is in that file) ------------------------------
// Each step builds and plays on its own. Names are today's functions.
//  1. sound_schema(): a static const Schema from rows() and the rack table, beside preset_values. One Key per
//     non-reserved row: name row.key, def t.default_v, per_corner = morph_resolves(row); a Step row's steps, `first` =
//     row.lo, options from the engine's param_text (demo_bank.cpp's options_of). Then D.2's settings (setting_row, not
//     per corner), "morph.x", "morph.y", "morph.waypointLaw" {tps, tin}, "morph.waypointClamp", and the glide lane's
//     glide_row keys, "glide.law" on (glide_voice.h: lo, hi and def in their own units; a stepped def is an index
//     there and i/(n - 1) here). Texts: osc1.ratios, osc2.ratios. Table slots and the known tables when the wavetable
//     engine joins.
//  2. capture_sound(s, now): replaces what state_save builds. shadow -> `patch` for keys no corner holds; corner_at,
//     corner_texts -> `corners`, with the shadow written over the audible corner while the morph is off (it IS that
//     corner; morph_state skips it for this reason today); morph_v, pos_x/y, modes, waypoints, locks as morph_state
//     reads them but with NO comparison against a default or preset_values. FX: saved_fx keeps its waiting-load logic,
//     and rack::capture needs a sibling that keeps every slot and key (today's skips a value at its default, which is
//     the same fault one level down). A preset change due and not built (H4) is captured from that preset's document
//     instead of the shadow. Then the glide's settings and `routes`: today they live only in kBank, so give Plugin its
//     own copies.
//     Every Unknown comes from the last document applied: keep that Sound, or what a newer build wrote is lost here.
//     Then carry_rack(that Sound, capture): rack::apply drops a slot whose module this build doesn't host, and a key its
//     module doesn't have, so the running rack alone would erase them at the next save. A slot apply refused for its
//     size (RS-6.12) stays out of the capture until the user changes it, and is carried the same way. Test: a document
//     with a made-up module and a made-up key, loaded and saved, still holds both.
//  3. apply_sound(s, sound): state_load's body after the order-of-arrival block, which stays as it is (ADR-418 r3).
//     load_morph's and the shadow's stores, from absolute values; while the morph is on the shadow of a corner key takes
//     the audible corner's value. rack::apply for a host load, rack::stage for a preset (Device keys kept, RS-4.5).
//     build_slot: load_state(kBank[preset].state) only gives a fresh engine; every row is then sent (keep_shadow), and
//     glide_s, glide_always and the routes come from Plugin, not kBank. So do env_velocity's two values, which scale
//     every route: today build_slot reads them from the engine while it still holds kBank's state, before the rows are
//     sent. They are the document's env2.velocity and env3.velocity rows: corner A's while the morph is on (what a
//     demo's kBank state gives now, and demo_render.cpp reads), the shadow's while it is off. A route's depth is in the
//     target's v; kBank's is in octaves, so capture writes octaves * octave_in_v(target) and build_slot no longer
//     multiplies. The schema lists no rack keys: a module's key the document lacks takes the module's default there, and
//     the rack says so.
//     Test, in smoke: one document with an ENV 2 and an ENV 3 route, loaded over two running presets whose bank states
//     differ in every row (both velocity rows by name), renders the same bytes. Must-fail plants: env_velocity, the
//     glide or the routes read from kBank[preset].
//  4. state_save keeps its flush while inactive and its one read of the wanted preset (read_wanted), then writes
//     write(capture_sound(s, now)). Its report goes to note_load; a false return is an error the host must see, and a
//     true one with anything in `defaulted` or `adjusted` is a capture that will load as a different sound: smoke holds
//     both empty. The plug-in keeps a key's list as the page sent it, up to 65 points, though the resolver refuses
//     one past max_points and keeps the list before it (MO-21): keep that one too, and capture it.
//     state_load: text that starts '{' is read() then apply_sound; a refusal goes the way a refused chunk does.
//     kPresetId keeps meaning a menu row: the row whose name is `preset`, else the running one with the saved name shown.
//  5. OLD PROJECTS, read once: text that starts "horde-engine-preview " goes through bridge_core's read_state (frozen
//     from then on), then from_preview(saved, base): the base preset's document, the chunk's differences laid over it,
//     and apply_sound. `base` must be TODAY's bank, frozen: gen_bank writes it once as documents, committed as a
//     fixture before the bank is re-voiced, else those projects move with the bank. Only the preview's own id meets
//     such text: horde (HORDE_PRODUCT, ADR-439 ruling 3) starts with documents and refuses it by name. The next save is
//     a document, so a project is translated at most once and never written in the old format again.
//  6. inactive_load, load_preset_morph and preset_fx read a bank entry's document through the same read and
//     apply_sound; gen_bank embeds documents. A factory preset, a user preset and a project are then one path. A
//     preset pick keeps Device rows and polyphony's cap as cap_polyphony does now.
//  7. save_sound (the audio thread's Save into a corner) does not change: it fills a corner, which a save then reads.
//     open_session does not change; the page's Save, Load and Rename messages call preset_library.h with
//     capture_sound/apply_sound, main thread. Undo keeps write()'s text per step.
//  8. bridge_core's write_state, differences and the kBank diffs go; tools/state_fields.json declares this document's
//     fields in their place (writer shell.sound), and smoke's whole-save comparisons run on the new text.
#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace preview::sound {

constexpr int kVersion = 1;
constexpr std::size_t kMaxBytes = std::size_t(1) << 20;   // state_load's own limit; write() refuses past it too (H5)

// ---- the tree a migration edits -------------------------------------------------------------------------------------
// Its own reader, not choc's: this one must refuse what a damaged file holds (a key twice, 1e999, text after the end,
// deep nesting) and keep an unknown number's digits as they were written.
struct Json {
  enum Kind { Null, Bool, Number, String, Array, Object } kind = Null;
  std::string text;   // a Number's digits as read, a String's decoded text, a Bool's word
  std::vector<Json> items;
  std::vector<std::pair<std::string, Json>> members;   // in the order read
  double number() const;
  Json* find(std::string_view key);
};
bool parse(std::string_view text, Json& out, std::string& error, bool document = false);   // a document may nest deeper than a part of one
std::string text_of(const Json& v);   // no whitespace
std::string number_text(double d);    // the fewest digits that read back as d

using Unknown = std::vector<std::pair<std::string, std::string>>;   // members this build doesn't know: name -> JSON text, in the order read

// ---- what a build knows ---------------------------------------------------------------------------------------------
struct Key {
  std::string name;
  double def = 0;                     // as the Sound holds it: a stepped key's i/(steps - 1)
  bool per_corner = false;
  double lo = 0, hi = 1;
  int steps = 0;                      // 0: continuous
  int first = 0;                      // the number option 0 is written as, where `options` is empty
  std::vector<std::string> options;
};
struct TextKey { std::string name, def; std::size_t max_bytes = 512; };   // one per corner
struct Table {
  std::string name, id;               // `id`: the recipe's hash (WT-45); two tables may share a name, never an id
  std::string recipe;                 // JSON text (WT-42); "" when there is none
  Unknown unknown;
};
struct Schema {
  std::vector<Key> keys;
  std::vector<TextKey> texts;
  std::vector<std::pair<std::string, Table>> table_slots;   // slot -> the table a corner that names none gets
  std::vector<Table> tables;                                // every table this build and library can play
  int max_points = 8;                                       // MO-21: a longer list loads as none, and is said
};

// ---- the sound -----------------------------------------------------------------------------------------------------
struct Route { std::string source, target; double depth = 0; Unknown unknown; };   // depth: in the target's v
struct Corner {
  std::map<std::string, double> params;
  std::map<std::string, std::string> texts;
  std::map<std::string, Table> tables;
  std::vector<Route> routes;
  Unknown unknown, unknown_params, unknown_texts;
};
struct Point { double x = 0, y = 0, v = 0; };
struct KeyMorph {
  std::string mode = "follow";   // follow, quantum, exempt
  int count = 0;                 // 0: as the morph; 2; 4
  std::vector<Point> points;     // in stored order
  bool locked = false;
  double lock[3] = {};
  Unknown unknown;
};
struct RackValue { double units = 0, v = 0; };   // v NaN: none, the rack derives it from the units
struct RackCorner {
  bool on = false;
  std::map<std::string, RackValue> keys;
  std::string chunk;             // the module's own opaque text, "" for none
  Unknown unknown;
};
struct RackSlot {
  std::string module, version, origin = "-";
  int slot = 0;
  RackCorner corners[4];
  std::map<std::string, RackValue> device;
  Unknown unknown;
};
struct Macro { std::string key, label; double value = 0; Unknown unknown; };
struct Sound {
  std::string name, author, preset;
  std::map<std::string, double> patch;
  Corner corners[4];
  std::map<std::string, KeyMorph> morph;
  std::vector<RackSlot> rack;
  std::vector<Macro> macros;
  Unknown unknown, unknown_patch, unknown_morph;
};
Sound defaults(const Schema& schema);

// For a save: puts back into `captured` what the rack could not take from the document last applied, so a build that
// lacks an effect doesn't erase it. `captured.rack` holds a slot for every module this build hosts, on or off, with
// every key; so a slot it lacks is carried whole, in its chain place, and a key it lacks is carried into its slot. A
// module's chunk is carried while the capture has none, and the slots' Unknown members are the document's.
void carry_rack(const Sound& applied, Sound& captured);

// ---- reading and writing ---------------------------------------------------------------------------------------------
// A list that says each thing once and stops growing: a damaged file can't make a report as long as itself.
struct Notes {
  std::vector<std::string> list;
  std::size_t more = 0;          // how many times something was left unsaid
  void add(const std::string& what);
  bool empty() const { return list.empty(); }
};
struct Report {
  bool ok = false;
  std::string error;             // why it was refused
  int version = 0;               // the text's own, before migration
  Notes defaulted;               // "params.osc1.level = 0.5"
  Notes adjusted;                // clamped, or an option, mode or list this build can't take
  Notes unknown;                 // kept, and written back
  Notes tables;                  // LOUD: "corner B osc1: table "Glass Choir" (id) is not in this build or library"
};
// Version n's document -> version n + 1's, in place. False refuses the load, `error` saying why. The default list is
// empty: version 1 is the first. Entry i migrates from version i + 1.
using Migration = bool (*)(Json& document, std::string& error);

Report read(std::string_view text, const Schema& schema, Sound& out);
// The same for a build whose version is migrations.size() + 1; the tests use it to prove the chain before it is needed.
Report read(std::string_view text, const Schema& schema, Sound& out, const std::vector<Migration>& migrations);

// False only when no load would take the text (over kMaxBytes, or read() refuses it: every text is read back before it
// is given out), `out` untouched and report.error saying why. A value that is not finite is left out and named in
// report.adjusted: the rest of the work is saved, and a load gives that key its default. A true return with nothing in
// report.defaulted and report.adjusted is a save that loads as this sound; each thing a load would default or correct
// (a key the Sound lacks or misspells, a value out of range, a list too long) is named there as read() names it.
bool write(const Sound& sound, const Schema& schema, std::string& out, Report* report = nullptr);

#ifdef HORDE_SOUND_PLANTS   // the test build only: one binary holds every must-fail plant
extern int g_plant;
enum Plant { kNoPlant, kDropKey, kSwapCorner, kRound, kTruncate, kHalfApply, kForgetUnknown, kQuietTable, kOverwrite, kInPlace,
             kQuietSave, kReuseTemp, kDropModule };
#define HORDE_SOUND_PLANTED(name) (preview::sound::g_plant == preview::sound::name)
#else
#define HORDE_SOUND_PLANTED(name) false
#endif

}  // namespace preview::sound
