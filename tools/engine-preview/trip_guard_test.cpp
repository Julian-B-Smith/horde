// The trip guard's test, host-free (trip_guard.h). No engine, no plug-in, so ./verify fast runs it everywhere through
// tools/trip_guard_check.py, which also builds it against broken copies of the header and needs each to read red.
//   trip_guard_test      exit 0 green
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

#include "trip_guard.h"

using preview::TripGuard;

namespace {
constexpr double kRate = 48000, kTwoPi = 6.283185307179586;
int failures = 0;
void check(bool ok, const char* what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) ++failures;
}
struct Take { std::vector<float> l, r; };
Take tone(double seconds, double hz, double peak) {
  Take t;
  for (int i = 0; i < int(seconds * kRate); ++i) {
    t.l.push_back(float(peak * std::sin(kTwoPi * hz * i / kRate)));
    t.r.push_back(float(peak * std::sin(kTwoPi * hz * i / kRate + 1)));
  }
  return t;
}
struct Ran { Take out; long tripped_at = -1; int trips = 0; std::uint64_t bad = 0; float peak = 0; TripGuard::Why why{}; bool on = false; };
Ran run(const Take& in, std::uint32_t block) {
  Ran o{in};
  TripGuard g;
  g.prepare(kRate);
  for (std::uint32_t at = 0, n = std::uint32_t(in.l.size()); at < n; at += block) {
    const auto r = g.process(&o.out.l[at], &o.out.r[at], std::min(block, n - at));
    o.bad += r.bad;
    if (r.tripped) ++o.trips, o.tripped_at = long(at + r.at);
  }
  o.on = g.tripped();
  o.peak = g.peak();
  o.why = g.why();
  return o;
}
bool same(const std::vector<float>& a, const std::vector<float>& b) { return a.size() == b.size() && !std::memcmp(a.data(), b.data(), a.size() * sizeof(float)); }
bool silent_from(const Take& t, std::size_t from) {
  for (std::size_t i = from; i < t.l.size(); ++i)
    if (t.l[i] != 0 || t.r[i] != 0) return false;
  return true;
}
}  // namespace

int main() {
  const std::uint32_t kBlocks[] = {1, 2, 3, 7, 16, 64, 127, 128, 441, 512, 1024};
  const std::size_t fade = std::size_t(TripGuard::kFade * kRate) + 1;
  const float nan = std::numeric_limits<float>::quiet_NaN();

  // Loud but legal: +3 dBFS held, and a peak exactly at the limit.
  Take legal = tone(1.0, 110, std::pow(10, 3 / 20.0));
  for (int i = 5000; i < 5400; ++i) legal.l[std::size_t(i)] = TripGuard::kLevel;
  for (int i = 20000; i < 20000 + TripGuard::kFew; ++i) legal.r[std::size_t(i)] = 7;        // a few samples over, no more
  for (int i = 30000; i < 40000; i += 500) legal.l[std::size_t(i)] = -3;                    // and single ones 10 ms apart
  bool untouched = true, quiet = true;
  for (auto b : kBlocks) {
    const Ran r = run(legal, b);
    untouched = untouched && same(r.out.l, legal.l) && same(r.out.r, legal.r);
    quiet = quiet && !r.on && r.trips == 0;
  }
  check(quiet, "a loud passage at +3 dBFS, a crest at the limit and a few stray samples over it never trip, at every block size");
  check(untouched, "and the output is bit-identical to the input");

  // Short spikes. One sample past +18 dBFS trips, and is itself held to the limit. A train of four over +6 dBFS every
  // 10.2 ms trips on its second group: a count that started again after each gap would never see it.
  const auto spikes = [&](float level, int few, int every) {
    Take t = tone(1.0, 220, 0.5);
    for (int i = 5000; i < int(t.l.size()); i += every)
      for (int k = 0; k < few && i + k < int(t.l.size()); ++k) t.l[std::size_t(i + k)] = level;
    return t;
  };
  bool lone_ok = true, train_ok = true;
  for (auto b : kBlocks) {
    const Ran a = run(spikes(-1000, 1, 40000), b), c = run(spikes(3, 4, 490), b);
    lone_ok = lone_ok && a.tripped_at == 5000 && a.trips == 1 && a.peak == 1000 && a.out.l[5000] == -TripGuard::kLevel;
    train_ok = train_ok && c.tripped_at > 5490 && c.tripped_at < 5494 && c.trips == 1;
  }
  check(lone_ok, "one sample at 1000 times full scale trips on that sample, which leaves at the limit, at every block size");
  check(train_ok, "four samples over the limit every 10.2 ms trip on the second group, at every block size");

  // The burst, in one channel only.
  Take burst = tone(1.0, 220, 0.5);
  for (int i = 12000; i < 30000; ++i) burst.r[std::size_t(i)] = float(20 * std::sin(kTwoPi * 3000 * i / kRate));
  const Ran one = run(burst, 1);
  bool all_same = true;
  for (auto b : kBlocks) {
    const Ran r = run(burst, b);
    all_same = all_same && same(r.out.l, one.out.l) && same(r.out.r, one.out.r) && r.tripped_at == one.tripped_at && r.trips == 1 && r.peak == one.peak;
  }
  check(one.on && one.why == TripGuard::Why::Level && one.tripped_at > 12000 && one.tripped_at < 12000 + 48, "a burst at 20 times full scale trips inside a millisecond");
  check(all_same, "the same samples come out at every block size, and it trips once");
  check(silent_from(one.out, std::size_t(one.tripped_at) + fade), "it is silent within the fade, and stays silent after the burst has gone");
  float loudest = 0, step = 0;
  for (std::size_t i = std::size_t(one.tripped_at); i < std::size_t(one.tripped_at) + fade; ++i) {
    loudest = std::max(loudest, std::fabs(one.out.r[i]));
    step = std::max(step, std::fabs(one.out.l[i] - one.out.l[i - 1]));
  }
  check(loudest <= TripGuard::kLevel, "nothing past the limit leaves during the fade");
  check(step < 0.03f, "the other channel fades, it isn't cut");
  check(one.peak > 10 && one.peak <= 20, "the peak that tripped it is kept for the report");
  check(std::equal(burst.l.begin(), burst.l.begin() + one.tripped_at, one.out.l.begin()), "everything before the trip is untouched");

  // Non-finite: one is zeroed and counted, repeated ones trip.
  Take single = tone(0.5, 220, 0.5);
  single.l[9000] = nan;
  const Ran lone = run(single, 128);
  check(!lone.on && lone.bad == 1 && lone.out.l[9000] == 0, "one NaN is zeroed and counted, and doesn't trip");
  Take nans = tone(0.5, 220, 0.5);
  for (int i = 0; i < 40; ++i) nans.r[std::size_t(2000 + 400 * i)] = i % 2 ? nan : std::numeric_limits<float>::infinity();
  bool nan_same = true;
  const Ran first = run(nans, 1);
  for (auto b : kBlocks) {
    const Ran r = run(nans, b);
    nan_same = nan_same && same(r.out.r, first.out.r) && r.tripped_at == first.tripped_at && r.bad == first.bad;
  }
  check(first.on && first.why == TripGuard::Why::NonFinite && first.tripped_at == 2000 + 400 * TripGuard::kFew && nan_same,
        "a non-finite sample every 8 ms trips on the fifth, at every block size");
  bool finite = true;
  for (float x : first.out.r) finite = finite && std::isfinite(x);
  check(finite, "and none reaches the host");

  // The latch: only clear() ends it, a new rate doesn't, and a skipped (silent) block counts as time.
  TripGuard g;
  g.prepare(kRate);
  float loud[64], other[64] = {};
  for (float& x : loud) x = 8;
  g.process(loud, other, 64);
  g.skip(48000);
  g.prepare(96000);
  float quiet_l[64], quiet_r[64];
  for (float& x : quiet_l) x = 0.25f;
  std::copy(quiet_l, quiet_l + 64, quiet_r);
  g.process(quiet_l, quiet_r, 64);
  check(g.tripped() && quiet_l[0] == 0 && quiet_l[63] == 0, "it stays muted through silence and a new sample rate");
  g.clear();
  for (float& x : quiet_l) x = 0.25f;
  g.process(quiet_l, quiet_r, 64);
  check(!g.tripped() && quiet_l[0] == 0.25f && quiet_l[63] == 0.25f, "cleared, the next sample is untouched");
  for (float& x : loud) x = 8;
  check(g.process(loud, other, 64).tripped, "and it trips again on the next burst");

  // The guard before the master limiter: a level the output's own mutes on passes untouched, and one sample past its limit mutes.
  TripGuard before(TripGuard::kRunaway, TripGuard::kRunaway);
  before.prepare(kRate);
  std::fill_n(loud, 64, 900.0f);
  std::fill_n(other, 64, 0.0f);
  const bool passed = !before.process(loud, other, 64).tripped && loud[0] == 900 && loud[63] == 900;
  loud[10] = 1001;
  const auto ran = before.process(loud, other, 64);
  check(passed && ran.tripped && ran.at == 10 && before.peak() == 1001, "the guard before the limiter passes +59 dBFS untouched, and one sample past +60 trips it");

  std::printf("trip_guard_test: %s (%d failed)\n", failures ? "RED" : "GREEN", failures);
  return failures ? 1 : 0;
}
