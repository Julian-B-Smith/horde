#pragma once
// The 1.0 scope (ADR-439, 2026-12-31): which of the engine's rows a player can reach. This table is the one place that
// says so; everything else asks closed(). scope.json is the ruled list, row by row, and `sound_probe --scope` holds this
// table and the built plug-in to it.
//
// A closed row is no host parameter, no route's target and no edit's, from the page, a roll or the morph. It keeps its
// engine code and its id, a value a saved sound holds for it still plays, and that value is saved back as it was.
#include <algorithm>
#include <string_view>
#include <vector>

#include "horde_engine.h"
#include "tables.h"

namespace preview::scope {

// '#' is one digit; a '*' at the end is the rest of the key.
inline constexpr std::string_view kBaked[] = {
    "env#.hold", "env#.attackCurve", "env#.decayCurve", "env#.releaseCurve", "env#.oneShot", "env4.*",
    "osc#.distribution", "osc#.seed", "osc#.detuneLaw", "osc#.detuneRange", "osc#.harmonicReach", "osc#.anchor", "osc#.phaseLag",
    "osc#.pivot", "osc#.driftRate", "osc#.inertia", "osc#.phase", "osc#.retrigger", "osc#.onsetScatter", "osc#.timingCorrection",
    "osc#.panImage", "osc#.panInvert", "osc#.panMotion", "osc#.bandLimit", "osc#.motionGrain", "osc#.crossMod", "osc#.feedback",
    "osc#.spreadLaw", "osc#.spreadDrift", "osc#.loopDrive", "osc#.wt.syncIn", "osc#.wt.syncHz",
    "sub.pulseWidth", "sub.bumpAmount", "sub.bumpPhase", "sub.semitones", "sub.fine", "sub.startPhase", "sub.keytrack", "sub.order",
    "sub.priority", "sub.softness", "sub.bumpHarmonic", "sub.bump2Harmonic", "sub.bump2Amount", "sub.bump2Phase", "sub.pitch",
    "sub.erode", "sub.crunch", "sub.character",
    "noise.type", "noise.density", "noise.rate", "noise.length", "noise.filter", "noise.cutoff", "noise.resonance", "noise.keytrack",
    "noise.pitch", "noise.spread", "noise.lfsrKeytrack",
    "filter#.ring",
};
// The blade engine's, which left the engine with it: closed by name still, so none comes back open, and their ids stay
// retired (host_ids.lock.json).
inline constexpr std::string_view kBlades[] = {
    "osc#.blade#.*", "osc#.baseWave", "osc#.quantize", "osc#.stacking", "osc#.upperHears", "osc#.collisionPitch", "osc#.collisionBite",
};

inline bool matches(std::string_view key, std::string_view pattern) {
  std::size_t i = 0;
  for (; i < pattern.size(); ++i) {
    if (pattern[i] == '*') return true;
    if (i >= key.size() || (pattern[i] == '#' ? key[i] < '0' || key[i] > '9' : key[i] != pattern[i])) return false;
  }
  return i == key.size();
}
inline bool closed(std::string_view key) {
  const auto hit = [&](std::string_view p) { return matches(key, p); };
  return std::any_of(std::begin(kBaked), std::end(kBaked), hit) || std::any_of(std::begin(kBlades), std::end(kBlades), hit);
}
// By manifest index, worked out once on the main thread (Rows builds it first), so any thread may ask.
inline bool closed(std::size_t manifest_index) {
  static const std::vector<char> table = [] {
    std::vector<char> out;
    for (std::size_t i = 0; i < horde::manifest_size(); ++i) out.push_back(horde::manifest_param(i).reserved || closed(std::string_view(horde::manifest_param(i).key)));
    return out;
  }();
  return manifest_index >= table.size() || table[manifest_index];
}
inline bool closed(const horde::ParamInfo& p) { return p.reserved || closed(std::string_view(p.key)); }

// What a sound that names no value for a row starts it at, where that isn't the engine's default: `v`, or -1. Every
// oscillator starts as Init's: a saw (the engine starts on a sine), its members spread evenly (the engine: JP-8000).
inline constexpr std::string_view kStartTable = "Sine to saw";   // its last frame is the saw
inline double start_v(const horde::ParamInfo& p) {
  const std::string_view key = p.key;
  if (matches(key, "osc#.distribution")) return 0;
  if (matches(key, "osc#.tablePos")) return 1;
  if (matches(key, "osc#.table"))
    for (int i = 1; i <= tables::count(); ++i)
      if (kStartTable == tables::text(i)) return double(i) / double(p.steps - 1);
  return -1;
}

// How many values of a stepped row a player has: the engine gives a filter's type room for types to come.
inline int choices(const horde::ParamInfo& p) { return matches(p.key, "filter#.type") ? std::min(6, int(p.steps)) : int(p.steps); }

}  // namespace preview::scope
