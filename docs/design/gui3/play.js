/* THE 1.0 PAGE (ADR-439; the scope the human approved, 2026-12-31). Loaded after shell-data.js, before the device and the shell.
   Inside the plug-in (the bridge binds `hordeNativeSend` before the page loads) this rewrites GUI3_DATA, so the shell builds the 1.0
   instrument: three oscillators with tables, two filters, glide, four LFOs, eight macros and the effects, and none of the controls the
   scope bakes or removes. Outside the plug-in nothing here runs, and the page stays the design page its own checks read.

   A baked or removed row stays in `params`, marked `baked`: a stored value still sounds and the pictures may read it, but no page
   mounts it, no route may target it and randomize never draws it. A row this page names that an older shell may lack is `optional`,
   so the page still loads there. The key names live here because the shell names no parameter (tools/gen_gui3_controls.py). */
(function (root) {
  'use strict';
  var D = root.GUI3_DATA, R = root.HORDE_PLAY_ROWS, P = root.HORDE_PLAY = { on: !!(root.hordeNativeSend && D && R) };
  if (!P.on) return;
  var clone = function (o) { return JSON.parse(JSON.stringify(o)); };
  var OSCS = ['osc1', 'osc2', 'osc3'], keep = Object.create(null), byKey = Object.create(null);
  R.keep.forEach(function (k) { keep[k] = true; });

  // ---- rows ----
  D.params = D.params.filter(function (r) { return r.target === 'engine' || r.target === 'resolver'; });   // the mock rack's and Arp's rows have nothing behind them here
  D.params.forEach(function (r) { byKey[r.key] = r; });
  function add(r) { if (!byKey[r.key]) { D.params.push(r); byKey[r.key] = r; } return byKey[r.key]; }
  function row(key, label, o) {   // a row in shell-data.js's own shape
    var step = !!o.n, d = step ? (o.n > 1 ? o.d / (o.n - 1) : 0) : o.d;
    return add({ key: key, label: label, block: key.split('.')[0], 'class': o['class'] || (step ? 'S' : 'M'), target: 'engine', host: true, reserved: false, rate: 'C', optional: true,
      law: step ? 'step' : o.law || 'lin', lo: o.lo === undefined ? 0 : o.lo, hi: step ? (o.lo || 0) + o.n - 1 : o.hi, n: step ? o.n : undefined, options: o.options || null, neg_inf: false,
      default_v: d, default_index: step ? o.d : undefined, default_x: step ? undefined : o.x, default_text: '', unit: o.unit || '', pv: !step && !!o.route,
      label_declared: true, law_declared: true, range_text: '', section: null, see: null, source: 'the plug-in', spec: '', desc_source: 'spec', order: 9000 + D.params.length });
  }
  var BLADE_ONLY = /^osc1\.(baseWave|quantize|stacking|upperHears|collisionPitch|collisionBite|blade\d\..*)$/;
  D.params.slice().forEach(function (r) {
    if (!/^osc1\./.test(r.key) && r.key !== 'mix.osc1' || BLADE_ONLY.test(r.key)) return;
    var c = clone(r); c.key = r.key.replace('osc1', 'osc3'); c.block = r.block === 'osc1' ? 'osc3' : r.block; c.optional = true; c.label = r.label.replace('Osc 1', 'Osc 3').replace('osc 1', 'osc 3');
    if (c.key === 'osc3.on') { c.default_index = c.options.indexOf('off'); c.default_v = c.default_index / (c.n - 1); c.default_text = 'off'; }
    if (c.key === 'osc3.unison') { c.hi = 16; c.n = 16; c.default_v = c.default_index / 15; }   // the engine's own range; the shell converts the other two to this page's
    add(c);
  });
  var TABLES = ['None', 'Sine to saw', 'Pulse width', 'Vowel', 'Hard sync', 'FM', 'Fold', 'Comb', 'Organ', 'Basic shapes'];
  var SENDS = [['toFilter1', 'To filter 1', 1], ['toFilter2', 'To filter 2', 0], ['toOut', 'To out', 0]];
  OSCS.forEach(function (o) {
    row(o + '.table', 'Table', { n: 64, d: 0, options: TABLES });
    row(o + '.tablePos', 'Position', { hi: 1, d: 0, x: 0, unit: '%', route: true });
    row(o + '.tableSpread', 'Spread', { lo: -1, hi: 1, d: .5, x: 0, unit: '±', route: true });
    row(o + '.tableLaw', 'Blend', { n: 2, d: 0, options: ['linear', 'spectral log'] });
    row(o + '.wt.sync', 'Sync', { law: 'log', lo: 1, hi: 16, d: 0, x: 1, unit: '×', route: true });
    row(o + '.wt.syncSoft', 'Sync softness', { hi: 1, d: 0, x: 0, unit: '%', route: true });
    row(o + '.wt.asym', 'Asymmetry', { lo: -1, hi: 1, d: .5, x: 0, unit: '±', route: true });
    row(o + '.wt.bend', 'Bend', { lo: -1, hi: 1, d: .5, x: 0, unit: '±', route: true });
  });
  OSCS.concat(['sub', 'noise']).forEach(function (o) { SENDS.forEach(function (s) { row(o + '.' + s[0], s[1], { hi: 1, d: s[2], x: s[2], unit: '%', route: true }); }); });
  [1, 2].forEach(function (n) {
    var f = 'filter' + n + '.';
    row(f + 'type', 'Type', { n: 16, d: 0, options: ['Off', 'LP', 'BP', 'HP', 'Notch', 'Peak'] });
    row(f + 'cutoff', 'Cutoff', { law: 'log', lo: 20, hi: 20000, d: Math.log(50) / Math.log(1000), x: 1000, unit: 'Hz', route: true });
    row(f + 'resonance', 'Resonance', { hi: 1, d: 0, x: 0, unit: '%', route: true });
    row(f + 'keytrack', 'Keytrack', { hi: 1, d: 0, x: 0, unit: '%', route: true });
  });
  row('filter.order', 'Order', { n: 3, d: 0, options: ['1 into 2', 'parallel', '2 into 1'] });
  // the plug-in's own rows: glide, macros and effects hold one value; an LFO's rows hold four
  var WORD = { inGain: 'Input', outGain: 'Output', erSend: 'Early send', erSize: 'Early size', erDecay: 'Early decay', envelop: 'Envelop', tailDecorr: 'Tail width', mixTimeMs: 'Mix time', 'dry/wet': 'Dry/wet', preDelay: 'Pre-delay', lowCut: 'Low cut',
    modDepth: 'Mod depth', modRate: 'Mod rate', bassMono: 'Bass mono', inHP: 'Input low cut', inLP: 'Input high cut', spinDepth: 'Spin depth', spinRate: 'Spin rate', preGain: 'Pre gain', postGain: 'Post gain', delayMotion: 'Delay motion', glideTime: 'Glide time', autogain: 'Auto gain' };
  function nice(label, head) { var t = head && label.indexOf(head + ' ') === 0 ? label.slice(head.length + 1) : label; t = WORD[t] || t; return t.charAt(0).toUpperCase() + t.slice(1); }
  // the list gives LFO 1's rows once, for all four
  [2, 3, 4].forEach(function (n) { R.rows.filter(function (q) { return /^lfo1\./.test(q.key); }).forEach(function (q) { var c = clone(q); c.key = q.key.replace('lfo1', 'lfo' + n); c.label = q.label.replace('LFO 1', 'LFO ' + n); R.rows.push(c); }); });
  R.rows.forEach(function (q) {
    var fx = /^fx\/(\d+)\//.exec(q.key), lfo = /^lfo(\d)\./.exec(q.key), slot = fx && R.slots.filter(function (s) { return s.slot === +fx[1]; })[0];
    var opts = q.options && q.options.length === 2 && q.options.join().toLowerCase() === 'off,on' ? ['off', 'on'] : q.options;
    var cut = q.law === 'io-cut';   // the rack plays a cut-only gain straight across its range, 0 dB at the top; the shell's law has 0 dB at the middle, so a reset would have turned it down 12 dB
    var r = row(q.key, slot ? nice(q.label, slot.name) : lfo ? nice(q.label, 'LFO ' + lfo[1]) : q.label, { law: cut ? 'lin' : q.law, lo: q.lo, hi: q.hi, n: q.n, d: cut ? (q.x - q.lo) / (q.hi - q.lo) : q.d, x: q.x, unit: q.unit, options: opts, route: q.route, 'class': lfo ? undefined : 'D' });
    r.block = slot ? slot.name : lfo ? 'lfo' + lfo[1] : r.block;
  });
  R.slots.forEach(function (s) { var r = row('fx/' + s.slot + '.on', s.name + ' on', { n: 2, d: s.on ? 1 : 0, options: ['off', 'on'], 'class': 'D' }); r.block = s.name; });

  // ---- the scope: what isn't kept has no control, no route and no draw ----
  (R.blades || []).forEach(function (k) { if (byKey[k]) byKey[k].gone = true; });   // the 1.0 engine has no such row, so nothing is ever sent for it
  D.params.forEach(function (r) {
    if (r.target !== 'engine' || keep[r.key] || /^(glide\.|lfo\d\.|macro\d$|fx\/)/.test(r.key)) return;
    r.baked = true; r.pv = false; r.optional = true;
  });
  OSCS.concat(['sub', 'noise']).forEach(function (o) { var r = byKey[o + '.env']; if (r && r.options) r.options = r.options.filter(function (t) { return t !== 'ENV 4'; }); });   // ENV 4 is baked; `n` keeps the row's own spacing

  // ---- pages ----
  function widget(r) {
    if (!r.n) return 'knob';
    if (!r.options) return r.n > 40 ? 'stepper' : 'select';
    if (r.options.length === 2 && r.options.indexOf('on') >= 0 && r.options.indexOf('off') >= 0) return 'toggle';
    return r.options.length <= 6 && r.options.join('').length <= 26 ? 'pills' : 'select';
  }
  function ctl(key, o) {
    var r = byKey[key]; if (!r) throw new Error('the 1.0 page names a row it doesn’t have: ' + key);
    var c = { key: key, abbr: r.label.length <= 9 ? r.label : r.label.split(' ')[0].slice(0, 9), advanced: false, follow: null, live: null, override: null, role: null, short: null, size: null, sub: null, widget: widget(r) };
    for (var k in o || {}) c[k] = o[k];
    return c;
  }
  function group(pid, id, title, controls, o) {
    var g = { controls: controls, fold: false, follow: null, id: pid + '/' + id, master: false, matrix: null, minimized: false, num: null, rule: null, screen: null, side: false, source: null, strip: null, tag: null, title: title, titlePower: false, viz: null };
    for (var k in o || {}) g[k] = o[k];
    return g;
  }
  function newPage(id, label, note, groups, o) {
    var p = { cite: null, deck: null, dense: true, form: null, grid: true, groups: groups, id: id, label: label, note: note, panel: null, power: null, status: 'designed', viz: null };
    for (var k in o || {}) p[k] = o[k];
    return p;
  }
  var ROOMY = { grid: false, dense: false };   // full-size controls on cards: these pages have few enough
  var page = function (id) { return D.pages.filter(function (p) { return p.id === id; })[0]; };
  D.pages = D.pages.filter(function (p) { return ['arp', 'ledger', 'history', 'mix', 'fx', 'filters'].indexOf(p.id) < 0; });
  D.pages.forEach(function (p) {
    p.groups = p.groups.filter(function (g) { return !/\/(blade-\d|env-4)$/.test(g.id); });
    p.groups.forEach(function (g) {
      g.controls = g.controls.filter(function (c) { return byKey[c.key] && !byKey[c.key].baked; });
      g.controls.forEach(function (c) { if (/baked/.test(liveWord(c.live))) c.live = null; });
      g.fold = false; g.matrix = null;
    });
    p.groups = p.groups.filter(function (g) { return g.controls.length; });
  });
  function liveWord(c) {   // a condition on a baked row can't be met by hand, so it no longer hides a kept control
    if (!c) return ''; if (c.all || c.any) return (c.all || c.any).map(liveWord).join();
    return byKey[c.key] && !byKey[c.key].baked ? '' : 'baked';
  }
  function wavetable(pid, o) {
    var k = function (s, x) { return ctl(o + '.' + s, x); };
    return group(pid, 'wavetable', 'Wavetable', [k('table', { sub: 'Table' }), k('tablePos', { sub: 'Table', abbr: 'Pos' }), k('tableSpread', { sub: 'Table', abbr: 'Sprd', live: { key: o + '.tableLaw', is: ['linear'] } }), k('tableLaw', { sub: 'Table' }),
      k('wt.sync', { sub: 'Shape' }), k('wt.syncSoft', { sub: 'Shape', abbr: 'Soft' }), k('wt.asym', { sub: 'Shape', abbr: 'Asym' }), k('wt.bend', { sub: 'Shape' })]);
  }
  var toThree = function (o) { return JSON.parse(JSON.stringify(o).split('osc1').join('osc3').split('osc-1').join('osc-3').split('Osc 1').join('Osc 3')); };
  var PLAIN = { osc1: 'Oscillator 1', osc2: 'Oscillator 2', osc3: 'Oscillator 3' };
  ['osc1', 'osc2'].forEach(function (o) { page(o).groups.splice(1, 0, wavetable(o, o)); });
  D.pages.splice(D.pages.indexOf(page('osc2')) + 1, 0, toThree(page('osc1')));
  OSCS.forEach(function (o) { page(o).note = PLAIN[o] + ': a swarm of voices reading a wavetable'; page(o).cite = null; });
  var dash = page('dashboard'), d1 = dash.groups.filter(function (g) { return g.source === 'osc1' || /osc-1$/.test(g.id); })[0];
  if (d1) dash.groups.splice(2, 0, toThree(d1));
  dash.groups.forEach(function (g) { var o = g.source; g.controls = g.controls.filter(function (c) { return c.sub !== 'Stages'; });   // the envelope's picture is the card's stages: its handles drag
    if (byKey[o + '.tablePos']) g.controls.push(ctl(o + '.tablePos', { size: 'utility' })); });

  D.pages.push(newPage('filters', 'Filters', 'Two filters for each voice; every source picks where it goes on its own page', [1, 2].map(function (n) {
    var f = 'filter' + n + '.';
    return group('filters', 'filter-' + n, 'Filter ' + n, [ctl(f + 'type'), ctl(f + 'cutoff'), ctl(f + 'resonance', { abbr: 'Res' }), ctl(f + 'keytrack')]);
  }).concat([group('filters', 'order', 'Order', [ctl('filter.order')])]), ROOMY));

  var is = function (k) { return { key: 'glide.law', is: [].slice.call(arguments) }; }, moving = { key: 'glide.law', not: ['off'] }, grid = { key: 'glide.quantize', not: ['off'] };
  D.pages.push(newPage('glide', 'Glide', 'How a note moves to the next one', [
    group('glide', 'glide', 'Glide', [ctl('glide.law', { widget: 'pills' }), ctl('glide.time', { live: is('time') }), ctl('glide.rate', { live: is('rate') }), ctl('glide.lag', { live: is('lag') }),
      ctl('glide.spring', { live: is('spring') }), ctl('glide.damping', { live: is('spring') }), ctl('glide.distance', { live: is('spring') }), ctl('glide.from', { live: moving }), ctl('glide.chord', { live: moving })]),
    group('glide', 'scale', 'Scale', [ctl('glide.quantize'), ctl('glide.scale', { live: { key: 'glide.quantize', is: ['scale'] } }), ctl('glide.root', { live: { key: 'glide.quantize', is: ['scale'] } }), ctl('glide.hysteresis', { live: grid }), ctl('glide.stepTime', { live: grid })]),
    group('glide', 'bend', 'Pitch wheel', [ctl('glide.bendRange', { abbr: 'Range', size: 'utility' })])], ROOMY));

  // Mix: one group a source, all of them the plug-in's own rows
  D.pages.push(newPage('mix', 'Mix', 'Every source’s level, and the output', OSCS.concat(['sub', 'noise']).map(function (o, i) {
    return group('mix', o, ['Osc 1', 'Osc 2', 'Osc 3', 'Sub', 'Noise'][i], [ctl(o + '.on', { role: 'power' }), ctl('mix.' + o, { abbr: 'Level', size: 'utility' }), ctl(o + '.pan', { abbr: 'Pan', size: 'utility' }), ctl(o + '.mute', { abbr: 'Mute' }), ctl(o + '.solo', { abbr: 'Solo' })]);
  }).concat([group('mix', 'out', 'Output', [ctl('out.level', { abbr: 'Level', size: 'utility' })])]), ROOMY));

  // The corner that switches and menus take is Quantum's pick under every law, so these three are never idle
  page('morph').groups.forEach(function (g) { g.controls.forEach(function (c) { if (/^morph\.(temperature|cohesion|seed)$/.test(c.key)) c.live = null; }); });
  // Mod: ENV 2 and 3 are there already; the four LFOs join them
  var mod = page('mod');
  mod.note = 'Envelopes, LFOs, and what each one moves'; dash.note = 'One card a source: its switch, its picture and the knobs you reach for first';
  D.pages.forEach(function (p) { p.cite = null; p.groups.forEach(function (g) { if (/[A-Z]-?\d|D\.2/.test(g.tag || '')) g.tag = null; });   // a section's tag named its spec clause
     if (p.id === 'morph') p.note = 'Four corners, one pad: each corner is a whole sound, and the pad moves between them'; if (p.id === 'random') p.note = 'New sounds from this one, as far as you let them go';
    var said = { main: 'The morph pad, the macros, and the controls you reach for first', sub: 'One plain low note under the rest', noise: 'Noise, from a rumble to a hiss, with three ways to shape it', settings: 'How the instrument runs. Choosing a factory sound sets Polyphony and Quality to that sound’s values' }[p.id]; if (said) p.note = said; });
  [1, 2, 3, 4].forEach(function (n) {
    var f = 'lfo' + n + '.', when = function (k) { return { key: f + k, is: ['on'] }; };
    mod.groups.push(group('mod', 'lfo-' + n, 'LFO ' + n, R.rows.filter(function (q) { return q.key.indexOf(f) === 0; }).map(function (q) {
      var s = q.key.slice(f.length), free = { key: f + 'sync', is: ['off'] };
      return ctl(q.key, { live: s === 'rate' ? free : /^(division|triplet|dotted)$/.test(s) ? when('sync') : null });
    })));
    if (D.bank && D.bank.controls) D.bank.controls['lfo' + n] = ['rate', 'smooth', 'phase'].filter(function (s) { return byKey[f + s]; }).map(function (s) { return { key: f + s, live: null, override: null, widget: 'knob' }; });
  });
  if (D.bank && D.bank.controls) { delete D.bank.controls.env4; Object.keys(D.bank.controls).forEach(function (b) { if (Array.isArray(D.bank.controls[b])) D.bank.controls[b] = D.bank.controls[b].filter(function (c) { return byKey[c.key] && !byKey[c.key].baked; }); }); }

  /* Effects: a card a slot, in the order the rack runs them (`chain`; the Limiter is last). The face is the few knobs you reach for; everything else is behind the card's More. */
  var FACE = { 1: ['fxfilter.mode', 'fxfilter.cutoff', 'fxfilter.resonance', 'fxfilter.mix'], 2: ['verb.size', 'verb.decay', 'verb.damp', 'verb.mix'], 3: ['lim.ceiling', 'io.inGain'],
    4: ['time.mode', 'time.ms', 'time.div', 'fb.amount', 'mix'], 5: ['drive.curve', 'drive.amount', 'drive.shape', 'drive.mix'], 6: ['eq.b1.gain', 'eq.b2.gain', 'eq.b3.gain', 'eq.b4.gain', 'eq.b5.gain', 'eq.b6.gain'],
    7: ['mangle.mode', 'mangle.poverty', 'mangle.character', 'mangle.mix'], 8: ['comp.thr', 'comp.ratio', 'comp.atk', 'comp.rel', 'comp.makeup'],
    9: ['sluice.patch', 'sluice.x', 'sluice.y', 'sluice.dryWet', 'sluice.width', 'sluice.time', 'sluice.tune'] };
  var SHORT = { 'sluice.dryWet': 'D/W', 'sluice.width': 'Wid' };   // beside the pad the knobs are small, their names over them
  P.pads = { sluice: ['fx/9/sluice.x', 'fx/9/sluice.y'] };   // a module with a pad of its own: its two rows, Y downward as on horde's pad
  D.pages.push(newPage('fx', 'FX', 'The effects run in this order, left to right and down; the Limiter is always last', R.slots.slice().sort(function (a, b) { return a.chain - b.chain; }).map(function (s) {
    var pre = 'fx/' + s.slot + '/', all = R.rows.filter(function (q) { return q.key.indexOf(pre) === 0; }).map(function (q) { return q.key; }), face = FACE[s.slot].map(function (k) { return pre + k; });
    return group('fx', s.module, s.name, [ctl('fx/' + s.slot + '.on', { role: 'power' })].concat(face.map(function (k) { return ctl(k, byKey[k].options && (s.late || byKey[k].options.length > 2) ? { widget: 'select' } : SHORT[k.slice(pre.length)] ? { abbr: SHORT[k.slice(pre.length)] } : {}); }), all.filter(function (k) { return face.indexOf(k) < 0; }).map(function (k) { return ctl(k, { advanced: true }); })));
  }), { grid: false, dense: false, panel: 'effects' }));

  // Main's deck: the same rows again, as second faces
  var rowsOf = function (o) { return [[o + '.on', o + '.table', o + '.tablePos', o + '.tableSpread'], [o + '.unison', o + '.detune', o + '.coupling', o + '.wt.sync', o + '.wt.bend']]; }, deck = page('main').deck;
  deck.tabs = OSCS.map(function (o, i) { return { id: o, label: 'Osc ' + (i + 1), source: o, rows: rowsOf(o) }; }).concat([
    { id: 'sub', label: 'Sub', source: 'sub', rows: [['sub.on', 'sub.wave', 'sub.octave'], ['sub.tone', 'sub.drive', 'sub.pan']] },
    { id: 'noise', label: 'Noise', source: 'noise', rows: [['noise.on', 'noise.resonator', 'noise.whisper', 'noise.wind'], ['noise.colour', 'noise.feedback', 'noise.vowel', 'noise.gust', 'noise.pan']] },
    { id: 'filter', label: 'Filter', source: 'filters', rows: [['filter1.type', 'filter1.cutoff', 'filter1.resonance'], ['filter2.type', 'filter2.cutoff', 'filter2.resonance'], ['filter.order']] },
    { id: 'glide', label: 'Glide', source: 'glide', rows: [['glide.law', 'glide.from'], ['glide.time', 'glide.rate', 'glide.lag', 'glide.spring', 'glide.damping', 'glide.bendRange']] }]).concat(deck.tabs.filter(function (t) { return t.group; }));
  deck.head = deck.head.filter(function (k) { return byKey[k] && !byKey[k].baked; });
  D.nav = [['main', 'Main', ['main']], ['osc', 'Osc', ['dashboard', 'osc1', 'osc2', 'osc3', 'sub', 'noise', 'filters']], ['glide', 'Glide', ['glide']], ['fx', 'FX', ['fx']], ['mod', 'Mod', ['mod']], ['morph', 'Morph', ['morph']],
    ['random', 'Random', ['random']], ['mix', 'Mix', ['mix']], ['set', 'Set', ['settings']]].map(function (g) { return { id: g[0], label: g[1], pages: g[2] }; });

  // ---- the plug-in's modulation sources, by the ids its messages use ----
  D.modSources = [1, 2, 3].map(function (n) { return { id: 'env' + n, name: 'ENV ' + n, kind: 'env' }; }).concat([1, 2, 3, 4].map(function (n) { return { id: 'lfo' + n, name: 'LFO ' + n, kind: 'lfo', pol: 'bi' }; }),
    [['vel', 'Velocity'], ['key', 'Key'], ['pressure', 'Pressure'], ['mpe.pressure', 'MPE pressure'], ['mpe.slide', 'MPE slide'], ['mpe.bend', 'MPE bend'], ['mpe.lift', 'MPE lift'], ['random', 'Random'], ['wheel', 'Mod wheel'], ['bend', 'Pitch bend']].map(function (q) { return { id: q[0], name: q[1], kind: 'engine' }; }),
    ['Tone', 'Space', 'Time', 'Motion', 'Macro 5', 'Macro 6', 'Macro 7', 'Macro 8'].map(function (n, i) { return { id: 'macro' + (i + 1), name: n, kind: 'macro' }; }));

  // ---- what the shell asks for by name, so it needs no key of its own ----
  P.oscs = OSCS;
  P.routed = OSCS.concat(['sub', 'noise']);
  P.sends = function (src) { return SENDS.map(function (s) { return src + '.' + s[0]; }); };
  P.PATHS = [['Filter 1', [1, 0, 0]], ['Filter 2', [0, 1, 0]], ['Both', [1, 1, 0]], ['Out', [0, 0, 1]]];
  P.wtRow = function (o, name) { return OSCS[o] + '.' + { frame: 'tablePos', sync: 'wt.sync', bend: 'wt.bend' }[name]; };   // each travels 0..1 as the viewer's own readouts do
  P.table = function (o) { return OSCS[o] + '.table'; };
  P.lfoRate = function (id) { return id + '.rate'; };
  P.slots = R.slots;
  /* GUI-100 A3: the sub's Pulse plays at the width a square has unless a saved sound set another, so it is offered only where a sound uses it. Every index stays. */
  P.onlyInUse = { 'sub.wave': 'pulse' };
  /* RC-7.4: each Division menu, and the two switches that add their lengths to it */
  P.lengths = { 'morph.stepDivision': { triplet: 'morph.stepTriplet', dotted: 'morph.stepDotted' } };
  [1, 2, 3, 4].forEach(function (n) { P.lengths['lfo' + n + '.division'] = { triplet: 'lfo' + n + '.triplet', dotted: 'lfo' + n + '.dotted' }; });
  /* What the plug-in's hello says of its rack: why each effect can't be used in this build, by module ('' when it can). A late module's option
     names and their number arrive here, and only here. Until the hello, and on a build that describes no rack, a late module is absent. */
  P.meet = function (said) {
    var out = {};
    R.slots.forEach(function (s) {
      var m = said && (said.slots || []).filter(function (q) { return q.module === s.module; })[0];
      out[s.module] = m ? (m.slot !== s.slot ? 'In this build it has a slot this page doesn’t know' : m.usable === false ? 'It didn’t start in this build' : '') : said || s.late ? 'Not in this build' : '';
      if (!s.late) return;
      R.rows.forEach(function (q) {
        var r = byKey[q.key], k = m && m.keys.filter(function (x) { return x.key === q.key; })[0]; if (q.key.indexOf('fx/' + s.slot + '/') !== 0) return;
        r.pv = !!q.route && !out[s.module];
        if (k && k.labels && k.labels.length) { if (k.labels.join().toLowerCase() !== 'off,on') r.options = k.labels.slice(); r.n = k.labels.length; r.hi = r.lo + r.n - 1; }
      });
    });
    return out;
  };
  P.lfoRow = function (n, k) { return byKey['lfo' + n + '.' + k] || null; };
})(typeof window !== 'undefined' ? window : globalThis);
