// The modulation through the built plug-in (mod_patch.h, tools/mapping, ADR-439 A3): what mapping_check can't see, because
// it has no engine, host or save. Built on demand (preview-mod-probe), and run by hand after a change to the wiring.
//   mod_probe <clap> [<bank-routes.clap> <mod-block.clap> <fx-block.clap> <fx-stays.clap> <fx-host-early.clap>]     the checks; the must-fail builds each miss their own row
//   mod_probe --cpu <clap>...    instructions a sample, whole plug-in, 8 and 16 notes held, 0, 1, 16 and 64 routes
#define main short_probe_main
#include "short_probe.cpp"
#undef main

#include <libproc.h>
#include <sys/resource.h>

#include "sound_document.h"

namespace {
using preview::sound::Json;

// A sound that uses the whole of it: every kind of source and target, a depth wire, a route in one corner alone, a drawn
// LFO, a synced one and one per note, on `preset`.
struct Setup { int preset; bool morph; };
std::string page(Host& h, const std::string& body) {
  static int seq = 0;
  h.bridge->receive(h.plugin, ("{\"seq\":" + std::to_string(++seq) + "," + body + "}").c_str());
  if (h.active) {
    std::vector<float> l(kBlock), r(kBlock);
    Events none;
    h.process(none, l.data(), r.data(), kBlock);
  }
  return h.bridge->frame(h.plugin);
}
void route(Host& h, const std::string& source, const std::string& target, const std::string& more) {
  page(h, "\"type\":\"route\",\"op\":\"set\",\"source\":\"" + source + "\",\"target\":\"" + target + "\"" + (more.empty() ? "" : "," + more));
}
const char* const kSource[] = {"env1", "env2", "env3", "env4", "vel", "key", "pressure", "wheel", "bend", "random", "lfo1", "lfo2", "lfo3", "lfo4", "macro1", "macro2"};
void wire_up(Host& h, bool morph) {
  const char* const target[] = {"osc1.tablePos", "osc1.pan", "osc1.detune", "mix.osc1", "osc1.width", "env1.decay", "osc1.tableSpread", "osc1.fine"};
  for (int n = 0; n < 16; ++n) route(h, kSource[n], target[n % 8], fmt("\"depth\":%.2f", 0.04 + 0.01 * n));
  route(h, "macro1", "lfo2.rate", "\"depth\":0.3");
  route(h, "vel", "lfo1>osc1.detune", "\"depth\":0.2");
  route(h, "lfo3", "osc1.tablePos", "\"depth\":0.3,\"polarity\":\"bipolar\",\"curve\":\"exponential\",\"corner\":2");
  page(h, "\"type\":\"shape\",\"lfo\":1,\"points\":[{\"t\":0,\"y\":-1},{\"t\":0.3,\"y\":[1,0.5,0,-0.5],\"u\":0.4},{\"t\":1,\"y\":-1}]");
  page(h, "\"type\":\"set\",\"values\":{\"lfo1.rate\":0.7,\"lfo2.voice\":1,\"lfo2.retrig\":1,\"lfo3.sync\":1,\"lfo3.division\":0.2857,\"lfo4.kind\":0.5,\"macro1\":0.4,\"macro2\":0.8}");
  if (!morph) return;
  page(h, "\"type\":\"corner\",\"index\":1,\"values\":{\"osc1.tablePos\":0.9,\"lfo1.rate\":0.2}");
  page(h, "\"type\":\"morph\",\"settings\":{\"morph.on\":1}");
  page(h, "\"type\":\"position\",\"x\":0.35,\"y\":0.62");
}
std::string document(Host& h) {
  const char* said = "";
  return h.bridge->sound(h.plugin, &said);
}

// A short piece with everything a host sends, on odd samples, in blocks of `size` (0: of every size in turn): the same
// score for each, so the same samples whatever the blocks.
Audio piece(Host& h, const std::string& from, std::uint32_t size, double tempo = 120) {   // `from`: the sound it starts on, "" for the held one
  if (!from.empty() && !h.load(from)) return {};
  static constexpr std::uint32_t kFrames = 70000;
  struct Ev { std::uint32_t at; int what; double a, b; };   // 0 note on, 1 off, 2 macro1, 3 wheel, 4 bend, 5 pressure, 6 LFO 1's rate
  static const Ev score[] = {{0, 0, 48, .9}, {0, 0, 55, .3}, {3001, 0, 60, .7}, {7777, 2, .9, 0}, {9001, 3, 100, 0}, {15013, 4, 12000, 0}, {20011, 1, 48, 0},
                             {22222, 5, 90, 0}, {25001, 0, 67, 1}, {30003, 6, .85, 0}, {33333, 0, 43, .5}, {44449, 1, 60, 0}, {47001, 2, .1, 0}, {52001, 1, 55, 0}, {52001, 1, 67, 0}, {60001, 1, 43, 0},
                             {69000, 3, 0, 0}, {69000, 4, 8192, 0}, {69000, 5, 0, 0}};   // the controllers home: a load leaves them where the player has them
  h.deactivate();
  h.activate();
  const clap_id macro = h.id("macro1"), rate = h.id("lfo1.rate");
  Audio a;
  a.l.resize(kFrames), a.r.resize(kFrames);
  std::uint32_t turn = 0;
  allocations = 0;
  for (std::uint32_t at = 0; at < kFrames;) {
    static const std::uint32_t mixed[] = {1, 17, 64, 333, 1024, 29, 512};
    const std::uint32_t n = std::min(size ? size : mixed[turn++ % 7], kFrames - at);
    std::vector<clap_event_param_value_t> params;
    std::vector<clap_event_note_t> notes;
    std::vector<clap_event_midi_t> midi;
    std::vector<const clap_event_header_t*> order;
    params.reserve(16), notes.reserve(16), midi.reserve(16);
    for (const Ev& e : score) {
      if (e.at < at || e.at >= at + n) continue;
      clap_event_header_t head{0, e.at - at, CLAP_CORE_EVENT_SPACE_ID, 0, 0};
      if (e.what < 2) {
        head.size = sizeof(clap_event_note_t), head.type = e.what ? CLAP_EVENT_NOTE_OFF : CLAP_EVENT_NOTE_ON;
        clap_event_note_t x{head, int(e.a), 0, 0, std::int16_t(e.a), e.b};
        notes.push_back(x), order.push_back(&notes.back().header);
      } else if (e.what == 2 || e.what == 6) {
        head.size = sizeof(clap_event_param_value_t), head.type = CLAP_EVENT_PARAM_VALUE;
        clap_event_param_value_t x{head, e.what == 2 ? macro : rate, nullptr, -1, -1, -1, -1, e.a};
        params.push_back(x), order.push_back(&params.back().header);
      } else {
        head.size = sizeof(clap_event_midi_t), head.type = CLAP_EVENT_MIDI;
        clap_event_midi_t x{head, 0, {0, 0, 0}};
        const int v = int(e.a);
        if (e.what == 3) x.data[0] = 0xB0, x.data[1] = 1, x.data[2] = std::uint8_t(v);
        if (e.what == 4) x.data[0] = 0xE0, x.data[1] = std::uint8_t(v & 127), x.data[2] = std::uint8_t(v >> 7);
        if (e.what == 5) x.data[0] = 0xD0, x.data[1] = std::uint8_t(v);
        midi.push_back(x), order.push_back(&midi.back().header);
      }
    }
    const clap_input_events_t in{&order, [](const clap_input_events_t* q) { return std::uint32_t(static_cast<decltype(order)*>(q->ctx)->size()); },
                                 [](const clap_input_events_t* q, std::uint32_t i) { return (*static_cast<decltype(order)*>(q->ctx))[i]; }};
    const clap_output_events_t out{nullptr, [](const clap_output_events_t*, const clap_event_header_t*) { return true; }};
    float* channels[2] = {&a.l[at], &a.r[at]};
    clap_audio_buffer_t buffer{};
    buffer.data32 = channels, buffer.channel_count = 2;
    clap_event_transport_t song{};
    song.header = {sizeof song, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_TRANSPORT, 0};
    song.flags = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE | CLAP_TRANSPORT_HAS_TIME_SIGNATURE | CLAP_TRANSPORT_IS_PLAYING;
    song.tempo = tempo, song.tsig_num = 4, song.tsig_denom = 4;
    song.song_pos_beats = clap_beattime(std::llround(double(at) * tempo / (60 * kRate) * double(CLAP_BEATTIME_FACTOR)));
    clap_process_t proc{};
    proc.frames_count = n, proc.transport = &song, proc.audio_outputs = &buffer, proc.audio_outputs_count = 1, proc.in_events = &in, proc.out_events = &out;
    in_audio = true;
    h.plugin->process(h.plugin, &proc);
    in_audio = false;
    h.main_thread();
    at += n;
  }
  a.allocations = allocations;
  a.nonfinite = h.bridge->nonfinite(h.plugin);
  a.trip = h.bridge->trip(h.plugin);
  return a;
}
double apart_db(const Audio& a, const Audio& b) {
  double d = 0, all = 0;
  for (std::size_t i = 0; i < a.l.size(); ++i) d += std::pow(double(a.l[i]) - b.l[i], 2) + std::pow(double(a.r[i]) - b.r[i], 2), all += std::pow(double(a.l[i]), 2) + std::pow(double(a.r[i]), 2);
  return d == 0 ? -999 : 10 * std::log10(d / std::max(all, 1e-30));
}
Patch preset(int i) { Patch p; p.preset = i; return p; }
Json parsed(const std::string& text) {
  Json j;
  std::string error;
  preview::sound::parse(text, j, error, true);
  return j;
}
std::vector<int> with_mod(int& tests) {   // the test patches that carry a table of their own
  Host h;
  std::vector<int> out;
  for (tests = 1; patch_of(h, std::to_string(tests)).name.rfind("Test ", 0) == 0; ++tests) {
    put(h, preset(tests));
    Json d = parsed(document(h));
    for (Json& r : d.find("mod")->find("routes")->items)
      if (const std::string from = r.find("source")->text; from.rfind("lfo", 0) == 0 || from.rfind("macro", 0) == 0 || (r.find("target")->text == "osc1.tablePos" && from == "vel")) { out.push_back(tests); break; }
  }
  return out;
}

bool comes_back(int at, bool morph, std::string& what) {
  Host a, b, c;
  put(a, preset(at));
  a.activate();
  wire_up(a, morph);
  const std::string text = document(a);
  const bool loads = b.load(text) && c.load(document(b));
  const bool text_back = document(b) == text && document(c) == text;
  const Audio x = piece(a, "", 0), y = piece(b, "", 0), z = piece(c, "", 0);   // which move macro 1 and LFO 1's rate
  what = fmt("%zu bytes; first difference %ld, %ld; peak %.3f", text.size(), first_difference(x, y), first_difference(x, z), peak_of(x));
  return loads && text_back && same(x, y) && same(x, z) && peak_of(x) > 0.001;
}
bool blocks_alike(int at, bool morph, std::string& what) {
  Host h;
  put(h, preset(at));
  h.activate();
  wire_up(h, morph);
  const std::string text = document(h);
  const Audio x = piece(h, text, 512);
  bool ok = peak_of(x) > 0.001 && x.trip.empty() && x.nonfinite == 0;
  for (std::uint32_t size : {1u, 17u, 64u, 1024u, 0u}) {
    const Audio y = piece(h, text, size);
    if (!same(x, y)) ok = false, what += fmt("blocks of %u: from sample %ld, %.0f dB; ", size, first_difference(x, y), apart_db(x, y));
  }
  what += fmt("peak %.3f", peak_of(x));
  return ok;
}

// ---- routes onto effects ----
// Three effects on, the filter's cutoff in the middle of its range: Test 5, which is dry of its own.
constexpr int kDry = 5;
void three_effects(Host& h, double cutoff = 0.5) {
  put(h, preset(kDry));
  h.activate();
  page(h, fmt("\"type\":\"set\",\"values\":{\"fx/1.on\":1,\"fx/4.on\":1,\"fx/5.on\":1,\"fx/1/fxfilter.cutoff\":%.17g,\"fx/4/mix\":0.5,\"macro2\":1}", cutoff));
}
// The cutoff on an LFO, the drive and the echo's level on one macro, and the echo's own filter on another LFO: some of it
// is only heard while the echo rings on after the voices.
void route_effects(Host& h) {
  route(h, "lfo1", "fx/1/fxfilter.cutoff", "\"depth\":0.2,\"polarity\":\"bipolar\"");
  route(h, "macro1", "fx/5/drive.amount", "\"depth\":0.4");
  route(h, "macro1", "fx/4/mix", "\"depth\":0.3");
  route(h, "lfo2", "fx/4/filt.loop.lpHz", "\"depth\":0.4");
  page(h, "\"type\":\"set\",\"values\":{\"lfo1.rate\":0.7,\"lfo2.rate\":0.6,\"macro1\":0.4}");
}
// A short note, then four seconds in which the voices end and the echo rings on.
Audio ringing(Host& h, const std::string& from, std::uint32_t size) {
  constexpr std::uint32_t kFrames = std::uint32_t(4 * kRate);
  if (!h.load(from)) return {};
  h.deactivate();
  h.activate();
  Audio a;
  a.l.resize(kFrames), a.r.resize(kFrames);
  for (std::uint32_t at = 0; at < kFrames; at += size) {
    const std::uint32_t n = std::min(size, kFrames - at);
    Events e;
    if (at == 0) e.note(true, 0, 45);
    if (4000 >= at && 4000 < at + n) e.note(false, 4000 - at, 45);
    h.process(e, &a.l[at], &a.r[at], n);
  }
  return a;
}
bool effect_blocks(std::string& what) {
  Host h;
  three_effects(h);
  route_effects(h);
  const std::string text = document(h);
  const Audio x = piece(h, text, 512), rung = ringing(h, text, 512);
  bool ok = peak_of(x) > 0.001 && x.trip.empty() && x.allocations == 0;
  float late = 0;
  for (std::size_t i = rung.l.size() / 2; i < rung.l.size(); ++i) late = std::max(late, std::fabs(rung.l[i]));
  ok = ok && late > 1e-5;
  for (std::uint32_t size : {1u, 17u, 64u, 1024u, 0u}) {
    const Audio y = piece(h, text, size);
    if (!same(x, y)) ok = false, what += fmt("blocks of %u: from sample %ld, %.0f dB; ", size, first_difference(x, y), apart_db(x, y));
  }
  for (std::uint32_t size : {29u, 97u, 1024u}) {
    const Audio y = ringing(h, text, size);
    if (!same(rung, y)) ok = false, what += fmt("ringing on, blocks of %u: from sample %ld, %.0f dB; ", size, first_difference(rung, y), apart_db(rung, y));
  }
  what += fmt("peak %.3f, %ld allocations; two seconds after the note the echo is at %.4f", peak_of(x), x.allocations, double(late));
  return ok;
}
// A sound whose cutoff is routed, then the same one without the route loaded over it: it plays as over itself.
bool effect_let_go(std::string& what) {
  Host h;
  three_effects(h);
  const std::string plain = document(h);
  route(h, "macro2", "fx/1/fxfilter.cutoff", "\"depth\":0.25");
  const std::string moved = document(h);
  const auto over = [&](const std::string& first) {
    Host g;
    if (!g.load(first)) return Audio{};
    g.activate();
    (void)play(g, kNote, kBlock);
    if (!g.load(plain)) return Audio{};
    g.main_thread();
    std::vector<float> l(kBlock), r(kBlock);
    Events none;
    for (int b = 0; b < int(8 * kRate / kBlock); ++b) g.process(none, l.data(), r.data(), kBlock);
    return play(g, kNote, kBlock);
  };
  const Audio a = over(plain), b = over(moved);
  what = fmt("first difference %ld, %.0f dB", first_difference(a, b), apart_db(a, b));
  return same(a, b) && peak_of(a) > 0.001;
}
// The host moves every key and switch of one effect in turn (`module`, a parameter's first word), at odd samples: over a note,
// then over what rings on. With a route onto the filter's cutoff, or none, so no control tick runs the rack in step.
bool host_moves(const std::string& module, bool routed, std::string& what) {
  Host h;
  three_effects(h);
  if (module != "Filter" && module != "Echo" && module != "Drive" && module != "Limiter") {
    Events on;
    on.param(h.id((module + " on").c_str()), 1);
    std::vector<float> l(kBlock), r(kBlock);
    h.process(on, l.data(), r.data(), kBlock);
  }
  if (routed) route(h, "lfo1", "fx/1/fxfilter.cutoff", "\"depth\":0.2");
  const std::string text = document(h);
  struct Key { clap_id id; double lo, hi; bool stepped; };
  std::vector<Key> keys;
  clap_param_info_t info{};
  for (std::uint32_t i = 0; i < h.params->count(h.plugin); ++i)
    if (h.params->get_info(h.plugin, i, &info) && std::string(info.name).rfind(module + " ", 0) == 0) keys.push_back({info.id, info.min_value, info.max_value, (info.flags & CLAP_PARAM_IS_STEPPED) != 0});
  if (keys.empty()) return what = "no key of " + module, false;
  constexpr std::uint32_t kFrames = 60000, kOff = 40000;
  const auto render = [&](std::uint32_t size, bool moved) {
    Host g;
    Audio a;
    if (!g.load(text)) return a;
    g.activate();
    a.l.resize(kFrames), a.r.resize(kFrames);
    allocations = 0;
    static const std::uint32_t mixed[] = {1, 17, 64, 333, 1024, 29, 512};
    std::uint32_t turn = 0;
    for (std::uint32_t at = 0; at < kFrames;) {
      const std::uint32_t n = std::min(size ? size : mixed[turn++ % 7], kFrames - at);
      Events e;
      e.params.reserve(64);
      if (at == 0) e.note(true, 0, 45);
      if (kOff >= at && kOff < at + n) e.note(false, kOff - at, 45);
      for (std::uint32_t k = 0, when = 1501; moved && when < kFrames - 2000; ++k, when += 397 + 211 * (k % 3)) {
        if (when < at || when >= at + n) continue;
        const Key& key = keys[k % keys.size()];
        const double v = key.lo + (key.hi - key.lo) * double((k * 7 + k / keys.size()) % 11) / 10;
        e.param(key.id, key.stepped ? std::round(v) : v);
        e.params.back().header.time = when - at;
      }
      g.process(e, &a.l[at], &a.r[at], n);
      at += n;
    }
    a.allocations = allocations;
    a.nonfinite = g.bridge->nonfinite(g.plugin);
    a.trip = g.bridge->trip(g.plugin);
    return a;
  };
  const Audio x = render(512, true);
  bool ok = peak_of(x) > 0.001 && x.allocations == 0 && x.nonfinite == 0 && x.trip.empty() && !same(x, render(512, false));
  for (std::uint32_t size : {1u, 64u, 256u, 1024u, 0u}) {
    const Audio y = render(size, true);
    if (!same(x, y)) ok = false, what += fmt("blocks of %u: from sample %ld, %.0f dB; ", size, first_difference(x, y), apart_db(x, y));
  }
  what += fmt("%zu keys, peak %.3f, %ld allocations%s%s", keys.size(), peak_of(x), x.allocations, x.trip.empty() ? "" : ", muted: ", x.trip.c_str());
  return ok;
}
// The filter's Mix turned from all to none under a held note: the sound crosses over the 5 ms its manifest gives, and never
// steps. Judged by how much of the way it has gone 8 samples in; the control is the same turn landed at once.
bool mix_glides(std::string& what) {
  Host h;
  three_effects(h, 0.2);
  page(h, "\"type\":\"set\",\"values\":{\"fx/4.on\":0,\"fx/5.on\":0}");
  const std::string text = document(h);
  constexpr std::size_t kTurn = 40 * kBlock, kFrames = 50 * kBlock;
  const auto render = [&](double before, double after) {
    Host g;
    Audio a;
    g.load(text), g.activate();
    a.l.resize(kFrames), a.r.resize(kFrames);
    for (std::size_t at = 0; at < kFrames; at += kBlock) {
      Events e;
      if (at == 0) e.note(true, 0, 45), e.param(g.id("Filter mix"), before);
      if (at == kTurn) e.param(g.id("Filter mix"), after);
      g.process(e, &a.l[at], &a.r[at], kBlock);
    }
    return a;
  };
  const Audio still = render(1, 1), turned = render(1, 0), dry = render(0, 0);
  const auto early = [&](const Audio& a) {   // the largest change in its first 8 samples, over the largest in the next 2000
    std::size_t from = kTurn;
    while (from + 2000 < kFrames && a.l[from] == still.l[from]) ++from;
    double first = 0, all = 1e-12;
    for (std::size_t i = from; i < std::min(kFrames, from + 2000); ++i) {
      const double d = std::fabs(double(a.l[i]) - still.l[i]);
      all = std::max(all, d);
      if (i < from + 8) first = std::max(first, d);
    }
    return all > 1e-3 ? first / all : 1;
  };
  Audio landed = still;   // what it did until 2027-01-01
  std::size_t from = kTurn;
  while (from + 2000 < kFrames && turned.l[from] == still.l[from]) ++from;
  std::copy(dry.l.begin() + long(from), dry.l.end(), landed.l.begin() + long(from));
  const double glide = early(turned), jump = early(landed);
  what = fmt("%.3f of the way in 8 samples; landed at once %.3f", glide, jump);
  return glide < 0.02 && jump > 0.06;
}

void effects(char** plants) {
  Host h;
  three_effects(h);
  const std::string plain = document(h);
  const Audio dry = piece(h, plain, 0);
  route(h, "macro2", "fx/1/fxfilter.cutoff", "\"depth\":0.25");
  const std::string moved = document(h);
  const Audio x = piece(h, moved, 0);
  double own = 0;
  h.params->get_value(h.plugin, h.id("Filter cutoff"), &own);
  Host g;
  three_effects(g, 0.75);
  const Audio want = piece(g, document(g), 0);
  say("effects", same(x, want) && !same(x, dry) && peak_of(x) > 0.001, "a macro on the filter's cutoff plays what the cutoff set there plays", fmt("first difference %ld; %.0f dB from the sound without the route", first_difference(x, want), apart_db(x, dry)));
  say("effects", own == 0.5 && document(h) == moved, "and the host and the save keep the cutoff's own value", fmt("%.3f", own));
  route(h, "macro2", "fx/1/fxfilter.cutoff", "\"depth\":0");
  page(h, "\"type\":\"route\",\"op\":\"remove\",\"source\":\"macro2\",\"target\":\"fx/1/fxfilter.cutoff\"");
  say("effects", same(dry, piece(h, "", 0)), "the route taken away, the sound is what it was", "");
  // A depth in one corner alone.
  {
    const auto at = [&](double pad, const char* corners) {
      Host c;
      three_effects(c);
      page(c, "\"type\":\"morph\",\"settings\":{\"morph.on\":1,\"morph.law\":0}");
      page(c, fmt("\"type\":\"position\",\"x\":%.17g,\"y\":0", pad));
      if (*corners) route(c, "macro2", "fx/1/fxfilter.cutoff", std::string("\"depth\":0.25") + (*corners == 'B' ? ",\"corner\":1" : ""));
      return piece(c, "", 0);
    };
    const bool off = same(at(0, "B"), at(0, "")), on = same(at(1, "B"), at(1, "all")) && !same(at(1, "B"), at(1, ""));
    const Audio half = at(0.5, "B");
    say("effects", off && on && !same(half, at(0.5, "")) && !same(half, at(0.5, "all")), "a depth in corner B alone: nothing at A, all of it at B, part between", "");
  }
  {
    std::string took;
    for (const char* key : {"fx/1/fxfilter.mode", "fx/3/lim.ceiling", "fx/1.on"})
      if (page(h, std::string("\"type\":\"route\",\"op\":\"set\",\"source\":\"lfo2\",\"target\":\"") + key + "\"").find(key) == std::string::npos) took += std::string(" ") + key;
    say("effects", took.empty() && parsed(document(h)).find("mod")->find("routes")->items.empty() == parsed(plain).find("mod")->find("routes")->items.empty(), "a switch, a stepped key and the output stage's take no route, and it is said", took);
  }
  std::string what;
  bool ok = effect_blocks(what);
  say("effects", ok, "routed effects at every block size, and while they ring on", what);
  ok = effect_let_go(what);
  say("effects", ok, "a sound without the route, loaded over one with it", what);
  ok = mix_glides(what);
  say("effects", ok, "the filter's Mix turned under a note", what);
  for (const char* module : {"Filter", "Scape", "Limiter", "Echo", "Drive", "EQ", "Mangle", "Compressor"})
    for (bool routed : {false, true}) {
      what.clear();
      ok = host_moves(module, routed, what);
      say("automation", ok, std::string("the host moves ") + module + (routed ? ", beside a route" : "") + ": the same at every block size", what);
    }
  if (!plants) return;
  open_factory(plants[2]);
  for (const char* module : {"Filter", "Limiter"}) {
    what.clear();
    ok = host_moves(module, false, what);
    say("automation", !ok, std::string("control: the host's moves of ") + module + " land at the block's start", what);
  }
  what.clear();
  open_factory(plants[0]);
  ok = effect_blocks(what);
  say("effects", !ok, "control: the effects take a route once a block", what);
  open_factory(plants[1]);
  ok = effect_let_go(what);
  say("effects", !ok, "control: the routes stay on the effects at a load", what);
}

void cpu(const char* path) {
  if (!open_factory(path)) return;
  const auto instructions = [] {
    rusage_info_v4 u{};
    proc_pid_rusage(getpid(), RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t*>(&u));
    return double(u.ri_instructions);
  };
  const std::vector<std::string> rows = [] {
    std::vector<std::string> out;
    for (int o = 1; o <= 3; ++o)
      for (const char* r : {"tablePos", "tableSpread", "pan", "detune", "width", "fine", "coupling", "driftDepth", "phaseRandom", "dissolve", "toFilter1", "toFilter2", "toOut", "onsetLock", "pitch", "wt.bend"}) out.push_back("osc" + std::to_string(o) + "." + r);
    for (const char* r : {"mix.osc1", "mix.osc2", "mix.osc3", "env1.decay", "env1.sustain", "env1.release", "env2.decay", "env2.sustain", "env2.release", "env3.decay", "env3.sustain", "env3.release", "mix.sub", "mix.noise", "sub.tone", "env1.attack"}) out.push_back(r);
    return out;
  }();
  for (int voices : {8, 16}) {
    std::string line = fmt("%2d voices:", voices);
    for (int routes : {0, 1, 16, 64}) {
      Host h;
      Events first;
      first.param(h.id("Preset"), 1);
      put(h, preset(2));   // Test 2: five members, no routes of its own once they are taken out
      Json d = parsed(document(h));
      if (Json* mod = d.find("mod")) mod->find("routes")->items.clear();
      for (Json& c : d.find("corners")->items) if (Json* old = c.find("routes")) old->items.clear();
      h.load(preview::sound::text_of(d));
      h.activate();
      Events poly;
      poly.param(h.id("voice.polyphony"), 16);
      std::vector<float> l(kBlock), r(kBlock);
      h.process(poly, l.data(), r.data(), kBlock);
      for (int k = 0; k < routes; ++k) route(h, k % 2 ? "env2" : "lfo1", rows[std::size_t(k)], "\"depth\":0.02");
      Events on, none;
      for (int v = 0; v < voices; ++v) on.note(true, 0, 40 + 3 * v, 0.8);
      h.process(on, l.data(), r.data(), kBlock);
      for (int b = 0; b < 40; ++b) h.process(none, l.data(), r.data(), kBlock);
      const double from = instructions();
      for (int b = 0; b < 200; ++b) h.process(none, l.data(), r.data(), kBlock);
      line += fmt("  %d routes %.0f", routes, (instructions() - from) / (200.0 * kBlock));
    }
    std::printf("%s\n", line.c_str());
    std::fflush(stdout);
  }
}
}  // namespace

int main(int argc, char** argv) {
  char home[] = "/tmp/short-probe-XXXXXX";
  if (!mkdtemp(home)) return 2;
  setenv("HOME", home, 1);
  mkdir((std::string(home) + "/Library").c_str(), 0755);
  if (argc >= 3 && !std::strcmp(argv[1], "--cpu")) {
    for (int i = 2; i < argc; ++i) std::printf("%s\n", argv[i]), cpu(argv[i]);
    return 0;
  }
  if ((argc != 2 && argc != 7) || !open_factory(argv[1])) { std::fprintf(stderr, "usage: mod_probe <clap> [<bank-routes.clap> <mod-block.clap> <fx-block.clap> <fx-stays.clap> <fx-host-early.clap>]\n"); return 2; }
  audio_thread = pthread_self();
  malloc_logger = count_malloc;
  if (!hook_works()) return 2;
  int tests = 0;
  const std::vector<int> own = with_mod(tests);
  say("tests", own.size() >= 4, "test patches with routes from more than envelopes", fmt("%zu of %d", own.size(), tests - 1));

  // The page's messages.
  {
    Host h;
    put(h, preset(2));
    h.activate();
    page(h, "\"type\":\"hello\"");
    const auto held = [&](const std::string& text) { return document(h).find(text) != std::string::npos; };
    const std::size_t before = parsed(document(h)).find("mod")->find("routes")->items.size();
    route(h, "lfo2", "osc1.pan", "\"depth\":0.5");
    Json d = parsed(document(h));
    say("page", d.find("mod")->find("routes")->items.size() == before + 1 && held("\"lfo2\""), "a route added", "");
    route(h, "lfo2", "osc1.pan", "\"depth\":0.125,\"corner\":3");
    d = parsed(document(h));
    Json* r = nullptr;
    for (Json& x : d.find("mod")->find("routes")->items) if (x.find("source")->text == "lfo2") r = &x;
    const bool changed = r && r->find("corners")->find("D")->find("depth")->number() == 0.125 && r->find("corners")->find("A")->find("depth")->number() == 0.5;
    say("page", changed, "one corner's depth changed, the others as they were", "");
    std::string frame = page(h, "\"type\":\"route\",\"op\":\"remove\",\"source\":\"lfo2\",\"target\":\"osc1.pan\"");
    say("page", parsed(document(h)).find("mod")->find("routes")->items.size() == before && frame.find("\"mod\":{") != std::string::npos, "removed, and the frame tells the table", "");
    frame = page(h, "\"type\":\"route\",\"op\":\"set\",\"source\":\"lfo2\",\"target\":\"morph.x\"");
    const bool no_target = frame.find("\"morph.x\"") != std::string::npos;
    frame = page(h, "\"type\":\"route\",\"op\":\"remove\",\"source\":\"lfo2\",\"target\":\"osc1.pan\"");
    say("page", no_target && frame.find("modRefused") != std::string::npos, "a target that takes no route, and a route that isn't there, are refused and said", "");
    route(h, "wheel", "osc1.tablePos", "\"depth\":0.4");
    page(h, "\"type\":\"set\",\"values\":{\"macro3\":0.625,\"lfo4.rate\":0.5}");
    double macro = 0, rate = 0;
    h.params->get_value(h.plugin, h.id("macro3"), &macro), h.params->get_value(h.plugin, h.id("lfo4.rate"), &rate);
    for (int k = 0; k < 40; ++k) frame = page(h, "\"type\":\"set\",\"values\":{\"macro1\":0.25}");   // a macro glides to its new place
    say("page", macro == 0.625 && rate == 0.5, "a macro and an LFO's rate set by the page are the host's parameters", fmt("%.3f, %.3f", macro, rate));
    say("page", frame.find("\"modLive\":{") != std::string::npos && frame.find("\"macro3\":0.625") != std::string::npos, "the frame carries what the sources read now", frame.substr(frame.find("\"modLive\"") == std::string::npos ? 0 : frame.find("\"modLive\""), 200));
  }
  // Heard, and each source moves something: taken out one at a time, the piece changes.
  {
    std::string deaf;
    Host h;
    put(h, preset(2));
    h.activate();
    wire_up(h, false);
    const std::string text = document(h);
    const Audio whole = piece(h, text, 0);
    for (const char* s : kSource) {
      Json d = parsed(text);
      auto& list = d.find("mod")->find("routes")->items;
      list.erase(std::remove_if(list.begin(), list.end(), [&](Json& r) { return r.find("source")->text == s; }), list.end());
      Host g;
      if (!g.load(preview::sound::text_of(d)) || same(whole, piece(g, "", 0))) deaf += std::string(" ") + s;
    }
    say("heard", deaf.empty(), "sixteen sources, each taken out changes the sound", deaf);
    say("heard", !same(whole, piece(h, text, 0, 90)) && same(whole, piece(h, text, 0, 120)), "a synced LFO follows the host's tempo", "");
  }
  std::vector<int> all = own;
  for (int more : {2, 5, 12, tests + 1, tests + 4}) all.push_back(more);   // poly, mono with moves, the pad, a demo with routes, one without
  for (int at : all) {
    std::string name;
    { Host h; name = patch_of(h, std::to_string(at)).name; }
    for (bool morph : {false, true}) {
      std::string what;
      bool ok = comes_back(at, morph, what);
      say("save", ok, name + (morph ? ", morphing" : ""), what);
      what.clear();
      ok = blocks_alike(at, morph, what);
      say("blocks", ok, name + (morph ? ", morphing" : ""), what);
    }
    Host h;
    put(h, preset(at));
    h.activate();
    wire_up(h, true);
    const Audio a = piece(h, "", 512);
    say("audio thread", a.allocations == 0, name, fmt("%ld allocations and frees", a.allocations));
  }
  // Every way a table reaches the audio thread, watched.
  {
    Host h;
    put(h, preset(2));
    h.activate();
    (void)play(h, kNote, kBlock);
    allocations = 0;
    wire_up(h, true);
    say("audio thread", allocations == 0, "routes, shapes and rows arriving while it runs", fmt("%ld", long(allocations)));
  }
  // A document from before `mod`: each corner's envelope routes, which is all it could hold.
  {
    Host h, g;
    put(h, preset(tests));
    Json d = parsed(document(h));
    auto& members = d.members;
    members.erase(std::remove_if(members.begin(), members.end(), [](const auto& m) { return m.first == "mod"; }), members.end());
    Json routes, velocity;
    std::string error;
    preview::sound::parse("[{\"source\":\"env2\",\"target\":\"osc1.tablePos\",\"depth\":0.5},{\"source\":\"env3\",\"target\":\"osc1.detune\",\"depth\":-0.25}]", routes, error);
    preview::sound::parse("0", velocity, error);
    for (Json& c : d.find("corners")->items) {
      if (Json* r = c.find("routes")) *r = routes; else c.members.emplace_back("routes", routes);
      *c.find("params")->find("env2.velocity") = velocity;
    }
    const bool loads = g.load(preview::sound::text_of(d));
    Json back = parsed(document(g));
    std::string got;
    for (Json& r : back.find("mod")->find("routes")->items) got += r.find("source")->text + ">" + r.find("target")->text + " ";
    say("old save", loads && got.find("env2>osc1.tablePos") != std::string::npos && got.find("env3>osc1.detune") != std::string::npos && got.find("vel>env2>") == std::string::npos, "each corner's envelope routes become the table's", got);
  }
  // Damaged: refused whole.
  {
    Host h;
    put(h, preset(own.empty() ? 1 : own[0]));
    const std::string held = document(h);
    Json d = parsed(held);
    d.find("mod")->find("routes")->items.push_back(parsed("{\"source\":3}"));
    say("refused", !h.load(preview::sound::text_of(d)) && document(h) == held, "a route that is no route", "the sound is untouched");
  }
  effects(argc == 7 ? argv + 4 : nullptr);
  if (argc == 7) {
    open_factory(argv[1]);
    std::string what, text;
    // The same save in this build and in that one. comes_back can't tell: there every instance loses its table alike.
    const auto loaded = [&] { Host h; return h.load(text) ? piece(h, "", 0) : Audio{}; };
    {
      Host h;
      put(h, preset(2));
      h.activate();
      wire_up(h, false);
      text = document(h);
    }
    const Audio good = loaded(), again = loaded();
    open_factory(argv[2]);
    const Audio bad = loaded();
    say("save", same(good, again) && peak_of(good) > 0.001 && peak_of(bad) > 0.001 && !same(good, bad), "control: a build that takes the table from the bank",
        fmt("%.1f dB from this build's", apart_db(good, bad)));
    open_factory(argv[3]);
    say("blocks", !blocks_alike(1, false, what), "control: a build that ticks once a block", what);
  }
  std::printf(failures ? "mod probe: RED, %d failed\n" : "mod probe: GREEN\n", failures);
  return failures ? 1 : 0;
}
