/* Shriek's screen in the job demo: the demo adapter around Shriek's own glass (Maw repo, design/glass/shriek-glass.html).
   shriek_build.py puts this file inside the glass's IIFE, so every name below that is not declared here (S, B, CTL, render,
   fb, setKey, putKey, touch, softInfo, ...) is the glass's own. The glass owns the picture and its controls; this file only
   (1) gives it a canvas, pointer and keys, (2) keeps the glass's values and the shell's equal in both directions, (3) feeds
   it the one live input it has (BENCH.light). The glass's own page chrome (chassis, schemes bar, self-check) is not here. */
// The glass's model calls these three on its own page's chassis (scheme bar, morph-corner chips, knob dials). Here there is
// no such chassis: the scheme is a state value the model reads, and the chips and dials do not exist.
function setScheme(i) { S.scheme = i; needPaint = true; }
function syncChips() {}
function syncKnobs() {}

HORDE_SCREENS.add('Shriek', {
  mount(el, host) {
    const SCALE = 2;                       // integer upscale of the glass's native 320 x 288 (SW x SH); the box's CSS fits it
    const keys = host.keys().filter(k => ROW[k] && !ROW[k].retired);
    const seen = Object.create(null);      // the value each key last had on the shell's side, so neither side echoes
    // The shell shows a MORPHED value (the device's pad blends four corners, and a write lands on one), so host.value after
    // host.set is not the number just written. During a glass drag the glass keeps what the hand is doing; on release the
    // shell's own value wins, exactly as it would for the shell's knob.
    let drag = null, dragLabel = '';
    const pending = Object.create(null);
    const tol = k => 1e-6 * (ROW[k].max - ROW[k].min) + 1e-12;

    // Boot the glass as its own page does, then take every value from the shell.
    loadPreset(0); S.status = ''; S.cur = [...XY_FACTORY.patches[0].xy]; resolve();

    // The glass writes a corner-class key into the selected pad corner only. The shell holds one value per key, so a value
    // from the shell goes into all four corners (the glass's own ALL pick does the same), and the picture shows it at any
    // pad point. Other classes use the glass's own writer.
    function pull(k, v) {
      if (SPLIT.corner.includes(k)) { for (let i = 0; i < 4; i++) putKey(i, k, v); }
      else setKey(k, v);
    }
    function pullAll() {
      const dirty = S.dirty;               // setKey marks a hand edit; a value that came from the shell is not one
      let any = false;
      for (const k of keys) {
        const v = host.value(k), p = pending[k];
        if (typeof v !== 'number') continue;
        if (p && drag) continue;
        if (v === seen[k]) continue;
        seen[k] = v; pull(k, v); any = true;
      }
      if (any) { S.dirty = dirty; touch(); }
    }
    pullAll();

    // Glass -> shell. After any glass action, every key whose value moved goes through host.set; one undo step per gesture.
    let open = false;
    function pushAll(label) {
      for (const k of keys) {
        const b = B[k];
        if (typeof b !== 'number' || Math.abs(b - seen[k]) <= tol(k)) continue;
        if (!open) { host.begin(label); open = true; }
        host.set(k, b); seen[k] = b; if (drag) pending[k] = true;
      }
    }
    function endGesture() { if (open) { host.end(); open = false; } }

    // DOM: the glass canvas, and the chassis's four soft keys (the glass labels them on screen; the chassis prints 1 to 4).
    const cv = document.createElement('canvas');
    cv.width = SW * SCALE; cv.height = SH * SCALE; cv.tabIndex = 0;
    cv.setAttribute('aria-label', 'Shriek screen. Tab moves between controls, arrows change a value, Enter presses, 1 to 4 are the soft keys, Page Up and Down change page.');
    cv.style.cssText = 'display:block;width:100%;height:auto;image-rendering:pixelated;image-rendering:crisp-edges;touch-action:none;outline:none';
    const row = document.createElement('div');
    row.style.cssText = 'display:grid;grid-template-columns:repeat(4,1fr);gap:6px;margin-top:6px';
    const softs = [0, 1, 2, 3].map(j => {
      const b = document.createElement('button'); b.type = 'button'; b.textContent = String(j + 1);
      b.style.cssText = 'min-height:24px;font:700 11px ui-monospace,Menlo,monospace;cursor:pointer';
      row.append(b); return b;
    });
    el.append(cv, row);
    const ctx = cv.getContext('2d'), img = ctx.createImageData(cv.width, cv.height), px = new Uint32Array(img.data.buffer);

    function paint() {
      render();
      const sc = SCHEMES[S.scheme], p = rgbOf(sc.paper), k = rgbOf(sc.ink);
      const P = (255 << 24) | (p[2] << 16) | (p[1] << 8) | p[0], K = (255 << 24) | (k[2] << 16) | (k[1] << 8) | k[0];
      const W = cv.width;
      for (let y = 0; y < SH; y++) for (let x = 0; x < SW; x++) {
        const c = fb[y * SW + x] ? K : P, o = y * SCALE * W + x * SCALE;
        px[o] = c; px[o + 1] = c; px[o + W] = c; px[o + W + 1] = c;
      }
      ctx.putImageData(img, 0, 0);
      needPaint = false;
    }

    // Input: the glass's own pointer rules (top-most control wins; sliders and the pad drag).
    const xy = e => { const r = cv.getBoundingClientRect(); return [Math.floor((e.clientX - r.left) / r.width * SW), Math.floor((e.clientY - r.top) / r.height * SH)]; };
    const hitAt = (x, y) => { for (let i = CTL.length - 1; i >= 0; i--) { const c = CTL[i]; if (x >= c.x && y >= c.y && x < c.x + c.w && y < c.y + c.h) return c; } return null; };
    const dragTo = (c, x, y) => { if (c.kind === 'slider') c.set((x - c.tx) / (c.tw - 1)); else if (c.kind === 'pad') c.setXY((x - c.x - 4) / (c.w - 9), 1 - (y - c.y - 4) / (c.h - 9)); };
    cv.addEventListener('pointerdown', e => {
      // Coordinates first: focusing the canvas makes the shell reflow the page above it, which would move the rect under the pointer.
      const [x, y] = xy(e), c = hitAt(x, y); cv.focus({ preventScroll: true }); if (!c) return;
      if (c.kind !== 'block' && !c.strip) S.focus = c.id;
      const label = 'Shriek: ' + (c.name || c.label || c.id);
      if (c.kind === 'slider' || c.kind === 'pad') { drag = c; dragLabel = label; try { cv.setPointerCapture(e.pointerId); } catch (err) { /* a synthetic pointer has no capture; the drag still works */ } dragTo(c, x, y); pushAll(label); }
      else { if (c.press) c.press(); pushAll(label); endGesture(); }
      needPaint = true;
    });
    cv.addEventListener('pointermove', e => {
      const [x, y] = xy(e);
      if (drag) { dragTo(CTL.find(c => c.id === drag.id) || drag, x, y); pushAll(dragLabel); needPaint = true; return; }
      const c = hitAt(x, y); cv.style.cursor = c && c.kind !== 'block' ? 'pointer' : 'default';
      const hv = c ? c.id : null; if (hv !== S.hover) { S.hover = hv; needPaint = true; }
    });
    cv.addEventListener('pointerleave', () => { if (S.hover) { S.hover = null; needPaint = true; } });
    const release = () => { if (!drag) return; drag = null; for (const k in pending) delete pending[k]; settle(); pushAll(dragLabel); endGesture(); needPaint = true; };
    cv.addEventListener('pointerup', release); cv.addEventListener('pointercancel', release);
    cv.addEventListener('dblclick', e => { const [x, y] = xy(e), c = hitAt(x, y); if (c && c.reset) { c.reset(); pushAll('Shriek: reset ' + (c.name || c.id)); endGesture(); needPaint = true; } });
    cv.addEventListener('keydown', e => {
      const k = e.key;
      if (k === 'Tab') { const list = CTL.filter(c => c.kind !== 'block' && !c.strip), i = list.findIndex(c => c.id === S.focus), n = i + (e.shiftKey ? -1 : 1);
        if (n < 0 || n >= list.length) { S.focus = null; needPaint = true; return; } e.preventDefault(); S.focus = list[n].id; needPaint = true; return; }
      if (k === 'Escape') { S.menu = -1; S.pop = null; needPaint = true; return; }
      if (k >= '1' && k <= '4') { softPress(+k - 1); return; }
      if (k === 'PageDown') { e.preventDefault(); goPage(S.page + 1, { step: true }); return; }
      if (k === 'PageUp') { e.preventDefault(); goPage(S.page - 1, { step: true }); return; }
      const c = focusCtl();
      if (k === 'Enter' || k === ' ') { e.preventDefault(); if (c && c.press) c.press(); }
      else if (k === 'ArrowUp' || k === 'ArrowDown') { e.preventDefault(); moveFocus(k === 'ArrowUp' ? 'up' : 'down'); }
      else if (k === 'ArrowLeft' || k === 'ArrowRight') { e.preventDefault(); const d = k === 'ArrowLeft' ? -1 : 1;
        if (c && (c.kind === 'slider' || c.kind === 'pop' || c.kind === 'pad')) stepCtl(c, d, e.shiftKey); else moveFocus(k === 'ArrowLeft' ? 'left' : 'right'); }
      else return;
      pushAll('Shriek: ' + (c && (c.name || c.id) || 'key')); endGesture(); needPaint = true;
    });
    softs.forEach((b, j) => b.addEventListener('click', () => { softPress(j); pushAll('Shriek: soft key ' + (j + 1)); endGesture(); }));

    // Live input: the glass's one signal input is BENCH.light, each stage's input level (linear), drawn as a pillar under
    // the stage's label. The demo has the module's input peak only, so it feeds what that is true for and says so on the
    // glass's own status line: Series (stage 1 sees the trimmed input) and Parallel (all three do). Other routes: none.
    const LABELS = ['LIVE IN: STAGE 1 ONLY', 'LIVE IN: ALL STAGES', 'LIVE: NO STAGE LEVELS'];
    let lastT = -1;
    function feed() {
      const t = host.tap();
      if (!t || !host.on()) { if (BENCH) { BENCH = null; needPaint = true; } return; }
      if (t.t === lastT && BENCH) return;
      lastT = t.t;
      const x = t.inPeak * dB2g(B.inGain || 0), r = B.route;
      const light = r === 0 ? [x, 0, 0] : r === 1 ? [x, x, x] : [0, 0, 0];
      BENCH = { label: LABELS[r === 0 ? 0 : r === 1 ? 1 : 2], light };
      needPaint = true;
    }

    // Time is a frame count, as the glass's house rule says: its title ticks 18 a second at a nominal 60 frames a second.
    const reduced = matchMedia('(prefers-reduced-motion: reduce)').matches;
    let acc = 0;
    paint();
    return {
      frame() {
        pullAll(); feed();
        acc += 18 / 60;
        while (acc >= 1) { acc -= 1; if (!reduced) { TITLE.tick(); needPaint = true; } if (S.page === PAGE_BEHAVE && !reduced) { animate(); needPaint = true; } }
        if (needPaint) paint();
      },
      destroy() { endGesture(); },
    };
  },
});
