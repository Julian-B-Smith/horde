// The test patches, measured through the built plug-in (test_bank.json): what short_probe's four notes don't show. Run by
// hand beside tools/short_check.py after a change to a patch; built on demand (preview-test-patch-probe).
//   test_patch_probe <clap> <wav dir> <how many>
// For each patch: an eight-note chord at velocity 100 stays under -6 dBFS; it falls to silence after its release; an
// oscillator's table position, held by hand at the start, the middle and the end, moves the spectrum; the patch's own movement
// changes it within one note; and a state saved after the table and its position were moved plays the same samples and
// reads the same values in a new instance; and changing preset under a held note makes no click. Writes <name>.wav: the chord, held four seconds, and its tail.
#define main short_probe_main
#include "short_probe.cpp"
#undef main

#include <array>
#include <complex>

namespace {
// Power in half-octave bands from 40 Hz, of 8192 samples from `from`, both channels.
std::array<double, 18> bands(const Audio& a, std::size_t from) {
  constexpr std::size_t n = 8192;
  std::array<double, 18> out{};
  for (const auto* x : {&a.l, &a.r}) {
    std::vector<std::complex<double>> s(n);
    for (std::size_t i = 0; i < n; ++i) s[i] = double((*x)[from + i]) * (0.5 - 0.5 * std::cos(2 * M_PI * double(i) / n));
    for (std::size_t i = 1, j = 0; i < n; ++i) {
      std::size_t bit = n >> 1;
      for (; j & bit; bit >>= 1) j ^= bit;
      j ^= bit;
      if (i < j) std::swap(s[i], s[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1)
      for (std::size_t i = 0; i < n; i += len)
        for (std::size_t k = 0; k < len / 2; ++k) {
          const auto w = std::polar(1.0, -2 * M_PI * double(k) / double(len)) * s[i + k + len / 2];
          s[i + k + len / 2] = s[i + k] - w;
          s[i + k] += w;
        }
    for (std::size_t k = 1; k < n / 2; ++k) {
      const double hz = double(k) * kRate / n;
      const int b = int(std::floor(2 * std::log2(hz / 40)));
      if (b >= 0 && b < 18) out[std::size_t(b)] += std::norm(s[k]);
    }
  }
  return out;
}
// How far apart two spectra are, whatever their levels: the dB difference a band, weighed by each band's share of the sound.
double apart(std::array<double, 18> a, std::array<double, 18> b) {
  double sa = 0, sb = 0, sum = 0;
  for (double x : a) sa += x;
  for (double x : b) sb += x;
  if (sa <= 0 || sb <= 0) return 0;
  for (std::size_t i = 0; i < 18; ++i) {
    const double x = a[i] / sa, y = b[i] / sb;
    sum += 0.5 * (x + y) * std::fabs(10 * std::log10((x + 1e-6) / (y + 1e-6)));
  }
  return sum;
}
double rms(const Audio& a, double from, double to) {
  double s = 0;
  const auto i0 = std::size_t(from * kRate), i1 = std::min(a.l.size(), std::size_t(to * kRate));
  for (std::size_t i = i0; i < i1; ++i) s += double(a.l[i]) * a.l[i] + double(a.r[i]) * a.r[i];
  return std::sqrt(s / double(2 * (i1 - i0)));
}
void set(Host& h, clap_id id, double v) {
  Events e;
  e.param(id, v);
  std::vector<float> l(64), r(64);
  h.process(e, l.data(), r.data(), 64);
}
// How much sharper the sharpest bend of the wave is around a change than in the 100 ms before it: near 0 dB for a fade, and
// up to 70 for a smooth wave cut dead. The second difference, because a step in it is what a click is.
double sharper(const std::vector<float>& x, std::size_t change) {
  const auto bend = [&](std::size_t from, std::size_t to) {
    double most = 0;
    for (std::size_t i = from; i < to; ++i) most = std::max(most, std::fabs(double(x[i - 1]) - 2.0 * x[i] + x[i + 1]));
    return most;
  };
  return db(bend(change - 2, change + std::size_t(0.02 * kRate)) / bend(change - std::size_t(0.1 * kRate), change - 2));
}
double get(Host& h, clap_id id) {
  double v = -1;
  h.params->get_value(h.plugin, id, &v);
  return v;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc != 4 || !open_factory(argv[1])) { std::fprintf(stderr, "usage: test_patch_probe <clap> <wav dir> <how many>\n"); return 2; }
  audio_thread = pthread_self();
  for (int i = 0; i < std::atoi(argv[3]); ++i) {
    Patch p;
    { Host h; p = patch_of(h, std::to_string(i)); }
    const Phrase chord{{48, 52, 55, 59, 60, 64, 67, 72}, 4, 10};
    Audio a;
    {
      Host h;
      if (!put(h, p)) { say("load", false, p.name, ""); continue; }
      h.activate();
      constexpr double kVel100 = 100.0 / 127;
      // play()'s own notes are at 0.85; this chord is the brief's, at velocity 100.
      a.l.resize(std::size_t((chord.hold + chord.tail) * kRate));
      a.r = a.l;
      for (std::uint32_t at = 0; at < a.l.size(); at += kBlock) {
        const std::uint32_t n = std::min<std::uint32_t>(kBlock, std::uint32_t(a.l.size()) - at), off = std::uint32_t(chord.hold * kRate);
        Events e;
        if (at == 0) for (int k : chord.keys) e.note(true, 0, k, kVel100);
        if (off >= at && off < at + n) for (int k : chord.keys) e.note(false, off - at, k);
        h.process(e, &a.l[at], &a.r[at], n);
      }
      a.trip = h.bridge->trip(h.plugin);
      a.nonfinite = h.bridge->nonfinite(h.plugin);
    }
    std::size_t last = 0;
    for (std::size_t k = 0; k < a.l.size(); ++k) if (std::max(std::fabs(a.l[k]), std::fabs(a.r[k])) > 1e-4) last = k;
    const double pk = db(peak_of(a)), held = db(rms(a, 0.1, 1)), end = db(rms(a, chord.hold + chord.tail - 0.5, 99)), quiet = double(last) / kRate - chord.hold;
    say("chord", pk <= -6 && held > -45 && a.trip.empty() && a.nonfinite == 0, p.name, fmt("eight notes, velocity 100: peak %.1f dBFS, first second %.1f dB RMS, %llu not finite", pk, held, (unsigned long long)a.nonfinite) + (a.trip.empty() ? "" : ", MUTED: " + a.trip));
    say("release", end < -90, p.name, fmt("under -80 dBFS %.2f s after release; the last half second %.0f dB", quiet, end));
    if (!write_wav(std::string(argv[2]) + "/" + p.name + ".wav", a)) say("wav", false, p.name, "not written");

    for (int o = 1; o <= 3; ++o) {
      const std::string osc = "osc" + std::to_string(o);
      Audio at[3];   // the middle too: a table may come round to where it began, as Moving comb does
      double table = 0;
      bool pad = false;
      for (int end_ = 0; end_ < 3; ++end_) {
        Host h;
        put(h, p);
        h.activate();
        const clap_id id = h.id((osc + ".tablePos").c_str());
        table = get(h, h.id((osc + ".table").c_str()));
        if (get(h, h.id((osc + ".on").c_str())) < 0.5 || table < 0.5) { table = 0; break; }
        set(h, id, 0.5 * end_);
        pad = pad || get(h, id) != 0.5 * end_;
        if (pad) set(h, h.id("morph.x"), 0.5 * end_);   // the morph owns the row, and refuses the host's own move of it: the pad is what moves the table
        at[end_] = play(h, {{48}, 0.8, 0.1}, kBlock);
      }
      if (table < 0.5) continue;
      char text[64] = "?";
      { Host h; h.params->value_to_text(h.plugin, h.id((osc + ".table").c_str()), table, text, sizeof text); }
      double most = 0;
      for (std::size_t from : {std::size_t(0), std::size_t(2000), std::size_t(12000), std::size_t(22000)}) most = std::max({most, apart(bands(at[0], from), bands(at[1], from)), apart(bands(at[0], from), bands(at[2], from))});
      say("position", most > 1.5, p.name, osc + ", " + text + (pad ? ", by the pad" : "") + fmt(": up to %.1f dB from its start", most));
    }
    {
      Host h;
      put(h, p);
      h.activate();
      const Audio one = play(h, {{48}, 4, 0.1}, kBlock);
      double most = 0;
      for (int k = 1; k < 18; ++k) most = std::max(most, apart(bands(one, 1000), bands(one, std::size_t(1000 + k * 8192))));
      say("moves", most > 1, p.name, fmt("within one held note, up to %.1f dB from its start", most));
    }
    {
      Host h, g;
      put(h, p);
      h.activate();
      const clap_id t = h.id("osc1.table"), pos = h.id("osc1.tablePos");
      set(h, t, double(1 + (int(get(h, t)) + 2) % 9));
      set(h, pos, 0.3719);
      const std::string saved = h.save();
      h.deactivate();
      Host again;
      const bool ok = g.load(saved) && again.load(saved);
      g.activate();
      again.activate();
      const Audio x = play(g, kChord, kBlock), y = play(again, kChord, kBlock);
      h.activate();   // the edited instance itself, from its own fresh start
      const Audio z = play(h, kChord, kBlock);
      const bool values = get(g, t) == get(h, t) && get(g, pos) == get(h, pos) && g.save() == saved;
      say("state", ok && values && same(x, y) && same(x, z) && peak_of(x) > 0, p.name,
          fmt("table %.0f, position %.4f back, %zu bytes the same; the samples %s, %s the edited instance's", get(g, t), get(g, pos), saved.size(), same(x, y) ? "the same twice" : "DIFFER between two loads", same(x, z) ? "and the same as" : "DIFFER from"));
    }
    {
      // Every other test patch after this one, each at another point of the wave, and its own saved state loaded again, whose
      // FX ring on through the swap.
      double worst = -999;
      std::string bad;
      for (int to = 0; to < std::atoi(argv[3]); ++to) {
        Host h;
        put(h, p);
        h.activate();
        const std::uint32_t change = std::uint32_t(0.5 * kRate) + std::uint32_t(97 * to);
        std::vector<float> l(change + 8192), r(l.size());
        for (std::uint32_t at = 0; at < l.size();) {
          // The change is asked for in the block before `change`, whose end builds it, so the swap is the next block's first sample.
          const std::uint32_t edge = at < change - 64 ? change - 64 : at < change ? change : std::uint32_t(l.size());
          const std::uint32_t n = std::min(64u, edge - at);
          Events e;
          if (at == 0) e.note(true, 0, 45);
          if (at == change - 64 && to == i) h.load(h.save());
          else if (at == change - 64) e.param(h.id("Preset"), to);
          h.process(e, &l[at], &r[at], n);
          at += n;
        }
        const double most = std::max(sharper(l, change), sharper(r, change));
        if (most > worst) worst = most, bad = std::to_string(to);
      }
      say("change", worst < 6, p.name, fmt("to another preset, or a saved state, under a held note: at worst %.1f dB sharper than the note itself (to preset ", worst) + bad + ")");
    }
  }
  return failures ? 1 : 0;
}
