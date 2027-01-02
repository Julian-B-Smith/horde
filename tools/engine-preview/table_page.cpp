// The page's wavetable viewer on the engine (tables.h). GUI 3 draws the viewer and each corner's table already and takes a
// host for them (GUI3_WT.bind); its own data has no row for them yet (ENGINE-NEEDS GN-68), so its adapter refuses their
// keys. This speaks for those four rows alone, through the same two names the page's adapter uses, and by its rules: an
// edit goes into its corner, and into the engine too when the morph is off and that corner is the one heard.
//
// It also stands between the page's Unison, 1 to 9 (ADR-381), and an engine whose row still runs to 16: both number a
// count as a share of their own range, so unconverted the page's 7 played as 12. A count above 9 shows as 9.
#include <cmath>
#include <cstdio>
#include <vector>

#include "tables.h"

namespace preview::tables {

#ifndef HORDE_HAS_TABLES
std::string page_script() { return {}; }
#else

namespace {
constexpr int kPoints = 256, kPartials = 120;   // a picture's worth: more partials than this is less than a pixel

// Every frame of every table as whole numbers -127 to 127, from the spectra the engine plays.
std::string frames_json() {
  std::vector<double> c(kPoints), s(kPoints);
  for (int i = 0; i < kPoints; ++i) c[std::size_t(i)] = std::cos(2 * M_PI * i / kPoints), s[std::size_t(i)] = std::sin(2 * M_PI * i / kPoints);
  const wt::SharedTables& set = wt::SharedTables::get();
  std::string out = "[";
  for (int t = 0; t < set.count(); ++t) {
    out += std::string(t ? "," : "") + "{\"name\":\"" + set[t].name + "\",\"frames\":[";
    bool first = true;
    for (const auto& frame : set[t].spectra->frames) {
      std::vector<double> x(kPoints);
      double peak = 1e-9;
      for (int i = 0; i < kPoints; ++i) {
        for (int h = 1; h <= kPartials; ++h) {
          const auto& a = frame[std::size_t(h - 1)];
          const std::size_t at = std::size_t(h * i % kPoints);
          x[std::size_t(i)] += double(a.re) * c[at] + double(a.im) * s[at];
        }
        peak = std::max(peak, std::fabs(x[std::size_t(i)]));
      }
      out += first ? "[" : ",[";
      first = false;
      for (int i = 0; i < kPoints; ++i) out += (i ? "," : "") + std::to_string(std::lround(127 * x[std::size_t(i)] / peak));
      out += ']';
    }
    out += "]}";
  }
  return out + "]";
}

constexpr const char* kScript = R"JS(
(function () {
  'use strict';
  var STEPS = 63, sent = 0, native = window.hordeNativeSend;
  var tables = [{ id: '0', name: 'None', frames: [new Float32Array(FRAMES[0].frames[0].length)] }].concat(FRAMES.map(function (t, i) {
    return { id: String(i + 1), name: t.name, frames: t.frames.map(function (f) { return Float32Array.from(f, function (x) { return x / 127; }); }) };
  }));
  // The members a value means, the same number in the other range. Each oscillator's page range is its row's own, so the
  // three are treated alike even while the page gives one of them another range (its osc3 ran to 16 when this was written).
  var range = {};
  function steps(k) {
    if (!range[k]) { var r = (window.GUI3_DATA && window.GUI3_DATA.params || []).filter(function (q) { return q.key === k; })[0]; if (!r || !r.n) return PAGE_UNISON; range[k] = r.n; }
    return range[k];
  }
  function counts(v, toEngine) {
    var any = false;
    ['osc1.unison', 'osc2.unison', 'osc3.unison'].forEach(function (k) {
      var from = toEngine ? steps(k) : UNISON, to = toEngine ? UNISON : steps(k);
      if (v && typeof v[k] === 'number' && from !== to) { v[k] = Math.min(Math.round(v[k] * (from - 1)), to - 1) / (to - 1); any = true; }
    });
    return any;
  }
  // Every message is numbered; the bridge answers with the last number it applied, so these reuse the page's latest.
  window.hordeNativeSend = function (text) {
    var out = text;
    try {
      var m = typeof text === 'string' ? JSON.parse(text) : text;
      sent = Math.max(sent, +m.seq || 0);
      if (m.type === 'morph') settings(m.settings);
      if (m.type === 'position') pad.x = m.x, pad.y = m.y;
      if (m.type === 'morph' || m.type === 'position') pad.own = performance.now() + 400;
      if (m.values && counts(m.values, true)) out = JSON.stringify(m);
    } catch (e) {}
    return native(out);
  };
  function tell(m) { m.seq = sent; native(JSON.stringify(m)); }
  function clamp01(x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
  var KEYS = ['osc1.table', 'osc1.tablePos', 'osc2.table', 'osc2.tablePos', 'osc3.table', 'osc3.tablePos'];
  var corner = [0, 1, 2, 3].map(function () { return {}; }), own = {}, later = {}, touching = null, armed = false;
  // The morph as the page last set it or the plug-in last said it: the page keeps its own to itself inside the plug-in.
  var pad = { on: false, audible: 0, x: 0, y: 0, own: 0 };
  function settings(v) {
    if (!v) return;
    if ('morph.on' in v) pad.on = v['morph.on'] >= 0.5;
    if ('morph.audible' in v) pad.audible = Math.round(v['morph.audible'] * 3);
  }
  function weights() {
    if (!pad.on) return [0, 1, 2, 3].map(function (c) { return c === pad.audible ? 1 : 0; });
    return [(1 - pad.x) * (1 - pad.y), pad.x * (1 - pad.y), (1 - pad.x) * pad.y, pad.x * pad.y];
  }
  KEYS.forEach(function (k) { corner.forEach(function (c) { c[k] = 0; }); });
  // A frame already on its way when a value was edited here still carries the old one: for a moment after an edit what
  // arrives is kept back, and then the last of it is taken, so a slow frame never pulls a drag back and automation wins.
  function take(c, k, v) {
    var id = c + k;
    if (own[id] > performance.now()) later[id] = [c, k, v]; else { corner[c][k] = v; delete later[id]; }
  }
  function onFrame(f) {
    var now = performance.now();
    Object.keys(later).forEach(function (id) { var l = later[id]; if (!(own[id] > now)) { corner[l[0]][l[1]] = l[2]; delete later[id]; } });
    if (f && f.morph && !(pad.own > now)) { settings(f.morph.settings); if (typeof f.morph.x === 'number') pad.x = f.morph.x, pad.y = f.morph.y; }
    var cs = f && f.morph && f.morph.corners;
    if (cs) cs.forEach(function (c, i) { KEYS.forEach(function (k) { if (typeof c[k] === 'number') take(i, k, c[k]); }); });
    if (f && f.params && !pad.on) KEYS.forEach(function (k) { if (typeof f.params[k] === 'number') take(pad.audible, k, f.params[k]); });
  }
  function put(c, k, v) {
    var vals = {}; vals[k] = v;
    corner[c][k] = v; own[c + k] = performance.now() + 400; delete later[c + k];
    if (!pad.on && c === pad.audible) tell({ type: 'set', values: vals });   // first, so the host hears it as the row's own move
    tell({ type: 'corner', index: c, values: vals });
  }
  function heaviest() { var w = weights(), b = 0; for (var i = 1; i < 4; i++) if (w[i] > w[b]) b = i; return b; }
  function key(o, name) { return 'osc' + (o + 1) + '.' + name; }
  function position(o) {
    var k = key(o, 'tablePos');
    return weights().reduce(function (sum, w, i) { return sum + w * corner[i][k]; }, 0);
  }
  document.addEventListener('DOMContentLoaded', function () {
    if (!window.GUI3_WT || !window.GUI3_WT.bind) return;
    var pass = window.hordeNativeSnapshot;
    window.hordeNativeSnapshot = function (f) {
      if (f) { counts(f.params); if (f.morph) { (f.morph.corners || []).concat(f.morph.heard || []).forEach(function (v) { counts(v); }); } }
      pass(f); onFrame(f);
    };
    window.GUI3_WT.bind({
      name: 'None plays a sine. Sync ratio and Bend are not built yet',
      tables: function () { return tables; },
      corners: function (o) { return corner.map(function (c) { return String(Math.min(Math.round(c[key(o, 'table')] * STEPS), tables.length - 1)); }); },
      onTable: function (o, c, id) { put(c, key(o, 'table'), (+id) / STEPS); },
      read: function (o, name) { return name === 'frame' ? position(o) : name === 'bend' ? 0.5 : 0; },
      onParam: function (o, name, x) {
        if (name !== 'frame') return;
        var k = key(o, 'tablePos');
        if (armed && touching !== k) { touching = k; tell({ type: 'gesture', key: k, phase: 'begin' }); }
        put(heaviest(), k, clamp01(x));
      },
      modulated: position,
      weights: weights,
      begin: function () { armed = true; },
      end: function () { armed = false; if (touching) tell({ type: 'gesture', key: touching, phase: 'end' }); touching = null; }
    });
  });
})();
)JS";
}  // namespace

std::string page_script() {
  static const std::string script = [] {
    std::string text = kScript;
    // The frames go inside the function: nothing the page can see is named by them.
    const std::string at = "'use strict';";
    text.insert(text.find(at) + at.size(), "\n  var PAGE_UNISON = " + std::to_string(kPageUnison) + ", UNISON = " + std::to_string(horde::find_param("osc1.unison")->steps) +
                                                ";\n  var FRAMES = " + frames_json() + ";");
    return text;
  }();
  return script;
}
#endif

}  // namespace preview::tables
