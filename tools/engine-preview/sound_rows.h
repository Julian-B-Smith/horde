#pragma once
// What this build's saved sound can hold (sound_document.h's Schema), read from the engine's manifest, the morph's and the
// glide's rows and the wavetables, and the two forms of the rack's state into each other. No plug-in types: the shell
// (preview_plugin.cpp) and the tests use it. Main thread only.
#include <vector>

#include "horde_engine.h"
#include "rack/chunk.h"
#include "sound_document.h"

namespace preview::sound {

// A row a corner holds (MO-2): every one but Device rows and reserved ones, which no document names.
// A stepped row's option names, in order; none for a count (voices, unison, octave), whose value is its own name.
std::vector<std::string> options_of(const horde::ParamInfo& row);
bool corner_row(const horde::ParamInfo& row);

// `rows` in manifest order with their defaults as v. Built on the first call; every later call gets that one.
const Schema& shell_schema(const std::vector<const horde::ParamInfo*>& rows, const std::vector<double>& defaults);

// oscN.table is a slot of a document, not a key: a number would name another table once one is added, and a table this
// build lacks keeps its name. The row's v and the reference, and back; `known` false plays none.
Table table_of(const horde::ParamInfo& row, double v);
double table_v(const horde::ParamInfo& row, const Table& table, bool& known);

// A glide setting's value in a document, from its own units, and back.
double glide_v(int param, double units);
double glide_units(int param, double v);

std::vector<RackSlot> slots_of(const rack::FxState& fx);
rack::FxState fx_of(const std::vector<RackSlot>& slots);

}  // namespace preview::sound
