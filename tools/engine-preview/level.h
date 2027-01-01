#pragma once
// Loudness as the bank is levelled by it: the chord 60 64 67 71 at velocity 0.85 held 3 s, read as BS.1770 reads it. The
// test patches are levelled by it when they are built (gen_tests), the demos by hand from what demo_render prints. Not
// real-time. The modulation is left out: it is the plug-in's, and this plays the engine alone.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "horde_engine.h"
#include "manifest/manifest.h"

namespace preview::level {

// The median of the 83 presets that left with the blades, so what was made beside them keeps its level.
inline constexpr double kBankLufs = -18.10;
inline constexpr double kRate = 44100, kHold = 3;

// BS.1770-4's K-weighting at 44.1 kHz (the filters' analog prototypes, bilinear), ungated: the mean of 400 ms blocks
// hopping 100 ms over [0, seconds).
inline double lufs(const std::vector<float>& l, const std::vector<float>& r, double seconds) {
  const double pi = 3.14159265358979323846;
  double K = std::tan(pi * 1681.974450955533 / kRate), Q = 0.7071752369554196;
  const double Vh = std::pow(10.0, 3.999843853973347 / 20), Vb = std::pow(Vh, 0.4996667741545416);
  double a0 = 1 + K / Q + K * K;
  const double pb[3] = {(Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0};
  const double pa[3] = {1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0};
  K = std::tan(pi * 38.13547087602444 / kRate), Q = 0.5003270373238773;
  a0 = 1 + K / Q + K * K;
  const double rb[3] = {1, -2, 1};
  const double ra[3] = {1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0};
  const std::size_t n = std::min(l.size(), std::size_t(seconds * kRate));
  std::vector<double> sq(n, 0.0);
  for (const auto* ch : {&l, &r}) {
    double s1[2] = {0, 0}, s2[2] = {0, 0};
    for (std::size_t i = 0; i < n; ++i) {
      const double in = (*ch)[i];
      const double y1 = pb[0] * in + s1[0];
      s1[0] = pb[1] * in - pa[1] * y1 + s1[1];
      s1[1] = pb[2] * in - pa[2] * y1;
      const double y2 = rb[0] * y1 + s2[0];
      s2[0] = rb[1] * y1 - ra[1] * y2 + s2[1];
      s2[1] = rb[2] * y1 - ra[2] * y2;
      sq[i] += y2 * y2;
    }
  }
  const std::size_t win = std::size_t(0.4 * kRate), hop = std::size_t(0.1 * kRate);
  double sum = 0;
  int blocks = 0;
  for (std::size_t s = 0; s + win <= n; s += hop, ++blocks) {
    double m = 0;
    for (std::size_t i = s; i < s + win; ++i) m += sq[i];
    sum += m / double(win);
  }
  return blocks ? -0.691 + 10 * std::log10(sum / blocks) : -999;
}

struct Levelled { double out_level_db = 0, lufs = 0; bool clamped = false, peak = false; };   // peak: its peak stopped it short

// `state`'s out.level moved to kBankLufs, then down until the chord peaks under full scale, then by `trim` dB.
inline bool to_bank(std::string& state, double trim, Levelled& out) {
  const horde::ParamInfo* row = horde::find_param("out.level");
  const auto chord = [&](double db, bool set, double& loudness, double& peak) {
    auto e = horde::make_engine();
    if (!e || !e->prepare(kRate, 512) || !e->load_state(state).ok) return false;
    horde::Event level;
    level.type = horde::EventType::Param;
    level.param_id = row->id;
    level.value = horde::v_of_value(*row, db);
    if (set) e->flush(&level, 1);
    out.out_level_db = horde::value_in_unit(*row, e->param_v(row->id));
    state = e->save_state();
    horde::Event on[4];
    for (int k = 0; k < 4; ++k) {
      on[k].type = horde::EventType::NoteOn;
      on[k].note_id = k + 1;
      on[k].key = std::int16_t(std::vector<int>{60, 64, 67, 71}[std::size_t(k)]);
      on[k].value = 0.85;
    }
    const std::size_t frames = std::size_t(kHold * kRate);
    std::vector<float> l(frames), r(frames);
    for (std::size_t at = 0; at < frames; at += 512) e->process(on, at == 0 ? 4 : 0, nullptr, 0, l.data() + at, r.data() + at, int(std::min<std::size_t>(512, frames - at)));
    loudness = lufs(l, r, kHold), peak = 0;
    for (std::size_t i = 0; i < frames; ++i) peak = std::max({peak, std::fabs(double(l[i])), std::fabs(double(r[i]))});
    return true;
  };
  double loud = 0, peak = 0;
  if (!chord(0, false, loud, peak) || !(loud > -100)) return false;
  const double wanted = out.out_level_db + kBankLufs - loud, moved = std::clamp(wanted, double(row->lo), double(row->hi));
  out.clamped = moved != wanted;
  if (!chord(moved, true, out.lufs, peak)) return false;
  out.peak = peak >= 1;
  const double db = moved - (out.peak ? 20 * std::log10(peak) + 0.1 : 0) + trim;
  return db == moved || chord(db, true, out.lufs, peak);
}

}  // namespace preview::level
