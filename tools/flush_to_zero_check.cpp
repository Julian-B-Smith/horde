/*
 * flush_to_zero_check: the switch in shared/flush_to_zero.h does what it says (ROADMAP B761, ADR-211 item 1, ADR-213).
 *
 * WIRED: ./verify full
 *
 * Standalone: it includes that header and no engine. It carries over what the FZ, ROUND and WORD controls in
 * tools/h2_engine_stream.h judge about the SWITCH, so those can leave with the h2 engine. (What they judge about the
 * h2 engine's own replays, that each ran inside the switch, stays theirs.)
 *
 * The switch is entered from eight hosts: each of the four rounding modes, with flush-to-zero off and on. Rows:
 *   CONTROL  must-fail: the same measurements with NO switch. This thread as it started must read "not flushed", and
 *            with <cfenv> alone each other mode must read "not nearest". Without this row a reading that is always
 *            "flushed, nearest" would pass everything below.
 *   FLUSH    inside the switch a subnormal result and a subnormal input are both zero; forced off inside it, neither
 *            is; on again after that; and the host's own state afterwards.
 *   ROUND    inside, arithmetic rounds to nearest, ties to even; the switch reports the mode its caller had (nearest,
 *            for a nested scope); arithmetic and <cfenv> both read the host's mode afterwards.
 *   WORD     the bits that move are the ones the header declares. Inside, the control word is the host's with the flush
 *            bits set and the rounding field cleared, and no other bit differs, also from a host whose other fields are
 *            flipped, and on x86-64 from one with an exception mask cleared. Afterwards the word is the host's, bit for
 *            bit, on return and on a throw.
 *   WALL     arithmetic written straight in the caller's lambda runs inside the switch. The same product is taken just
 *            outside it, so a switch the compiler may inline hands the lambda the outside answer (a subnormal).
 *   TAIL     a decaying tail gives the same bits from all eight hosts, with no subnormal in it. Its controls: with no
 *            switch it holds subnormals, and each other rounding mode gives other bits.
 * Arithmetic is judged here by this file's own measure() and the host's mode is set with <cfenv>, so the header's
 * read-back (flushToZeroState) and its rounding constant are judged too. Its flush constant is judged by effect alone:
 * one bit too many in it would show only if that bit is another field's.
 *
 * NOT PROVEN: Rosetta 2 ignores a cleared exception mask, so there the mask host is the same as the others (its line
 * says so); a real x86-64 CPU judges it. arm64 under Microsoft's compiler, ARM64EC and 32-bit x86 do not compile (the header's #error, on
 * purpose). Exit 0 GREEN, 1 RED. No clock, no randomness.
 */
#include "../shared/flush_to_zero.h"

#include <cfenv>
#include <cstdint>
#include <cstdio>
#include <cstring>

#if defined(_MSC_VER) && !defined(__clang__)
#define NOINLINE __declspec(noinline)
#else
#define NOINLINE __attribute__((noinline))
#endif

namespace {
using horde2::FlushToZeroState;
using horde2::fpControlWord;
using horde2::Rounding;
using horde2::underFlushToZero;
using horde2::flush_tools_only::withoutFlushToZero;

constexpr int kModes = 4;
const int kFe[kModes] = {FE_TONEAREST, FE_TOWARDZERO, FE_UPWARD, FE_DOWNWARD};
const Rounding kWant[kModes] = {Rounding::nearest, Rounding::towardZero, Rounding::upward, Rounding::downward};
const char* const kName[kModes] = {"to nearest", "toward zero", "upward", "downward"};

uint64_t bitsOf(double v) {
  uint64_t b;
  std::memcpy(&b, &v, sizeof b);
  return b;
}

// What arithmetic does right now on this thread.
struct Seen {
  bool resultZero = false, inputZero = false;   // a subnormal result, a subnormal input
  int rounding = -1;                            // one of <cfenv>'s four, or -1 for none of them
  bool tiesEven = false;
  bool flushed() const { return resultZero && inputZero; }
  bool kept() const { return !resultZero && !inputZero; }
  bool nearest() const { return rounding == FE_TONEAREST && tiesEven; }
  bool same(const Seen& o) const {
    return resultZero == o.resultZero && inputZero == o.inputZero && rounding == o.rounding && tiesEven == o.tiesEven;
  }
};

// Never inlined and every operand volatile: the arithmetic must run where this is called, and must not be folded at
// compile time. Products are judged by their BITS, because with the mode on a compare reads a subnormal as zero.
NOINLINE Seen measure() {
  volatile double minNormal = 2.2250738585072014e-308, half = 0.5;
  volatile double subnormal = 5.5626846462680035e-309, big = 1e300;
  volatile double one = 1.0, minusOne = -1.0, next = 0x1.0000000000001p+0;
  volatile double quarterUlp = 0x1p-54, halfUlp = 0x1p-53, threeQuarterUlp = 0x1.8p-53;   // of 1.0
  Seen s;
  s.resultZero = (bitsOf(minNormal * half) << 1) == 0;
  s.inputZero = (bitsOf(subnormal * big) << 1) == 0;
  const bool up = one + quarterUlp != 1.0, down = minusOne - quarterUlp != -1.0, far = one + threeQuarterUlp != 1.0;
  s.rounding = up && down ? -1 : up ? FE_UPWARD : down ? FE_DOWNWARD : far ? FE_TONEAREST : FE_TOWARDZERO;
  s.tiesEven = one + halfUlp == 1.0 && next + halfUlp == 0x1.0000000000002p+0;
  return s;
}

// A tail that decays through the subnormal range: a digest of its samples and of their running sum.
struct Tail {
  uint64_t digest = 14695981039346656037ull;
  int subnormals = 0;
};
NOINLINE Tail tail() {
  volatile double start = 1.0, decay = 0.7, gain = 1.0 / 3.0;
  double y = start, sum = 0;
  const double d = decay, g = gain;
  Tail t;
  for (int i = 0; i < 2400; i++) {   // 0.7^n leaves the normal range near n = 1986
    y *= d;
    sum += y * g;
    const uint64_t b = bitsOf(y);
    if ((b & 0x7ff0000000000000ull) == 0 && (b << 1) != 0) t.subnormals++;
    t.digest = (t.digest ^ b) * 1099511628211ull;
    t.digest = (t.digest ^ bitsOf(sum)) * 1099511628211ull;
  }
  return t;
}

// The control word around the switch and in it. Read with no arithmetic in between: on x86-64 it also holds the
// sticky exception flags, which arithmetic moves.
struct Words {
  uint64_t before = 0, inside = 0, forcedOff = 0, after = 0;
  bool ok() const {
    using namespace horde2::flush_tools_only;
    return inside == ((before | kFlushBits) & ~kRoundingField) && forcedOff == (before & ~kFlushBits & ~kRoundingField) && after == before;
  }
};
Words wordsAroundSwitch() {
  Words w;
  w.before = fpControlWord();
  underFlushToZero([&] {
    w.inside = fpControlWord();
    withoutFlushToZero([&] { w.forcedOff = fpControlWord(); });
  });
  w.after = fpControlWord();
  return w;
}

// x86-64's six exception masks. They arrive set, and the header's flipped host leaves them alone, so without a host
// that clears them a switch that SET one would pass. arm64's trap enables are in the flipped host already.
#if defined(__x86_64__) || defined(_M_X64)
constexpr uint64_t kMasks = 0x1f80;
#else
constexpr uint64_t kMasks = 0;
#endif

// The WALL row. Operands are read once from volatiles, then are plain: the compiler may reuse the outside product
// inside the lambda unless the call between them is one it can't see through.
NOINLINE bool wallHolds() {
  volatile double minNormal = 2.2250738585072014e-308, half = 0.5;
  const double a = minNormal, b = half;
  uint64_t inside = 1;
  bool outsideKept = false;
  withoutFlushToZero([&] {
    const double outside = a * b;
    outsideKept = (bitsOf(outside) << 1) != 0;
    underFlushToZero([&] { inside = bitsOf(a * b); });
  });
  return outsideKept && (inside << 1) == 0;
}

struct Host {
  int mode = 0;
  bool flushOn = false, set = false, threw = false;
  Seen before, inside, forcedOff, again, after;
  FlushToZeroState readBefore, readInside, readForcedOff;
  Rounding reported = Rounding::nearest, nested = Rounding::downward;
  int feAfter = -1;
  Words words, flippedWords, unmaskedWords;
  uint64_t unflipped = 0, throwBefore = 0, throwAfter = 1;
  Tail bare, switched;

  bool flushOk() const {
    return (flushOn ? before.flushed() && readBefore.on() : before.kept() && readBefore.off()) && inside.flushed() && readInside.on() &&
           forcedOff.kept() && readForcedOff.off() && again.flushed() && after.same(before);
  }
  bool roundOk() const {
    return set && before.rounding == kFe[mode] && readBefore.roundingField == kWant[mode] && readBefore.nearest() == (mode == 0) &&
           inside.nearest() && readInside.nearest() && forcedOff.nearest() && again.nearest() && reported == kWant[mode] &&
           nested == Rounding::nearest && after.rounding == kFe[mode] && feAfter == kFe[mode];
  }
  bool wordOk() const {
    const uint64_t moved = flippedWords.before ^ unflipped, owned = horde2::flush_tools_only::kFlushBits | horde2::flush_tools_only::kRoundingField;
    return words.ok() && flippedWords.ok() && unmaskedWords.ok() && moved != 0 && (moved & owned) == 0 && threw && throwAfter == throwBefore;
  }
};

Host visit(int mode, bool flushOn) {
  Host h;
  h.mode = mode;
  h.flushOn = flushOn;
  auto host = [&] {
    h.set = std::fesetround(kFe[mode]) == 0;
    h.before = measure();
    h.readBefore = horde2::flushToZeroState();
    h.words = wordsAroundSwitch();
    h.reported = underFlushToZero([&] {
      h.inside = measure();
      h.readInside = horde2::flushToZeroState();
      withoutFlushToZero([&] { h.forcedOff = measure(); h.readForcedOff = horde2::flushToZeroState(); });
      h.nested = underFlushToZero([] {});
      h.again = measure();
      h.switched = tail();
    });
    h.after = measure();
    h.feAfter = std::fegetround();
    h.bare = tail();
    // Words only in here: on arm64 the flipped fields include the trap enables, and arithmetic would stop the process.
    h.unflipped = fpControlWord();
    horde2::flush_tools_only::asHostWithOtherFieldsFlipped([&] { h.flippedWords = wordsAroundSwitch(); });
    const uint64_t masked = fpControlWord();
    horde2::flush_detail::setWord(masked & ~kMasks);   // words only here too, for the same reason
    h.unmaskedWords = wordsAroundSwitch();
    horde2::flush_detail::setWord(masked);
    h.throwBefore = fpControlWord();
    try {
      underFlushToZero([] { throw 0; });
    } catch (int) {
      h.threw = true;
    }
    h.throwAfter = fpControlWord();
  };
  const int came = std::fegetround();
  if (flushOn) underFlushToZero(host);
  else withoutFlushToZero(host);
  std::fesetround(came);   // on x86 fesetround also writes the x87 word, which the switch does not restore
  return h;
}

int gRed = 0;
void row(bool ok, const char* name, const char* what) {
  std::printf("%s  %-7s  %s\n", ok ? "PASS" : "FAIL", name, what);
  if (!ok) gRed++;
}
unsigned long long ull(uint64_t v) { return static_cast<unsigned long long>(v); }
}  // namespace

int main() {
  // CONTROL, and the rounding bits <cfenv> moves: nothing in this block uses the switch.
  const Seen bare = measure();
  bool othersSeen = true;
  uint64_t word[kModes], roundingMoved = 0;
  const int came = std::fegetround();
  for (int i = 0; i < kModes; i++) {
    othersSeen = std::fesetround(kFe[i]) == 0 && othersSeen;
    word[i] = fpControlWord();
    const Seen s = measure();
    othersSeen = othersSeen && s.rounding == kFe[i] && s.nearest() == (i == 0);
    roundingMoved |= word[i] ^ word[0];
  }
  std::fesetround(came);
  row(bare.kept() && bare.nearest() && othersSeen, "CONTROL", "with no switch: not flushed, and the three other rounding modes read as not nearest");

  bool flush = true, round = true, words = true, tails = true;
  uint64_t flushMoved = 0;
  Host first;
  for (int k = 0; k < 2 * kModes; k++) {
    const Host h = visit(k % kModes, k >= kModes);
    if (k == 0) first = h;
    flushMoved |= h.words.inside ^ h.words.forcedOff;
    const bool bareOk = h.flushOn ? h.bare.subnormals == 0 : h.bare.subnormals > 0 && (k == 0 || h.bare.digest != first.bare.digest);
    const bool tailOk = h.switched.subnormals == 0 && h.switched.digest == first.switched.digest && bareOk;
    std::printf("      host %-11s flush %-3s  flush %d round %d word %d tail %d  (word 0x%llx, inside 0x%llx, after 0x%llx; subnormals in the tail: %d bare, %d switched)\n",
                kName[h.mode], h.flushOn ? "on" : "off", h.flushOk(), h.roundOk(), h.wordOk(), tailOk, ull(h.words.before), ull(h.words.inside),
                ull(h.words.after), h.bare.subnormals, h.switched.subnormals);
    flush = flush && h.flushOk();
    round = round && h.roundOk();
    words = words && h.wordOk();
    tails = tails && tailOk;
  }
  words = words && flushMoved == horde2::flush_tools_only::kFlushBits && roundingMoved == horde2::flush_tools_only::kRoundingField;
  row(flush, "FLUSH", "subnormal results and inputs are zero inside the switch, and only there");
  row(round, "ROUND", "to nearest, ties to even, inside the switch; the caller's mode reported, and back afterwards");
  std::printf("      bits moved: flush 0x%llx, rounding 0x%llx; exception masks the unmasked host really cleared: 0x%llx of 0x%llx\n",
              ull(flushMoved), ull(roundingMoved), ull(kMasks & ~first.unmaskedWords.before), ull(kMasks));
  row(words, "WORD", "the switch writes its two declared fields and no other; the caller's word is back on return and on a throw");
  row(wallHolds(), "WALL", "arithmetic written in the caller's lambda runs inside the switch, not before it");
  row(tails, "TAIL", "a decaying tail has the same bits from every host inside the switch, and not without it");
  std::printf("flush_to_zero_check: %s (%d row(s) failed; 8 hosts: 4 rounding modes, flush-to-zero off and on)\n", gRed ? "RED" : "GREEN", gRed);
  return gRed ? 1 : 0;
}
