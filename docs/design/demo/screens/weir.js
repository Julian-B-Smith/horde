/* Weir's screen in the job demo (GUI-78): Weir's own Teletext glass, painted by Weir's own glass.js / face.js, with the
   response curve read from Weir's own wasm (HORDE_DEMO_WASM.weir, the SVF 12 the demo plays) on the main thread.
   Replaces Weir's page.js: no chassis, no network read, no MOCK. Names it uses (MANIFEST, LIVE_WHEN, WRITERS, TELETEXT, Page,
   paint, layoutOf, faceOf, keysOf, makeCurveReader, xOfHz, hzOfX, handleGeom, GLASS_W, GLASS_H) come from the bundle.

   LIVE: every value on the glass (cutoff, resonance, morph, mix, mode) is host.value; the curve is weir_response at those.
   NOT LIVE, by design: Type is held at SVF 12 (the demo has no Type row, and Weir's glass hides the key at one type); the
   modulation lanes and corner marks are not drawn (the demo has no modulation into Weir), so the glass shows no modulation.
   The glass draws nothing from host.tap(): Weir's glass has no meter or scope, its one live picture is the response. */
HORDE_SCREENS.add('Weir', { mount(el, host) {
  const K = keysOf(MANIFEST), layout = layoutOf(WRITERS), SCALE = 3;
  const palette = Object.fromEntries(Object.entries(TELETEXT.palette).map(([c, h]) => [c, [1, 3, 5].map(i => parseInt(h.slice(i, i + 2), 16))]));
  const modes = K['fxfilter.mode'].values;
  const cv = document.createElement('canvas');
  cv.style.cssText = 'width:100%;height:auto;display:block;image-rendering:pixelated;touch-action:none;cursor:default';
  el.append(cv);
  const g = cv.getContext('2d');
  const ui = { page: 'CURVE', view: 'MAG', dragging: false };
  let read = null, sig = '', dead = false, grab = null, flash = 0;

  // The demo's wasm is a few hundred KB: compile asynchronously; the first frame after it resolves draws.
  const b = atob(window.HORDE_DEMO_WASM.weir), u = new Uint8Array(b.length);
  for (let i = 0; i < b.length; i++) u[i] = b.charCodeAt(i);
  WebAssembly.instantiate(u, { wasi_snapshot_preview1: new Proxy({}, { get: () => () => 0 }) }).then(r => {
    const x = r.instance.exports; if (x._initialize) x._initialize();
    read = makeCurveReader(x);
  }, e => { dead = true; console.error('Weir screen wasm', e); });

  // ---- the model, read from the shell ----
  const num = k => { const v = host.value(k); return typeof v === 'number' ? v : K['fxfilter.' + k].default; };
  function model() {
    const mv = host.value('mode'), mi = typeof mv === 'string' ? modes.indexOf(mv) : Math.round(mv);
    const mk = host.row('mix') ? 'mix' : '@mix', row = host.row(mk), mx = host.value(mk);
    // the demo's mix row (key 'mix', else the host's '@mix'): normalise by its row if it is not already 0..1
    const mix = typeof mx !== 'number' ? K['fxfilter.mix'].default : (row && row.hi > 1 ? (mx - row.lo) / (row.hi - row.lo) : mx);
    return { type: 0, mode: Math.max(0, mi), cutoff: num('cutoff'), resonance: num('resonance'), morph: num('morph'), mix };
  }

  function draw(m) {
    // live = the targets: no modulation reaches Weir in the demo, so nothing differs from the model
    const st = faceOf({ manifest: MANIFEST, liveWhen: LIVE_WHEN, model: m, ui, live: null, marks: {} });
    const curve = read(st.live.cutoff, st.live.resonance, st.live.morph, m.mode);
    const P = new Page();
    paint(P, st, curve, layout, ui.dragging ? flash : 0);
    const img = P.compose(palette, SCALE);
    if (cv.width !== img.W) { cv.width = img.W; cv.height = img.H; }
    g.putImageData(new ImageData(img.out, img.W, img.H), 0, 0);
  }

  // ---- touch: the handle and ROWS drags write through the host; the Fastext keys at the foot are the soft keys ----
  const unit = e => { const r = cv.getBoundingClientRect(); return [(e.clientX - r.left) * GLASS_W / r.width, (e.clientY - r.top) * GLASS_H / r.height]; };
  const clampTo = (key, v) => Math.min(K[key].max, Math.max(K[key].min, v));
  function drive(x, y) {
    if (grab.kind === 'handle') { host.set('cutoff', clampTo('fxfilter.cutoff', hzOfX(x))); host.set('resonance', grab.hg.resOfY(y)); }
    else { const p = K[grab.key], n = Math.min(1, Math.max(0, (x - 4) / 152)), f = grab.key.slice(9);
      host.set(f === 'mix' && !host.row('mix') ? '@mix' : f, f === 'cutoff' ? p.min * Math.pow(p.max / p.min, n) : p.min + n * (p.max - p.min)); }
  }
  cv.addEventListener('pointerdown', e => {
    const [x, y] = unit(e), m = model();
    if (y >= GLASS_H - 6) {   // the Fastext row: red steps the mode, green the view, yellow the page (cyan, the type, is hidden at one type)
      const j = Math.floor(x / 40);
      if (j === 0) { host.begin('Weir mode'); host.set('mode', host.row('mode').fx_values[(m.mode + (e.shiftKey ? modes.length - 1 : 1)) % modes.length]); host.end(); }
      else if (j === 1 && ui.page === 'CURVE') ui.view = ui.view === 'MAG' ? 'PHASE' : 'MAG';
      else if (j === 2) ui.page = ui.page === 'CURVE' ? 'ROWS' : 'CURVE';
      sig = ''; return;
    }
    if (ui.page === 'CURVE') {
      const hg = handleGeom(layout.band('CURVE', 'plot'));
      if (Math.hypot(x - xOfHz(m.cutoff), y - hg.yOfRes(m.resonance)) > 12) return;
      grab = { kind: 'handle', hg };
    } else {
      const row = WRITERS.rows.find(r => r.page === 'ROWS' && y >= r.top && y < r.top + r.height);
      if (!row) return;
      grab = { kind: 'row', key: row.drives[0] };
    }
    ui.dragging = true; cv.setPointerCapture(e.pointerId); host.begin('Weir ' + (grab.kind === 'handle' ? 'handle' : grab.key.slice(9))); drive(x, y);
  });
  cv.addEventListener('pointermove', e => { if (grab) drive(...unit(e)); });
  const up = () => { if (!grab) return; grab = null; ui.dragging = false; host.end(); sig = ''; };
  cv.addEventListener('pointerup', up); cv.addEventListener('pointercancel', up);

  return {
    frame() {
      if (dead || !read) return;
      const m = model();
      if (ui.dragging) flash++;
      // redraw only when something the picture shows changed (or while a drag animates the handle cell)
      const s = [m.mode, m.cutoff, m.resonance, m.morph, m.mix, ui.page, ui.view, ui.dragging].join('|');
      if (s === sig && !ui.dragging) return;
      sig = s; draw(m);
    },
    destroy() { grab = null; },
  };
} });
