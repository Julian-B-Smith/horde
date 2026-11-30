/*
 * clap_state_bench — the CLAP-level read of a restore, and the chunk that moves every value (B714 S2, ADR-418 stage A
 * review round 8).
 *
 *   clap_state_bench [--inactive] [--set-all [--away-from-default | --away-from <values>]] [--vst3-out <file>] [--info-out <file>] <path/to/x.clap> <state-chunk-file|-> [save-out] [values-out]
 *
 * Loads the built .clap bundle as a host does (dlopen of its executable, clap_entry, the factory, create_plugin, init),
 * activates it (44.1 kHz, 1 to 512 frames; --inactive: never), state-loads the chunk (`-`: none), then:
 *   --set-all  sends ONE params flush with an absolute value for every parameter but Preset (after the chunk's load),
 *              each apart from the AVOIDED value, and also, wherever its range has a value apart from all three, from
 *              what the instance reads and from its info default_value: the range's ends, quarters and middle, the
 *              farthest from what it reads first, a stepped one on a step. A save after it names every value the
 *              restore-order checks need to see move. Preset is left: a Preset value is a preset change, not an edit,
 *              and the checks move it by the chunk's own `preset N` line instead.
 *   The avoided value: what the instance reads (default); --away-from-default: the info default_value, what
 *   clap-wrapper's VST3 controller holds before a rescan (measured, round 8); --away-from <file>: the value an id=value
 *   file (this tool's own values-out) gives the id, e.g. what a fresh instance read, which the AU holds before a
 *   restore. The choice matters only where no value is apart from all three (a two-step parameter).
 * then reads params_get_value for every parameter in params_get_info order and prints
 *   `clap_state_bench: params <n> digest <FNV-1a 64 of the id=value lines> rescans <k>`,
 * k the values rescans the plug-in asked of this host, then writes state_save to save-out and the id=value lines (the
 * CLAP host value, %.17g) to values-out. The values are the CLAP-level truth the AU drive (tools/au_restore_bench.cpp)
 * is held to: an AU host reads them, as Float32, through the wrapper's parameter store.
 * --vst3-out (stage A review round 9): the same values as clap-wrapper's VST3 controller would hold them after a rescan,
 * one id=value line each (%.17g): Vst3Parameter::asVst3Value's own expression (libs/clap-wrapper/src/detail/vst3/
 * parameter.h: a stepped or enum parameter `floor(v - min) / float(stepCount)`, stepCount the range truncated to an
 * int32 as Vst3Parameter::create stores it; any other `(v - min) / (max - min)`), clamped to [0, 1] as the VST3 SDK's
 * Parameter::setNormalized clamps, so tools/vst3_restore_order_check.py compares the controller's read with the CLAP
 * plug-in's own values at the wrapper's precision.
 *
 * --info-out (stage A review round 10): every parameter's params_get_info as `<id> <flags> <min> <max> <name>` (flags
 * decimal, min and max %.17g), so tools/au_restore_order_check.py picks a continuous, a stepped and an enum parameter by
 * the plug-in's own declaration, not by a guess from the AU side.
 *
 * Asserts nothing: it prints, and exits nonzero only when the bundle could not be loaded or the plug-in not made, a
 * measurement that did not happen. tools/vst3_restore_order_check.py and tools/au_restore_order_check.py
 * (./verify full) read it. A host's main thread throughout, so every call here is one CLAP allows there; no process
 * call, so a restore's build never runs and what is read is what state_load left for the host to read.
 */
#include <clap/clap.h>
#include <dlfcn.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

int rescans = 0;
void host_rescan(const clap_host_t*, clap_param_rescan_flags flags) {
  if (flags & CLAP_PARAM_RESCAN_VALUES) ++rescans;
}
void host_clear(const clap_host_t*, clap_id, clap_param_clear_flags) {}
void host_request_flush(const clap_host_t*) {}
const clap_host_params_t kHostParams = {host_rescan, host_clear, host_request_flush};
const void* host_extension(const clap_host_t*, const char* id) {
  return std::strcmp(id, CLAP_EXT_PARAMS) == 0 ? &kHostParams : nullptr;
}
void host_noop(const clap_host_t*) {}
const clap_host_t kHost = {CLAP_VERSION, nullptr, "clap_state_bench", "", "", "1", host_extension, host_noop, host_noop, host_noop};

std::vector<clap_event_param_value_t> events;
std::uint32_t events_size(const clap_input_events_t*) { return std::uint32_t(events.size()); }
const clap_event_header_t* events_get(const clap_input_events_t*, std::uint32_t i) { return &events[i].header; }
bool out_push(const clap_output_events_t*, const clap_event_header_t*) { return true; }

struct MemIn {
  std::string data;
  std::size_t at = 0;
};
std::int64_t mem_read(const clap_istream_t* s, void* buffer, std::uint64_t size) {
  auto* m = static_cast<MemIn*>(s->ctx);
  const std::size_t take = std::min<std::size_t>(std::size_t(size), m->data.size() - m->at);
  std::memcpy(buffer, m->data.data() + m->at, take);
  m->at += take;
  return std::int64_t(take);
}
std::int64_t mem_write(const clap_ostream_t* s, const void* buffer, std::uint64_t size) {
  static_cast<std::string*>(s->ctx)->append(static_cast<const char*>(buffer), std::size_t(size));
  return std::int64_t(size);
}

bool write_file(const char* path, const std::string& text) {
  std::FILE* f = std::fopen(path, "wb");
  if (!f) return false;
  std::fwrite(text.data(), 1, text.size(), f);
  return std::fclose(f) == 0;
}

// The first candidate apart from `avoid`, `cur` and the info default; where none is, the first apart from `avoid`.
double moved(const clap_param_info_t& info, double cur, double avoid) {
  const double span = info.max_value - info.min_value;
  const double n = span > 0 ? (cur - info.min_value) / span : 0;
  // Farthest first, by distance alone: no threshold literal in the choice (tolerance_registry_check reads a float
  // literal in a comparison as a tolerance candidate, and this is none).
  std::vector<double> at = {0.0, 0.25, 0.5, 0.75, 1.0};
  std::stable_sort(at.begin(), at.end(), [n](double a, double b) { return std::fabs(a - n) > std::fabs(b - n); });
  std::vector<double> c;
  for (const double a : at) c.push_back((info.flags & CLAP_PARAM_IS_STEPPED) ? std::round(info.min_value + span * a) : info.min_value + span * a);
  for (const double v : c)
    if (v != avoid && v != cur && v != info.default_value) return v;
  for (const double v : c)
    if (v != avoid) return v;
  return c[0];
}

}  // namespace

int main(int argc, char** argv) {
  std::setvbuf(stdout, nullptr, _IONBF, 0);   // a plug-in that dies takes a buffered stdout with it
  bool inactive = false, set_all = false, away_from_default = false;
  const char* vst3_out = nullptr;
  const char* info_out = nullptr;   // --info-out: params_get_info, one line each
  std::vector<std::pair<unsigned, double>> away_from;   // --away-from's id=value lines
  for (; argc >= 2 && std::strncmp(argv[1], "--", 2) == 0; ++argv, --argc) {
    if (std::strcmp(argv[1], "--inactive") == 0) inactive = true;
    else if (std::strcmp(argv[1], "--set-all") == 0) set_all = true;
    else if (std::strcmp(argv[1], "--away-from-default") == 0) away_from_default = true;
    else if (std::strcmp(argv[1], "--vst3-out") == 0 && argc >= 3) { vst3_out = argv[2]; ++argv, --argc; }
    else if (std::strcmp(argv[1], "--info-out") == 0 && argc >= 3) { info_out = argv[2]; ++argv, --argc; }
    else if (std::strcmp(argv[1], "--away-from") == 0 && argc >= 3) {
      std::ifstream f(argv[2]);
      unsigned id = 0;
      double v = 0;
      char eq = 0;
      while (f >> id >> eq >> v) away_from.emplace_back(id, v);
      if (away_from.empty()) { std::printf("clap_state_bench: --away-from %s read no id=value line\n", argv[2]); return 2; }
      ++argv, --argc;
    }
    else { std::printf("clap_state_bench: unknown flag %s\n", argv[1]); return 2; }
  }
  if (argc < 3) {
    std::printf("usage: clap_state_bench [--inactive] [--set-all [--away-from-default | --away-from <values>]] [--vst3-out <file>] [--info-out <file>] <x.clap> <state-chunk-file|-> [save-out] [values-out]\n");
    return 2;
  }
  std::string binary = argv[1];
  while (binary.size() > 1 && binary.back() == '/') binary.pop_back();
  const std::string name = binary.substr(binary.rfind('/') + 1);
  binary += "/Contents/MacOS/" + name.substr(0, name.rfind('.'));
  void* library = dlopen(binary.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!library) { std::printf("clap_state_bench: dlopen: %s\n", dlerror()); return 1; }
  const auto* entry = static_cast<const clap_plugin_entry_t*>(dlsym(library, "clap_entry"));
  if (!entry || !entry->init(argv[1])) { std::printf("clap_state_bench: no clap_entry, or it refused\n"); return 1; }
  const auto* factory = static_cast<const clap_plugin_factory_t*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
  const clap_plugin_t* plugin = factory ? factory->create_plugin(factory, &kHost, factory->get_plugin_descriptor(factory, 0)->id) : nullptr;
  if (!plugin || !plugin->init(plugin)) { std::printf("clap_state_bench: the plug-in was not made\n"); return 1; }
  const auto* params = static_cast<const clap_plugin_params_t*>(plugin->get_extension(plugin, CLAP_EXT_PARAMS));
  const auto* state = static_cast<const clap_plugin_state_t*>(plugin->get_extension(plugin, CLAP_EXT_STATE));
  if (!params || !state) { std::printf("clap_state_bench: no params or state extension\n"); return 1; }
  if (inactive) std::printf("clap_state_bench: --inactive: never activated\n");
  else std::printf("clap_state_bench: activate -> %s\n", plugin->activate(plugin, 44100, 1, 512) ? "true" : "false");

  if (std::strcmp(argv[2], "-") != 0) {
    std::ifstream f(argv[2], std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    MemIn in{ss.str()};
    const clap_istream_t stream{&in, mem_read};
    const bool ok = state->load(plugin, &stream);
    std::printf("clap_state_bench: state_load(%zu bytes) -> %s\n", in.data.size(), ok ? "true" : "false");
  }

  const std::uint32_t n = params->count(plugin);
  if (set_all) {
    for (std::uint32_t i = 0; i < n; ++i) {
      clap_param_info_t info{};
      double cur = 0;
      if (!params->get_info(plugin, i, &info) || std::strcmp(info.name, "Preset") == 0 || !params->get_value(plugin, info.id, &cur)) continue;
      clap_event_param_value_t e{};
      e.header = {sizeof e, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0};
      e.param_id = info.id;
      e.note_id = e.port_index = e.channel = e.key = -1;
      double avoid = away_from_default ? info.default_value : cur;
      for (const auto& [id, v] : away_from)
        if (id == info.id) avoid = v;
      e.value = moved(info, cur, avoid);
      events.push_back(e);
    }
    const clap_input_events_t in{nullptr, events_size, events_get};
    const clap_output_events_t out{nullptr, out_push};
    params->flush(plugin, &in, &out);
    std::printf("clap_state_bench: --set-all: one flush moving %zu of %u values\n", events.size(), n);
  }

  std::string lines, vst3_lines, info_lines;
  for (std::uint32_t i = 0; i < n; ++i) {
    clap_param_info_t info{};
    double v = NAN;
    if (!params->get_info(plugin, i, &info)) continue;
    if (!params->get_value(plugin, info.id, &v)) v = NAN;
    char buf[64];
    char ibuf[192];
    std::snprintf(ibuf, sizeof ibuf, "%u %u %.17g %.17g %s\n", unsigned(info.id), unsigned(info.flags), info.min_value,
                  info.max_value, info.name);
    info_lines += ibuf;
    std::snprintf(buf, sizeof buf, "%u=%.17g\n", unsigned(info.id), v);
    lines += buf;
    // clap-wrapper's VST3 normalisation, expression for expression (see --vst3-out above).
    const std::int32_t steps = std::int32_t(info.max_value - info.min_value);
    double norm = (info.flags & (CLAP_PARAM_IS_STEPPED | CLAP_PARAM_IS_ENUM)) && steps > 0
                      ? std::floor(v - info.min_value) / float(steps)
                      : (v - info.min_value) / (info.max_value - info.min_value);
    norm = std::clamp(norm, 0.0, 1.0);   // the VST3 SDK's Parameter::setNormalized clamps to [0, 1] (a NaN passes, as there)
    std::snprintf(buf, sizeof buf, "%u=%.17g\n", unsigned(info.id) & 0x7FFFFFFFu, norm);
    vst3_lines += buf;
  }
  if (info_out && !write_file(info_out, info_lines)) { std::printf("clap_state_bench: could not write %s\n", info_out); return 1; }
  if (vst3_out && !write_file(vst3_out, vst3_lines)) { std::printf("clap_state_bench: could not write %s\n", vst3_out); return 1; }
  std::uint64_t h = 1469598103934665603ull;   // FNV-1a 64, as vst3_save_bench's
  for (const unsigned char c : lines) h = (h ^ c) * 1099511628211ull;
  std::printf("clap_state_bench: params %u digest %016llx rescans %d\n", n, static_cast<unsigned long long>(h), rescans);

  if (argc >= 4) {
    std::string saved;
    const clap_ostream_t stream{&saved, mem_write};
    const bool ok = state->save(plugin, &stream);
    std::printf("clap_state_bench: state_save -> %s, %zu bytes\n", ok ? "true" : "false", saved.size());
    if (ok && !write_file(argv[3], saved)) { std::printf("clap_state_bench: could not write %s\n", argv[3]); return 1; }
  }
  if (argc >= 5 && !write_file(argv[4], lines)) { std::printf("clap_state_bench: could not write %s\n", argv[4]); return 1; }
  if (!inactive) plugin->deactivate(plugin);
  plugin->destroy(plugin);
  entry->deinit();
  return 0;
}
