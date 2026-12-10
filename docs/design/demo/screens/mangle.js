/* screens/mangle.js: the demo adapter for Mangle's glass (GUI-78). Not a standalone file: mangle_build.py puts it after the
   renderer inside one IIFE, so H (the renderer's private host), HORDE_SCREENS and the names below are all in scope.

   WHAT IS LIVE. The scope and spectrum are the slot's dry input and module output (host.tap().in / .out, the slot boundary the
   lab's own audio draws); the I/O page's PEAK bars are tap.inPeak / outPeak, CLIP latches at >= 1 until the CLIP mark is clicked.
   Every value is host.value(). With no tap (audio not started) the glass shows its blank pose: NO SIGNAL, as the lab does.
   NOT SHOWN: the lab's MOCK corner letters and modulation band (S.mock is false: the demo has no corners to give them, and the lab
   labels them on its chassis foot, which this box does not have). */
const K = 3;   // the glass is 160 x 144 units; whole-number scale (the lab offers x1 to x5), the box's CSS fits it to its width. x3 keeps compose near 2.5 ms
const PHOSPHOR = H.MANGLE_CRT.PHOSPHORS.P1;   // the lab's default
const SCR = H.MANGLE_SCREEN;
const R = {};
for (const p of H.MANGLE_GLASS.parts) p.install(R);
const KEYS = R.KEYS.map(k => k.key), SPEC = Object.fromEntries(R.KEYS.map(k => [k.key, k]));
const MODES = 5;   // modes the glass knows; the shipping module has a sixth (see noticeFrame)

// ---- the lab's scope and spectrum frame (mangle-glass-lab.html scopeFrame / specDb / fft, same maths; the tap is 1024 long, the lab's 2048)
function fft(re, im) {
  const n = re.length;
  for (let i = 1, j = 0; i < n; i++) { let b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) { [re[i], re[j]] = [re[j], re[i]]; [im[i], im[j]] = [im[j], im[i]]; } }
  for (let len = 2; len <= n; len <<= 1) {
    const a = -2 * Math.PI / len, wr = Math.cos(a), wi = Math.sin(a);
    for (let i = 0; i < n; i += len) { let cr = 1, ci = 0; for (let j = 0; j < len / 2; j++) {
      const ur = re[i + j], ui = im[i + j], vr = re[i + j + len / 2] * cr - im[i + j + len / 2] * ci, vi = re[i + j + len / 2] * ci + im[i + j + len / 2] * cr;
      re[i + j] = ur + vr; im[i + j] = ui + vi; re[i + j + len / 2] = ur - vr; im[i + j + len / 2] = ui - vi;
      const t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t; } }
  }
}
function specDb(x) {
  const N = x.length, re = new Float64Array(N), im = new Float64Array(N);
  for (let i = 0; i < N; i++) re[i] = x[i] * (0.5 - 0.5 * Math.cos(2 * Math.PI * i / N));
  fft(re, im);
  const out = new Float32Array(N / 2);
  for (let k = 0; k < N / 2; k++) out[k] = 20 * Math.log10(Math.hypot(re[k], im[k]) * 4 / N + 1e-9);
  return out;
}
function scopeFrame(dry, wet, sr) {
  let t0 = 0;
  for (let i = 1; i < dry.length / 2; i++) if (dry[i - 1] < 0 && dry[i] >= 0) { t0 = i; break; }
  return { dry, wet, t0, span: Math.min(1024, dry.length - t0), dryDb: specDb(dry), wetDb: specDb(wet), binHz: sr / dry.length, example: false };
}

// The module has a sixth mode (noise-shaped, fx_values 5) that the glass lab predates: its renderer indexes five names and would
// throw. So say so on the glass, in its own Term, and keep F4 (MODE+) working: the lab's mode.next wraps 5 to 0.
function noticeFrame(mode) {
  const T = new H.MANGLE_CRT.Term();
  T.put(0, 0, ' '.repeat(64), 3); T.put(1, 0, 'MANGLE :: FX CRUSH', 3);
  T.put(2, 3, 'MODE ' + (mode + 1) + ' IS NOT ON THIS GLASS YET', 2);
  T.put(2, 5, 'THE GLASS LAB HAS FIVE MODES. THE MODULE HAS SIX.', 1);
  T.put(2, 6, 'PICK ANOTHER MODE WITH F4 OR THE MODE KNOB.', 1);
  const k = ' F4 MODE+ ';
  T.put(48 + Math.floor((16 - k.length) / 2), 35, k, 3);
  return { term: T, hits: [{ x0: 51, x1: 60, y0: 35, y1: 35, writer: 'mode.next', value: () => null }] };
}

HORDE_SCREENS.add('Mangle', {
  mount(el, host) {
    const cv = document.createElement('canvas');
    cv.width = 160 * K; cv.height = 144 * K;
    cv.style.cssText = 'display:block;width:100%;height:auto;image-rendering:pixelated;touch-action:none;cursor:default';
    el.append(cv);
    const g = cv.getContext('2d'), img = g.createImageData(cv.width, cv.height);
    const S = { page: 'SCOPE', params: {}, sr: host.sr(), scope: null, meters: { inPeak: 0, outPeak: 0, inClip: false, outClip: false },
      mock: false, owner: 0, kbd: false, focus: 0 };
    let sig = '', lastTapT = -1, last = null, drag = null, dragging = false;
    for (const k of KEYS) S.params[k] = SPEC[k].def;

    const WRITE = {
      'mode.select': v => setKey('mangle.mode', v),
      'mode.next': () => setKey('mangle.mode', (S.params['mangle.mode'] + 1) % MODES),
      'poverty.set': v => setKey('mangle.poverty', v), 'character.set': v => setKey('mangle.character', v),
      'residue.set': v => setKey('mangle.residue', v), 'mix.set': v => setKey('mangle.mix', v),
      'inGain.set': v => setKey('io.inGain', v), 'outGain.set': v => setKey('io.outGain', v),
      'page.scope': () => { S.page = 'SCOPE'; sig = ''; }, 'page.rows': () => { S.page = 'ROWS'; sig = ''; }, 'page.io': () => { S.page = 'I/O'; sig = ''; },
      'meters.clearClip': () => { S.meters.inClip = S.meters.outClip = false; sig = ''; },
    };
    function setKey(key, v) {
      const c = R.clampToSpec(SPEC[key], v);
      if (c !== null) host.set(key, c);   // the shell writes it; the next frame reads it back through host.value
    }
    function read() {
      for (const k of KEYS) { const v = host.value(k); if (typeof v === 'number' && isFinite(v)) S.params[k] = v; }
      const tap = host.tap();
      if (tap && tap.on !== false && tap.t !== lastTapT) {
        lastTapT = tap.t;
        S.sr = host.sr();
        S.scope = scopeFrame(tap.in, tap.out, S.sr);
        S.meters.inPeak = tap.inPeak || 0; S.meters.outPeak = tap.outPeak || 0;
        if (S.meters.inPeak >= 1) S.meters.inClip = true;
        if (S.meters.outPeak >= 1) S.meters.outClip = true;
        return true;
      }
      if (!tap && S.scope) { S.scope = null; S.meters.inPeak = S.meters.outPeak = 0; return true; }
      return false;
    }
    function signature() { return S.page + '|' + KEYS.map(k => S.params[k]).join(',') + '|' + S.meters.inClip + S.meters.outClip; }

    function cell(e) {
      const r = cv.getBoundingClientRect();
      return { c: Math.min(63, Math.max(0, Math.floor((e.clientX - r.left) / r.width * 160 / 2.5))), l: Math.min(35, Math.max(0, Math.floor((e.clientY - r.top) / r.height * 144 / 4))) };
    }
    const hitAt = (c, l) => last && last.hits.find(h => c >= h.x0 && c <= h.x1 && l >= h.y0 && l <= h.y1);
    // A value drag is one undo step (begin on press, end on release); a mode pick, page key or CLIP mark is a single write.
    cv.addEventListener('pointerdown', e => {
      const { c, l } = cell(e), h = hitAt(c, l);
      if (!h) return;
      e.preventDefault();
      if (h.writer.endsWith('.set')) { host.begin('Mangle ' + h.writer); dragging = true; drag = h; cv.setPointerCapture(e.pointerId); }
      else if (h.writer.startsWith('mode.')) host.begin('Mangle mode');
      WRITE[h.writer](h.value(c));
      if (!dragging && h.writer.startsWith('mode.')) host.end();
    });
    cv.addEventListener('pointermove', e => { if (drag) WRITE[drag.writer](drag.value(Math.min(drag.x1, Math.max(drag.x0, cell(e).c)))); });
    const up = () => { if (dragging) host.end(); dragging = false; drag = null; };
    cv.addEventListener('pointerup', up); cv.addEventListener('pointercancel', up);

    return {
      frame() {
        const tapNew = read(), s = signature();
        if (!tapNew && s === sig && last) return;
        sig = s;
        last = S.params['mangle.mode'] >= MODES ? noticeFrame(S.params['mangle.mode']) : SCR.paint(Object.assign({}, S), R);
        last.term.compose(img.data, K, PHOSPHOR);
        g.putImageData(img, 0, 0);
        cv.setAttribute('aria-label', "Mangle's glass, page " + S.page);
      },
      destroy() { cv.remove(); },
    };
  },
});
