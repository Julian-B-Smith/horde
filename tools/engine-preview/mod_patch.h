#pragma once
// A patch's modulation for the shell (ADR-439 A3): the mapping core's table (tools/mapping/mapping.h) with the LFOs' rows
// and shapes, the macros and the seeds; the edits the page makes of it; and the sound document's `mod` member. Host-free:
// no plug-in, engine or rack types. A Patch is plain data and edit_routes allocates nothing, so the audio thread may use
// both; the text functions are the main thread's.
//
// `mod` (SPEC-ENGINE MS-36), every value outright:
//   routes   [{source, target, corners {A..D: {depth, polarity, curve, lo, hi}}}]: a source by source_row().id, a target
//            by its own key, or, for a route that moves another route's depth, by that route's name, "env2>osc1.tablePos"
//   lfo      [{every row by its key: its four corners' values in the row's unit, a stepped one its option's name;
//            points [{id, t, y, u, four each}]; seed} x4]
//   macros   eight values, randomSeed
// Never saved: phases, draws, offsets. A route whose source or target this build lacks plays nothing and is kept, as is
// any member it doesn't know (X94). A wrong type refuses the whole text; a value out of range is clamped and said.
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "mapping/mapping.h"
#include "sound_document.h"

namespace preview::mod {

constexpr int kCorners = mapping::kCorners, kLfos = mapping::kLfos, kMacros = mapping::kMacros;
constexpr int kMacroRow = kLfos * mapping::kLfoParams;   // the macros' rows follow the LFOs' (mapping::row)

struct Patch {
  mapping::Routes routes;
  double value[mapping::kParams][kCorners];   // in the row's unit; a macro has one value, in [0]
  mapping::Shape shape[kLfos];
  std::uint32_t seed[kLfos + 1];              // the last: the per-note random's
  Patch();                                    // no routes, every row at its default
};
void apply(const Patch& p, mapping::Mapping& to);

// A row's host form: 0 to 1, or a stepped row's option index.
double host_max(int param);
double host_of(int param, double units);
double units_of(int param, double host);
void row_text(int param, double host, char* out, std::size_t size);
bool row_from_text(int param, const char* text, double& host);
std::string option(int param, int index);   // "" past the last

// ---- one edit of the table -------------------------------------------------------------------------------------------
struct RouteEdit {
  enum Has : std::uint8_t { kDepth = 1, kPolarity = 2, kCurve = 4, kLo = 8, kHi = 16 };
  bool remove = false;
  std::uint8_t source = 0, has = 0;   // has: which of the values below were named; the others stay as they are
  std::int8_t wire = -1;              // a source that moves the depth of the route named here, or -1: that route itself
  std::int8_t corner = -1;            // -1: all four
  mapping::Polarity polarity = mapping::Polarity::Unipolar;
  mapping::Curve curve = mapping::Curve::Linear;
  double depth = 0, lo = 0, hi = 1;
};
// A route that isn't there is made first, at MS-13's defaults. `target`: the named route's own.
mapping::Refusal edit_routes(mapping::Routes& r, const mapping::Target& target, const RouteEdit& e);
int source_of(std::string_view id);   // or -1
bool polarity_of(std::string_view name, mapping::Polarity& out);
bool curve_of(std::string_view name, mapping::Curve& out);
// "env2>osc1.tablePos" is that route's depth: the source moving it goes into e.wire, and `target` is left at the route's
// own. False when a name isn't one, or a depth route's depth is asked for.
bool name_route(std::string_view source, std::string_view target, RouteEdit& e, std::string& own_target);

// ---- the page's two messages -----------------------------------------------------------------------------------------
// {type: "route", op: "set" or "remove", source, target, corner?, depth?, polarity?, curve?, lo?, hi?}: no corner is all
// four. {type: "shape", lfo: 1 to 4, points: [{id?, t, y, u?}]}: a number is all four corners', a list each one's.
// False, with why, for one that can't be read; the values themselves are judged by edit_routes and Mapping::set_shape.
bool read_route_message(std::string_view json, RouteEdit& e, std::string& own_target, std::string& error);
bool read_shape_message(std::string_view json, int& lfo, mapping::Shape& out, std::string& error);

// ---- the text --------------------------------------------------------------------------------------------------------
struct Kept {   // what this build can't use, given back to the next save
  std::vector<std::string> routes;                              // whole, as JSON
  std::vector<std::pair<std::string, sound::Unknown>> members;  // a route's own, by its name
  sound::Unknown lfo[kLfos], unknown;
};
using FindTarget = std::function<bool(const std::string& key, mapping::Target& out)>;   // the engine's and the rack's

std::string write(const Patch& p, const Kept* kept = nullptr);
bool read(std::string_view text, const FindTarget& find, Patch& out, Kept& kept, std::vector<std::string>& said, std::string& error);
// The one form before `mod`: ENV 2 and 3 onto keys, a signed depth in v at the envelope's full level, scaled by its
// velocity row (`velocity`, for each), which that shell read once, at the load. Sums per key as it played them. Into one
// corner, or -1 for all four.
void add_old_routes(const std::vector<sound::Route>& old, int corner, const double velocity[2], const FindTarget& find, Patch& p, Kept& kept, std::vector<std::string>& said);

}  // namespace preview::mod
