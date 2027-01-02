#pragma once
// The trip guard (ADR-439: safe on the ears). A runaway in the engine or in a hosted module can put many times full
// scale on the output, and full scale is already the loudest a speaker gets. So past +6 dBFS for more than a few
// samples, on one sample past +18 dBFS, or after repeated non-finite ones, the output fades to silence and STAYS silent
// until someone clears it. It latches and is reported (the caller logs and shows it); nothing below the limit is touched,
// bit for bit.
//
// The plug-in runs two (preview_plugin.cpp, guard_output). This one judges what leaves it, after the master limiter: on,
// the limiter holds the level itself (SPEC-ENGINE OU-1), so a gain turned up is never a mute; off, or missing, this is what
// protects the ears. The other, with both limits at kRunaway, judges what goes INTO the limiter.
//
// Audio thread only, no allocation, no clock but the samples it is given, so the block size never changes what it does.
// Host-free: trip_guard_test.cpp is its test.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace preview {

class TripGuard {
 public:
  static constexpr float kLevel = 1.99526231f;   // +6 dBFS
  // "More than a few samples": the fifth over the limit trips. One stray sample is a tick, not a danger. Counted, not
  // consecutive, because a loud high note is over only at each crest; the count drops by one for each kForgetOver of
  // quiet. Dropping it to nothing at once would let four samples through every 10 ms for ever.
  static constexpr int kFew = 4;
  // Past this one sample trips: no patch gets there, and what follows the plug-in (a fader, a reverb) takes it unclipped.
  static constexpr float kDanger = 7.94328235f;   // +18 dBFS
  // Into the limiter: +60 dBFS, one sample. Every effect's gain stops at +24 dB, so no one knob gets a sound there, nor any
  // two; what does is running away, and is muted although the limiter would still hold it.
  static constexpr float kRunaway = 1000;
  static constexpr double kForgetOver = 0.010, kForgetBad = 1.0, kFade = 0.003;   // seconds
  enum class Why : std::uint8_t { Level, NonFinite };
  struct Result {
    std::uint32_t bad = 0;      // non-finite samples zeroed, both channels
    bool tripped = false;       // this call tripped it
    std::uint32_t at = 0;       // the frame it tripped on
  };

  explicit TripGuard(float level = kLevel, float danger = kDanger) : level_(level), danger_(danger) {}
  float level() const { return level_; }

  void prepare(double rate) {   // a trip outlives a new sample rate: only clear() ends one
    forget_over_ = std::max<std::uint64_t>(1, std::uint64_t(kForgetOver * rate));
    forget_bad_ = std::uint64_t(kForgetBad * rate);
    fade_ = std::max(1, int(kFade * rate));
    left_ = std::min(left_, fade_);
  }
  bool tripped() const { return tripped_; }
  Why why() const { return why_; }
  float peak() const { return peak_; }   // the highest sample of the run that tripped it
  void clear() {
    tripped_ = false;
    over_ = bad_ = left_ = 0;
    peak_ = 0;
  }
  // For a block known to be zeros: time passes, nothing is read.
  void skip(std::uint32_t n) {
    clock_ += n;
    left_ = int(std::max<std::int64_t>(0, std::int64_t(left_) - n));
  }
  Result process(float* l, float* r, std::uint32_t n) {
    Result out;
    for (std::uint32_t i = 0; i < n; ++i, ++clock_) {
      bool bad = false;
      if (!std::isfinite(l[i])) l[i] = 0, ++out.bad, bad = true;
      if (!std::isfinite(r[i])) r[i] = 0, ++out.bad, bad = true;
      if (!tripped_) {
        const float a = std::max(std::fabs(l[i]), std::fabs(r[i]));
        if (a > level_) {
          over_ -= int(std::min(std::uint64_t(over_), (clock_ - last_over_) / forget_over_));
          if (over_ == 0) peak_ = 0;
          last_over_ = clock_;
          peak_ = std::max(peak_, a);
          if (++over_ > kFew || a > danger_) trip(Why::Level, i, out);
        }
        if (bad && !tripped_) {
          if (clock_ - last_bad_ > forget_bad_) bad_ = 0;
          last_bad_ = clock_;
          if (++bad_ > kFew) trip(Why::NonFinite, i, out);
        }
        if (!tripped_) continue;
      }
      // Held to the limit while it fades: a runaway still growing would outrun a 3 ms fade. Already tripped, so reported.
      const float g = float(left_) / float(fade_);
      l[i] = std::clamp(l[i], -level_, level_) * g;
      r[i] = std::clamp(r[i], -level_, level_) * g;
      if (left_ > 0) --left_;
    }
    return out;
  }

 private:
  void trip(Why why, std::uint32_t i, Result& out) {
    tripped_ = true;
    why_ = why;
    left_ = fade_;
    out.tripped = true;
    out.at = i;
  }
  float level_, danger_;
  std::uint64_t clock_ = 0, last_over_ = 0, last_bad_ = 0, forget_over_ = 441, forget_bad_ = 44100;
  int over_ = 0, bad_ = 0, left_ = 0, fade_ = 132;
  float peak_ = 0;
  bool tripped_ = false;
  Why why_ = Why::Level;
};

}  // namespace preview
