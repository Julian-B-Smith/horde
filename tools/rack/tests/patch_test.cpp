// patch_test: a slot that keeps its module's own whole patch (tools/rack/patch_host.h). Every check runs on a toy module
// defined here, so it holds in a build with no such module, and again on each one the registry hosts (Sluice, where the
// build was given its tree). Built and run by tools/rack_check.py with rack_test.
//   patch_test            the checks
//   patch_test --cpu      instructions a sample for three of each hosted module's patches (no check: a machine figure)
#include <libproc.h>
#include <sys/resource.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <tuple>
#include <vector>

#include "flush_to_zero.h"
#include "module.h"
#include "rack/chunk.h"
#include "rack/patch_host.h"
#include "rack/rack.h"
#include "rack/slot_table.h"

namespace {
thread_local bool counting = false;
thread_local long allocations = 0;
}  // namespace
void* operator new(std::size_t n) {
  if (counting) ++allocations;
  if (void* p = std::malloc(n ? n : 1)) return p;
  throw std::bad_alloc();
}
void* operator new(std::size_t n, std::align_val_t a) {
  if (counting) ++allocations;
  if (void* p = std::aligned_alloc(std::size_t(a), (n + std::size_t(a) - 1) / std::size_t(a) * std::size_t(a))) return p;
  throw std::bad_alloc();
}
void operator delete(void* p) noexcept { if (counting && p) ++allocations; std::free(p); }
void operator delete(void* p, std::size_t) noexcept { if (counting && p) ++allocations; std::free(p); }
void operator delete(void* p, std::align_val_t) noexcept { if (counting && p) ++allocations; std::free(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { if (counting && p) ++allocations; std::free(p); }

namespace {

int failures = 0;
void check(bool ok, const std::string& what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) ++failures;
}

constexpr double kRate = 48000;

// The toy: gain = its patch's one number, handed over by an atomic. Its text is that number, with the bytes a line and a
// document must carry through.
class Toy final : public admission::Module, public rack::PatchHost {
 public:
  std::vector<admission::ParamSpec> manifest() const override { return {}; }
  std::string manifestJson() const override { return ""; }
  admission::Declared declared() const override { return {}; }
  bool prepare(double, std::uint32_t) override { return true; }
  void reset() override {}
  foundations::OperatorProperties properties() const override {
    foundations::OperatorProperties p;
    p.latency = foundations::LatencyDecl{};
    p.tail = foundations::TailDecl{};
    p.min_block = 1;
    return p;
  }
  int resolve(std::string_view a) const override { return a == "pick" ? 0 : a == "mix" ? 1 : -1; }
  bool setParam(int, double) override { return true; }
  double getParam(int) const override { return 0; }
  void process(const double* a, const double* b, double* c, double* d, std::uint32_t n) override {
    const double g = gain_.load(std::memory_order_relaxed);
    for (std::uint32_t i = 0; i < n; ++i) c[i] = g * a[i], d[i] = g * b[i];
  }
  std::size_t stateBudget() const override { return 0; }
  std::size_t saveState(char*, std::size_t) const override { return 0; }
  bool stageState(std::string_view) override { return false; }
  bool adoptStaged() override { return false; }
  bool parsePatch(std::string_view, admission::Patch&, std::string*) const override { return false; }
  std::string writePatch(const admission::Patch&) const override { return ""; }
  bool stagePatch(const admission::Patch&) override { return false; }
  double macroValue(const admission::Bind&, double) const override { return 0; }
  admission::Meters meters() const override { return {}; }
  void clearMeters() override {}
  std::uint64_t nonFiniteCount() const override { return 0; }
  bool nonFiniteLatched() const override { return false; }
  void clearNonFiniteLatch() override {}
  bool plantNonFiniteState() override { return false; }
  admission::Settings dryProbe() const override { return {}; }
  bool dryExact() const override { return false; }
  admission::Settings stressProbe() const override { return {}; }

  const char* patch_key() const override { return "pick"; }
  bool select(int pick, std::string&) override { return set(0.5 + 0.1 * pick); }
  bool load(std::string_view text, std::string& why) override {
    double g = 0;
    if (std::sscanf(std::string(text).c_str(), "gain %lf", &g) != 1) { why = "no gain"; return false; }
    return set(g);
  }
  std::string bytes() override { return "gain " + std::to_string(gain_.load()) + " 100% \"\n\xc3\xa9"; }
  void collect() override {}
  bool wants_main() const override { return false; }

 private:
  bool set(double g) { gain_.store(g); return true; }
  std::atomic<double> gain_{0};
};

rack::SlotTable toy_table() {
  rack::ModuleSource m;
  m.key = "toy", m.name = "Toy";
  m.manifest = R"({"module":"toy","params":[
    {"address":"pick","class":"flip","min":0,"max":4,"default":0,"unit":"","steps":5,"switch":{"method":"crossfade","length_s":0.02,"law":"equal-gain"}},
    {"address":"mix","class":"morph","min":0,"max":1,"default":0.5,"unit":""}]})";
  m.overlay = R"({"module":"toy","keys":{"pick":{"law":"step"},"mix":{"law":"lin","mod":true}}})";
  m.budgets = R"({"modules":{"toy":{"bytes":4096,"status":"test"}}})";
  m.budget_key = "toy";
  m.make = [] { return std::make_unique<Toy>(); };
  return rack::build_slot_table({m}, {R"({"ids":[{"id":"0x1","module":"toy","switch":true},{"id":"0x2","module":"toy","key":"pick"},{"id":"0x3","module":"toy","key":"mix"},
    {"id":"0x4","module":"toy","key":"io.inGain","slot_io":true},{"id":"0x5","module":"toy","key":"io.outGain","slot_io":true}]})"});
}

std::unique_ptr<rack::Rack> make(const rack::SlotTable& t) {
  auto r = std::make_unique<rack::Rack>();
  r->attach(t);
  r->prepare(kRate);
  return r;
}
int key_of(const rack::SlotRow& row, const std::string& address) {
  for (std::size_t k = 0; k < row.keys.size(); ++k)
    if (row.keys[k].address == address) return int(k);
  return -1;
}
std::vector<std::string> service(rack::Rack& r) {
  std::vector<std::string> said;
  r.patches().service(r, said);
  return said;
}

std::uint32_t mulberry32(std::uint32_t& a) {
  std::uint32_t t = a += 0x6D2B79F5u;
  t = (t ^ (t >> 15)) * (t | 1u);
  t ^= t + (t ^ (t >> 7)) * (t | 61u);
  return t ^ (t >> 14);
}
// Notes of a seeded sound with gaps, interleaved.
std::vector<float> phrase(std::uint32_t frames) {
  std::uint32_t seed = 1231;
  std::vector<float> x(2 * std::size_t(frames));
  for (std::uint32_t i = 0; i < frames; ++i) {
    const double at = std::fmod(i / kRate, 0.25), env = at < 0.15 ? 0.4 * std::exp(-12 * at) : 0;
    for (int c = 0; c < 2; ++c) x[2 * i + c] = float(env * (std::sin(2 * 3.14159265358979 * (220 + 111 * c) * i / kRate) + 0.4 * (mulberry32(seed) / 4294967296.0 - 0.5)));
  }
  return x;
}
// In blocks of `block`; `at` is called before the block that starts at each of its frames (a multiple of every block used).
template <class At>
std::vector<float> render(rack::Rack& r, const std::vector<float>& in, std::uint32_t block, At&& at) {
  std::vector<float> out(in.size()), l(block), rr(block);
  const std::uint32_t frames = std::uint32_t(in.size() / 2);
  for (std::uint32_t p = 0; p < frames; p += block) {
    at(p);
    const std::uint32_t n = std::min(block, frames - p);
    for (std::uint32_t i = 0; i < n; ++i) l[i] = in[2 * (p + i)], rr[i] = in[2 * (p + i) + 1];
    counting = true;
    horde2::underFlushToZero([&] { r.process(l.data(), rr.data(), n, false); });
    (void)r.patches().due(r);
    counting = false;
    for (std::uint32_t i = 0; i < n; ++i) out[2 * (p + i)] = l[i], out[2 * (p + i) + 1] = rr[i];
  }
  return out;
}
std::vector<float> render(rack::Rack& r, const std::vector<float>& in, std::uint32_t block = 512) { return render(r, in, block, [](std::uint32_t) {}); }

std::string saved(const rack::Rack& r) {
  std::string text;
  rack::write_fx(rack::capture(r), text);
  return text;
}
rack::FxState read(const std::string& text) {
  rack::FxState fx;
  for (std::size_t p = 0; p < text.size();) {
    const std::size_t e = text.find('\n', p);
    rack::read_fx_line(std::string_view(text).substr(p, e - p), fx);
    p = e + 1;
  }
  return fx;
}
std::vector<std::string> load(rack::Rack& r, const std::string& text) {
  std::vector<std::string> said;
  rack::apply(r, read(text), said);
  return said;
}
bool says(const std::vector<std::string>& said, const std::string& what) {
  return std::any_of(said.begin(), said.end(), [&](const std::string& s) { return s.find(what) != std::string::npos; });
}

void rules(const rack::SlotTable& t, int s, const std::string& pick_key, bool toy) {
  const rack::SlotRow& row = t.slots[std::size_t(s)];
  const std::string who = row.key + ": ";
  const int pick = key_of(row, pick_key), n = row.keys[std::size_t(pick)].law.n;
  const std::vector<float> in = phrase(std::uint32_t(kRate));

  // Every patch, saved and loaded into a fresh rack: the same text back, and the same sound sample for sample.
  int same_text = 0, same_sound = 0, sounds = 0, refused = 0;
  std::size_t largest = 0;
  for (int i = 0; i < n; ++i) {
    auto a = make(t), b = make(t);
    a->set_units(s, pick, i);
    a->set_on(s, true);
    for (const std::string& l : service(*a)) std::printf("     patch %d: %s\n", i, l.c_str()), ++refused;
    const std::string text = saved(*a);
    largest = std::max(largest, a->patches().text(*a, s).size());
    for (const std::string& l : load(*b, text)) std::printf("     patch %d: %s\n", i, l.c_str()), ++refused;
    same_text += saved(*b) == text && text.find("\nfx.patch ") != std::string::npos;
    const std::vector<float> x = render(*a, in), y = render(*b, in);
    same_sound += std::memcmp(x.data(), y.data(), x.size() * sizeof(float)) == 0;
    sounds += x != in;
  }
  const std::string of = " of " + std::to_string(n) + " patches";
  check(same_text == n && !refused, who + "save, load, save is byte-identical, " + std::to_string(same_text) + of + ", largest text " + std::to_string(largest) + " bytes");
  check(same_sound == n, who + "a loaded sound renders bit for bit as the saved one, " + std::to_string(same_sound) + of);
  check(sounds >= n - 1, who + "a patch changes what comes in, " + std::to_string(sounds) + of);

  // Three patches, and a pick, X, Y and a knob moved while it plays, in blocks of every size, and nothing allocated.
  allocations = 0;
  bool alike = true;
  double jump = 0, settled = 0;
  for (int first : {0, n / 2, n - 1}) {
    std::vector<float> ref;
    for (std::uint32_t block : {1u, 16u, 48u, 480u, 4080u}) {
      auto r = make(t);
      r->set_units(s, pick, first);
      r->set_on(s, true);
      service(*r);
      const std::vector<float> y = render(*r, in, block);
      if (ref.empty()) ref = y;
      alike = alike && y == ref;
    }
    std::vector<float> moved;
    for (std::uint32_t block : {48u, 480u, 4080u}) {
      auto r = make(t);
      r->set_units(s, pick, first);
      r->set_on(s, true);
      service(*r);
      const std::vector<float> y = render(*r, in, block, [&](std::uint32_t p) {
        if (p == 8160)
          for (std::size_t k = 0; k < row.keys.size(); ++k)
            if (row.keys[k].cls == rack::Cls::Morph) r->set_units(s, int(k), 0.3);
        if (p == 16320) r->set_units(s, pick, (first + 1) % n), service(*r);
      });
      if (moved.empty()) moved = y;
      alike = alike && y == moved;
    }
    for (std::size_t i = 4; i < moved.size(); ++i) {
      const double d = std::fabs(double(moved[i]) - 2 * double(moved[i - 2]) + double(moved[i - 4]));
      double& worst = i / 2 >= 16320 && i / 2 < 16320 + 1200 ? jump : settled;
      worst = std::max(worst, d);
    }
  }
  check(alike, who + "the same output at every block size (1 to 4080 frames), a pick and every morph key moved while it plays");
  check(allocations == 0, who + "the audio thread allocates and frees nothing, a new patch taken included (" + std::to_string(allocations) + ")");
  // The swap lies between two notes' onsets, whose own steps are the measure of what this sound does anyway.
  if (!toy) check(jump <= settled, who + "a pick swaps in with no step past the sound's own (" + std::to_string(jump) + " against " + std::to_string(settled) + ")");

  // What a load does with a text it can't use.
  auto r = make(t);
  r->set_units(s, pick, 1);
  r->set_on(s, true);
  service(*r);
  const std::string good = saved(*r), line = "\nfx.patch " + std::to_string(row.n) + " ";
  const std::size_t at = good.find(line) + line.size(), end = good.find('\n', at);
  const auto with = [&](const std::string& text) { return good.substr(0, at) + text + good.substr(end); };
  auto fresh = [&] { return make(t); };
  {
    auto x = fresh();
    const auto said = load(*x, with(rack::escape_patch(rack::frame_patch(1, std::string(row.budget_row + 1, 'x')))));
    check(says(said, "over its") && !x->on(s), who + "a patch over the slot's budget is refused, said, and the slot loads dry");
    const auto huge = load(*x, with(std::string(std::size_t(1) << 20, 'x')));
    check(says(huge, "over its") && !x->on(s), who + "a megabyte of it is refused the same way");
  }
  {
    auto x = fresh();
    const auto said = load(*x, good.substr(0, good.find(line)) + good.substr(end));
    check(said.empty() && x->on(s) && saved(*x) == good, who + "a chunk from before the patch line loads its pick");
  }
  {
    auto x = fresh();
    load(*x, with(rack::escape_patch(rack::frame_patch(2 % n, "gain 0.123"))));
    check(saved(*x) == good, who + "a text of another pick is not played: the pick is");
  }
  for (const std::string& odd : {rack::frame_patch(1, "from a later module"), std::string("9 a later frame")}) {
    auto x = fresh();
    const std::string given = with(rack::escape_patch(odd));
    const auto said = load(*x, given);
    check(says(said, "can't be read") && x->on(s) && saved(*x) == given, who + "a text this build can't read is said, its pick plays, and it is saved back unchanged");
    x->set_units(s, pick, 2 % n);
    service(*x);
    check(saved(*x).find(rack::escape_patch(odd)) == std::string::npos, who + "and picking another patch lets it go");
  }
  // A preset load, over a project that holds another patch's text under the same pick.
  const std::string no_text = good.substr(0, good.find(line)) + good.substr(end);
  const auto text_of = [&](int i) {
    auto x = fresh();
    x->set_units(s, pick, i), x->set_on(s, true);
    service(*x);
    int was = 0;
    std::string_view bytes;
    const std::string t2 = x->patches().text(*x, s);
    rack::read_patch_frame(t2, was, bytes);
    return std::string(bytes);
  };
  const std::string other = with(rack::escape_patch(rack::frame_patch(1, text_of(2 % n))));
  const auto as_preset = [&](const std::string& before, const std::string& preset, bool built, std::vector<float>& sound, std::string& text) {
    auto x = fresh();
    x->set_transport(97, 4, 4);
    if (!before.empty()) load(*x, before), render(*x, in);
    std::vector<std::string> said;
    const rack::Staged st = rack::stage(*x, read(preset), said);
    if (built) x->build_patches(st, said);
    counting = true;
    const bool took = x->adopt(st);
    counting = false;
    text = saved(*x);
    if (!built) service(*x);
    if (!built || before.empty()) text = saved(*x);
    sound = render(*x, in);
    return took && said.empty();
  };
  allocations = 0;
  for (const auto& [what, before, preset] : {std::tuple<std::string, std::string, std::string>{"over another text of the same pick", other, no_text}, {"over another pick", saved(*[&] {
         auto x = std::shared_ptr<rack::Rack>(make(t));
         x->set_units(s, pick, 2 % n), x->set_on(s, true);
         service(*x);
         return x;
       }()), no_text}, {"carrying a text of its own", good, other}}) {
    std::vector<float> plain, over, unbuilt;
    std::string plain_text, over_text, unbuilt_text;
    bool ok = as_preset("", preset, true, plain, plain_text) && as_preset(before, preset, true, over, over_text) && as_preset(before, preset, false, unbuilt, unbuilt_text);
    check(ok && over == plain, who + "a preset " + what + " plays from its first sample what it plays in a fresh rack, bit for bit");
    check(over_text == plain_text && unbuilt_text == plain_text && plain_text.find(line) != std::string::npos, who + "a preset " + what + " is saved with its own patch");
    if (toy) check(unbuilt == plain, who + "a preset " + what + " plays its own patch when none was built for it");   // a real module fades to it
  }
  check(allocations == 0, who + "its adoption allocates and frees nothing (" + std::to_string(allocations) + ")");
  {
    auto x = fresh();
    load(*x, with(rack::escape_patch(rack::frame_patch(1, "from a later module"))));
    check(x->prepare(44100) && x->errors().empty() && says(x->notes(), "can't be read"), who + "a patch this build can't read is a note at an activation, not a slot out of the chain");
  }
  {
    rack::Rack x;   // attached, not prepared: a project opened before the host activates
    x.attach(t);
    load(x, good);
    const bool kept = saved(x) == good;
    x.prepare(kRate);
    auto y = fresh();
    load(*y, good);
    check(kept && saved(x) == good && render(x, in) == render(*y, in), who + "a load before activation is kept, saved, and played once activated");
    x.prepare(kRate);
    auto z = fresh();
    load(*z, good);
    check(saved(x) == good && render(x, in) == render(*z, in), who + "and survives another activation");
  }
  {
    auto x = fresh();
    x->set_units(s, pick, 1);
    check(x->patches().due(*x), who + "a pick asks for the main thread");
    service(*x);
    x->set_on(s, true);
    render(*x, in);
    service(*x);
    check(!x->patches().due(*x), who + "and after it nothing is due");
  }
}

std::uint64_t instructions() {
  rusage_info_v4 u{};
  proc_pid_rusage(getpid(), RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t*>(&u));
  return u.ri_instructions;
}

}  // namespace

int main(int argc, char** argv) {
  const bool cpu = argc > 1 && !std::strcmp(argv[1], "--cpu");
  if (!cpu) {
    const rack::SlotTable toy = toy_table();
    for (const std::string& r : toy.refused) std::printf("     %s\n", r.c_str());
    check(toy.slots.size() == 1, "the toy module's table builds");
    if (toy.slots.size() == 1) rules(toy, 0, "pick", true);
  }
  const rack::SlotTable& all = rack::registered_table();
  const auto whole = make(all);
  for (const std::string& r : all.refused) std::printf("     %s\n", r.c_str());
  for (const std::string& r : whole->errors()) std::printf("     %s\n", r.c_str());
  check(all.refused.empty() && whole->errors().empty(), "the registry's table builds and every slot prepares");
  int hosted = 0;
  for (std::size_t s = 0; s < all.slots.size(); ++s) {
    auto module = all.slots[s].make();
    auto* host = dynamic_cast<rack::PatchHost*>(module.get());
    if (!host) continue;
    ++hosted;
    const std::string pick_key = host->patch_key();
    if (!cpu) {
      rules(all, int(s), pick_key, false);
      continue;
    }
    const std::vector<float> in = phrase(std::uint32_t(10 * kRate));
    const int pick = key_of(all.slots[s], pick_key), n = all.slots[s].keys[std::size_t(pick)].law.n;
    for (int i : {0, n / 2, n - 1}) {
      std::uint64_t used[2];
      for (bool on : {false, true}) {   // the same render with every slot off, taken away
        auto r = make(all);
        r->set_units(int(s), pick, i);
        r->set_on(int(s), on);
        service(*r);
        const std::uint64_t from = instructions();
        render(*r, in, 256);
        used[on] = instructions() - from;
      }
      std::printf("cpu  %s patch %d: %.0f instructions a sample (stereo, %.0f Hz, blocks of 256)\n", all.slots[s].key.c_str(), i, double(used[1] - used[0]) / (10 * kRate), kRate);
    }
  }
  if (!hosted) std::printf("     this build hosts no module with patches of its own: only the toy was tested\n");
  std::printf("%s: %d failure(s)\n", failures ? "FAIL" : "PASS", failures);
  return failures ? 1 : 0;
}
