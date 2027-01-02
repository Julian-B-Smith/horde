/*
 * gui3_browser_check.mjs — GUI 3 in a real browser: its self-checks pass, and its pictures still move after them (ROADMAP GB24, GUI-44).
 * WIRED: ./verify fast (beside gui3_seam_check). A missing browser prints a HOLE line there and does not fail verify (GUI-44, the human:
 * "fast, hole if absent"); a hole is visible on every run, never silent.
 *
 *   node tools/labharness/gui3_browser_check.mjs        the check and its control
 *   HORDE_CHROME=/path/to/chrome node ...                use that browser
 *   node tools/labharness/gui3_browser_check.mjs --splash 10   ONLY the splash part, with the browser's CPU slowed 10 times (GUI-54 A2); never the gate
 *
 * WHY (the human, 2026-11-05: "Everything is still frozen on all the osc views", the third report). GUI 3's ~83 self-checks run only when a page
 * loads in a browser, and no gate loads it in one: `gui3_seam_check` reads its text and runs its pure parts in node, and `lab_load_check`
 * runs a stub that executes no external script. So two things shipped that only a real browser shows:
 *   * the self-checks themselves, never run by `./verify`, only by hand;
 *   * a picture frozen AFTER the self-checks: they drive the pictures on a clock 1e7 ms ahead, every pace kept that as its last draw, and
 *     the real clock after them was never due again. Loading with `?fast` skips the checks, which is why hand tests saw motion.
 *
 * WHAT IT DOES, deterministically up to the browser's own frame timing (it measures change, never a duration):
 *   1. Serves docs/ read-only on a free port, and starts a headless Chrome on it over the DevTools protocol (no npm module: Node's own
 *      WebSocket and fetch). The window is 1280 x 900, so GUI 3's 980 x 720 window fits as the plugin shows it.
 *   2. Loads design/gui3.html WITHOUT ?fast and waits for the self-checks to finish (the status reads Ready. and at least one OK line).
 *      RED on any FAILED line, any uncaught exception, or no OK lines.
 *   3. Opens Osc 1 and takes two snapshots of every visible picture 1.5 s apart. RED unless the phase ring, the phase carpet and the
 *      voice map each changed: those three move every frame by design (GUI-42).
 *   4. THE CONTROL: the same load with a plant that stops the page's frame loop after its self-checks. The same measurement must read
 *      frozen, or the detector can't tell motion from stillness and the check says so instead of passing.
 * A missing browser is a visible HOLE (exit 3), never a pass.
 */
import { spawn, spawnSync } from 'node:child_process';
import { createServer } from 'node:http';
import { readFile, mkdtemp, rm } from 'node:fs/promises';
import { existsSync, readdirSync, readFileSync } from 'node:fs';
import { join, extname, resolve, dirname } from 'node:path';
import { tmpdir, homedir } from 'node:os';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '../../docs');   // docs/, from tools/labharness/
const sleep = ms => new Promise(r => setTimeout(r, ms));
const MOVERS = ['Phase ring', 'Phase carpet', 'Voice map'];

function findChrome() {
  if (process.env.HORDE_CHROME && existsSync(process.env.HORDE_CHROME)) return process.env.HORDE_CHROME;
  const cache = join(homedir(), 'Library/Caches/ms-playwright');
  if (existsSync(cache)) for (const d of readdirSync(cache).filter(n => /^chromium_headless_shell-/.test(n)).sort().reverse()) {
    const p = join(cache, d, 'chrome-headless-shell-mac-arm64/chrome-headless-shell'); if (existsSync(p)) return p;
  }
  return null;
}
const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.json': 'application/json', '.svg': 'image/svg+xml', '.png': 'image/png', '.woff2': 'font/woff2' };
const EMBEDDED = '/__embedded.html';   // the plug-in's page: tools/gui3_inline.py's output under embed_file's policy, held in memory
let embedded = null;
function serve() {
  const srv = createServer(async (req, res) => {
    if (new URL(req.url, 'http://x').pathname === EMBEDDED && embedded) { res.writeHead(200, { 'content-type': 'text/html' }); res.end(embedded); return; }
    const p = join(ROOT, decodeURIComponent(new URL(req.url, 'http://x').pathname));
    if (!p.startsWith(ROOT)) { res.writeHead(403); res.end(); return; }   // read-only, and never outside docs/
    try { const b = await readFile(p); res.writeHead(200, { 'content-type': TYPES[extname(p)] || 'application/octet-stream' }); res.end(b); } catch { res.writeHead(404); res.end(); }
  });
  return new Promise(r => srv.listen(0, '127.0.0.1', () => r(srv)));
}
async function cdp(chrome, dir) {
  const proc = spawn(chrome, ['--headless', '--remote-debugging-port=0', '--user-data-dir=' + dir, '--window-size=1280,900', 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
  let port = null; proc.stderr.on('data', d => { const m = /DevTools listening on ws:\/\/127\.0\.0\.1:(\d+)\//.exec(String(d)); if (m) port = +m[1]; });
  for (let i = 0; i < 80 && !port; i++) await sleep(100);
  if (!port) { proc.kill(); throw new Error('the browser never opened its DevTools port'); }
  const tab = (await (await fetch(`http://127.0.0.1:${port}/json`)).json()).find(t => t.type === 'page');
  const ws = new WebSocket(tab.webSocketDebuggerUrl); await new Promise((r, j) => { ws.onopen = r; ws.onerror = j; });
  let id = 0; const pend = {}, events = [];
  ws.onmessage = m => { const d = JSON.parse(m.data); if (d.id && pend[d.id]) { pend[d.id](d); delete pend[d.id]; } else if (d.method) events.push(d); };
  const call = (method, params = {}) => new Promise(r => { const i = ++id; pend[i] = r; ws.send(JSON.stringify({ id: i, method, params })); });
  const evalIn = async expr => { const r = await call('Runtime.evaluate', { expression: expr, awaitPromise: true, returnByValue: true }); if (r.result.exceptionDetails) throw new Error(r.result.exceptionDetails.text + ' ' + (r.result.exceptionDetails.exception || {}).description); return r.result.result.value; };
  await call('Runtime.enable'); await call('Page.enable');
  await call('Emulation.setDeviceMetricsOverride', { width: 1280, height: 900, deviceScaleFactor: 1, mobile: false });
  return { proc, ws, call, evalIn, events };
}
const MEASURE = `(async () => {
  const go = x => [...document.querySelectorAll('button,[role=tab]')].find(e => e.textContent.trim() === x)?.click();
  go('Osc'); await new Promise(r => setTimeout(r, 300));
  [...document.querySelectorAll('#pnav button,#pnav [role=tab]')].find(e => /Osc 1$/.test(e.textContent.trim()))?.click();
  await new Promise(r => setTimeout(r, 1200));
  const cvs = [...document.querySelectorAll('#page-osc1 canvas')].filter(c => c.clientWidth && c.offsetParent), a = cvs.map(c => c.toDataURL());
  await new Promise(r => setTimeout(r, 1500));
  return cvs.map((c, i) => ({ name: c.getAttribute('aria-label') || '', moved: c.toDataURL() !== a[i] }));
})()`;
const READ = `(() => { const t = document.body.innerText.split('\\n'); return { ready: /Ready/.test((document.getElementById('status') || {}).textContent || ''), ok: t.filter(l => /^OK ·/.test(l)).length, failed: t.filter(l => /^FAILED/.test(l)).map(l => l.slice(0, 200)) }; })()`;
/* the control's plant: once the page has said Ready (its self-checks are done), frames stop; a detector that still reads motion can't see stillness */
const FREEZE = `(() => { const raf = window.requestAnimationFrame.bind(window); window.requestAnimationFrame = cb => raf(t => { const s = document.getElementById('status'); if (s && /Ready/.test(s.textContent) && document.body.innerText.includes('OK ·')) return; cb(t); }); })();`;

/* GUI-61 r3 (the human: a drag past the XY's edges "highlights text in the surrounding boxes", in the plug-in's WebKit view). Real mouse drags
   through CDP: a knob on Osc 1 and the Morph page's pad are each dragged onto a paragraph. HEADLESS CHROME CAN'T SHOW THE BUG: its own pointer
   capture already keeps those drags from selecting, with or without the guard (a plant proved it, 2026-11-07), and no WebKit runs here. So the
   check holds the MECHANISM: midway through each drag the page carries hd-nosel and the paragraph computes user-select none, and both clear on
   release. The control: a drag across the paragraph itself holds no capture, so no class, and it selects text (the paragraph is selectable). */
/* GUI-84 (the GUI session, 2026-12-11): Osc 1 now opens on the wavetable viewer, so its first knob sits below a 900 px window. With `scroll`
   the probe brings the page's first knob to the centre and waits two frames before measuring: a setup step only. The drag, the paragraph,
   the mid-drag and release assertions and the control are unchanged. The Morph pass measures without it (its pad was measured first). */
const SEL_SETUP = (scroll = true) => `(async () => { const vis = e => !!e && e.getClientRects().length > 0 && getComputedStyle(e).visibility !== 'hidden', c = e => { const r = e.getBoundingClientRect(); return { x: r.left + r.width / 2, y: r.top + r.height / 2, l: r.left, r: r.right }; };
  const inView = e => e.getBoundingClientRect().top > 0 && e.getBoundingClientRect().bottom < innerHeight;
  if (${scroll}) { const k0 = [...document.querySelectorAll('.page:not([hidden]) [data-key] [role="slider"]')].find(vis); if (k0 && !inView(k0)) { k0.scrollIntoView({ block: 'center' }); await new Promise(r => requestAnimationFrame(() => requestAnimationFrame(r))); } }
  const text = [...document.querySelectorAll('p, .hd-hint, .hd-note')].find(e => vis(e) && e.textContent.trim().length > 60 && inView(e));
  const knob = [...document.querySelectorAll('.page:not([hidden]) [data-key] [role="slider"]')].find(e => vis(e) && e.getBoundingClientRect().bottom < innerHeight);
  const line = e => { const r = e.getClientRects()[0]; return { x: (r.left + r.right) / 2, y: (r.top + r.bottom) / 2, l: r.left, r: r.right }; };   // a wrapped paragraph's box centre can fall between its lines
  getSelection().removeAllRanges(); return { text: text && line(text), knob: knob && c(knob) }; })()`;
async function mouseDrag(b, from, to, probe) {
  from = { x: Math.round(from.x), y: Math.round(from.y) }; to = { x: Math.round(to.x), y: Math.round(to.y) };   // whole pixels: a press at x.5 selects nothing in headless Chrome, which would blind the control
  await b.call('Input.dispatchMouseEvent', { type: 'mouseMoved', x: from.x, y: from.y });
  await b.call('Input.dispatchMouseEvent', { type: 'mousePressed', x: from.x, y: from.y, button: 'left', buttons: 1, clickCount: 1 });
  for (let i = 1; i <= 12; i++) await b.call('Input.dispatchMouseEvent', { type: 'mouseMoved', x: from.x + (to.x - from.x) * i / 12, y: from.y + (to.y - from.y) * i / 12, button: 'left', buttons: 1 });
  const mid = await b.evalIn(NOSEL);
  await b.call('Input.dispatchMouseEvent', { type: 'mouseReleased', x: to.x, y: to.y, button: 'left', buttons: 0, clickCount: 1 });
  // read after the release: headless Chrome reports only a caret while the button is down, and the dragged range once it's up
  await sleep(80); const got = await b.evalIn('getSelection().toString()'), after = await b.evalIn(NOSEL); await b.evalIn('getSelection().removeAllRanges()');
  return { sel: got.trim().length, held: mid.cls && mid.us === 'none', cleared: !after.cls && after.us !== 'none' };
}
const NOSEL = `(() => { const t = [...document.querySelectorAll('p, .hd-hint, .hd-note')].find(e => e.getClientRects().length && e.textContent.trim().length > 60); return { cls: document.documentElement.classList.contains('hd-nosel'), us: t ? getComputedStyle(t).webkitUserSelect || getComputedStyle(t).userSelect : null }; })()`;
async function selectProbe(b) {
  const at = await b.evalIn(SEL_SETUP()); if (!at.text || !at.knob) return { missing: !at.text ? 'a paragraph' : 'a knob' };
  const control = await mouseDrag(b, { x: at.text.l + 3, y: at.text.y }, { x: at.text.r - 3, y: at.text.y });
  const at2 = await b.evalIn(SEL_SETUP()), knob = await mouseDrag(b, at2.knob, at2.text);   // measured again: a drag can focus, and so scroll, the page
  await b.evalIn(`[...document.querySelectorAll('button,[role=tab]')].find(e => e.textContent.trim() === 'Morph')?.click()`); await sleep(400);
  const pad = await b.evalIn(`(() => { const e = document.querySelector('#morphPad .hm-qp-layer'); if (!e) return null; const r = e.getBoundingClientRect(); return { x: r.left + r.width * .3, y: r.top + r.height * .5 }; })()`);
  const t2 = (await b.evalIn(SEL_SETUP(false))).text, padSel = pad && t2 ? await mouseDrag(b, pad, t2) : null;
  return { knob, control, pad: padSel };
}

/* The probe loads the page fresh with ?fast, as the plug-in loads it (no self-checks). After the self-checks have run, a plain drag across a paragraph
   in headless Chrome leaves only a caret, so the control would fail there for a reason that isn't the guard's. */
async function runSelect(chrome, url) {
  const dir = await mkdtemp(join(tmpdir(), 'gui3-select-')), b = await cdp(chrome, dir);
  try {
    await b.call('Page.navigate', { url });
    let ready = false; for (let i = 0; i < 60 && !ready; i++) { await sleep(500); try { ready = await b.evalIn(`/Ready/.test((document.getElementById('status') || {}).textContent || '')`); } catch {} }
    // GUI-54's splash covers the window for its first 2.5 s and takes the first press, so the drags wait for it to go
    for (let i = 0; i < 40 && ready && await b.evalIn(`!!document.querySelector('.hd-splash')`); i++) await sleep(200);
    return ready ? await selectProbe(b) : { missing: 'loaded page' };
  } finally { b.ws.close(); b.proc.kill(); await sleep(200); await rm(dir, { recursive: true, force: true }); }
}

async function run(chrome, url, plant) {
  const dir = await mkdtemp(join(tmpdir(), 'gui3-browser-')), b = await cdp(chrome, dir);
  try {
    if (plant) await b.call('Page.addScriptToEvaluateOnNewDocument', { source: plant });
    await b.call('Page.navigate', { url });
    let st = null; for (let i = 0; i < 180; i++) { await sleep(500); try { st = await b.evalIn(READ); } catch { continue; } if (st.ready && (st.ok || st.failed.length)) break; }
    const thrown = b.events.filter(e => e.method === 'Runtime.exceptionThrown').map(e => (e.params.exceptionDetails.exception || {}).description || e.params.exceptionDetails.text);
    return { st, thrown, pics: await b.evalIn(MEASURE) };
  } finally { b.ws.close(); b.proc.kill(); await sleep(200); await rm(dir, { recursive: true, force: true }); }
}

/* GUI-54 (the human): the Mindlathe logo over the window when it first opens, fading on the first press or after 2.5 s. Real mouse through CDP.
   NOTHING HERE IS TIMED ON THIS PROCESS'S CLOCK (GUI-54 A2, the lead's report 2026-12-24: red on a clean main with the CPU slowed 4 and 10 times).
   A slow page used to lose its splash to its own 2.5 s timer before the test looked or pressed, so the press cases read a fault nobody made; and
   the other way round, that same timer took the splash away for a page that IGNORED the press, so the reduced-motion case passed it. So:
   - THE HOLD: the first timer set once the splash is in the page is the splash's own (Splash sets it as it is built). The press cases, and the
     plug-in's first_open false, hold that timer: only the press, or hello, can take the splash away, however slow the page is.
   - THE MARKS: the timer cases let it run, and at the same moment set the probe's own timers at 1.2, 2 and 4 s in the same page. A browser runs due
     timers in the order they are due, so "between 2 and 4 s" is read as an ORDER in one log, which a stall delays but can't rearrange.
   What each case holds:
   - press: the art is painted (cyan and magenta pixels; the bytes are decoded, no image loads), the splash covers the window, a real click on the
     Mix tab under it changes no page and starts the fade, and the splash goes. CONTROL: the same click once it has gone opens Mix, so the first
     click was swallowed, not missed.
   - timer: with no input the fade starts 2 to 4 s after the splash sets its timer. CONTROL: it is not fading at 1.2 s.
   - reduce: under prefers-reduced-motion a press removes it at once, with no fade. CONTROL (deaf): the same press on a page whose splash is kept
     from hearing it must leave it up, or the case can't tell a splash that ignores a press.
   - plug-in: hello's answer with first_open false takes it away with no fade, within 2 s of the answer; with first_open true (the CONTROL) it
     fades on its timer, and the art is painted under the plug-in page's policy (read from the kept canvas, so a slow decode is waited for). */
const SPLOG = hold => `window.__splash = []; { const put = k => window.__splash.push([k, performance.now()]), later = window.setTimeout.bind(window); let armed = false;
  window.__splashMark = (k, at) => { put(k); at.forEach(ms => later(() => put(k + ms), ms)); };
  window.setTimeout = (fn, ms, ...a) => { const s = armed ? null : document.querySelector('.hd-splash'); if (!s) return later(fn, ms, ...a);
    armed = true; window.__splashCv = s.querySelector('canvas'); window.__splashMs = ms; window.__splashMark('set', [1200, 2000, 4000]); return ${hold} ? 0 : later(fn, ms, ...a); };
  new MutationObserver(ms => { const is = n => n && n.classList && n.classList.contains('hd-splash');
    for (const m of ms) { m.removedNodes.forEach(n => { if (is(n)) put('remove'); }); if (m.type === 'attributes' && is(m.target) && m.target.classList.contains('out')) put('out'); }
  }).observe(document, { subtree: true, childList: true, attributes: true, attributeFilter: ['class'] }); }`;
/* the deaf control's plant: a press on the splash never reaches it */
const DEAF = `window.addEventListener('pointerdown', e => { if (e.target.closest && e.target.closest('.hd-splash')) { e.stopImmediatePropagation(); e.preventDefault(); } }, true);`;
const SPLASH = `(() => { const s = document.querySelector('.hd-splash'), w = document.getElementById('win'); if (!s) return { up: false };
  const R = s.getBoundingClientRect(), B = w.getBoundingClientRect(), W = { left: B.left + w.clientLeft, top: B.top + w.clientTop, width: w.clientWidth, height: w.clientHeight },   // the window's inside: its border stays
    covers = Math.abs(R.left - W.left) < 1 && Math.abs(R.top - W.top) < 1 && Math.abs(R.width - W.width) < 1 && Math.abs(R.height - W.height) < 1;
  return { up: true, out: s.classList.contains('out'), covers }; })()`;
const ART = `(() => { const c = window.__splashCv; let op = 0, cy = 0, mg = 0; if (c && c.width) { const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data; for (let i = 3; i < d.length; i += 28) if (d[i] > 200) { op++; const r = d[i - 3], g = d[i - 2], b = d[i - 1]; if (b > 200 && g > 170 && r < 170) cy++; if (r > 200 && b > 200 && g < 150) mg++; } } return { op, cy, mg }; })()`;
const unpainted = a => !a || a.op < 1000 || a.cy < 50 || a.mg < 50, artSays = a => a ? `${a.op} opaque samples, ${a.cy} cyan, ${a.mg} magenta` : 'no canvas';
const PAGE = `(document.querySelector('.page:not([hidden])') || {}).id || ''`, MIXAT = `(() => { const e = [...document.querySelectorAll('button,[role=tab]')].find(e => e.textContent.trim() === 'Mix'); if (!e) return null; const r = e.getBoundingClientRect(); return { x: Math.round(r.left + r.width / 2), y: Math.round(r.top + r.height / 2) }; })()`;
const span = (log, a, b) => { const x = log.find(e => e[0] === a), y = log.find(e => e[0] === b); return x && y ? Math.round(y[1] - x[1]) : null; };
/* did `a` happen, and before `b`? By place in the log, never by the difference of two times. */
const before = (log, a, b) => { const i = log.findIndex(e => e[0] === a), j = log.findIndex(e => e[0] === b); return i >= 0 && (j < 0 || i < j); };
async function click(b, at) { await b.call('Input.dispatchMouseEvent', { type: 'mouseMoved', x: at.x, y: at.y }); await b.call('Input.dispatchMouseEvent', { type: 'mousePressed', x: at.x, y: at.y, button: 'left', buttons: 1, clickCount: 1 }); await b.call('Input.dispatchMouseEvent', { type: 'mouseReleased', x: at.x, y: at.y, button: 'left', buttons: 0, clickCount: 1 }); }
/* Polls until `expr` is true in the page. The bound only ends a run on a page that never gets there; no verdict reads how long it took. */
async function until(b, expr) { for (let i = 0; i < 1200; i++) { try { if (await b.evalIn(expr)) return true; } catch {} await sleep(50); } return false; }
const READY = `/Ready/.test((document.getElementById('status') || {}).textContent || '')`, LOGGED = (...k) => `(window.__splash || []).some(e => ${JSON.stringify(k)}.includes(e[0]))`;
async function runSplash(chrome, url, mode, { hold = false, first = '', slow = 1 } = {}) {
  const dir = await mkdtemp(join(tmpdir(), 'gui3-splash-')), b = await cdp(chrome, dir), log = () => b.evalIn('window.__splash || []');
  try {
    if (mode === 'reduce') await b.call('Emulation.setEmulatedMedia', { features: [{ name: 'prefers-reduced-motion', value: 'reduce' }] });
    if (slow > 1) await b.call('Emulation.setCPUThrottlingRate', { rate: slow });
    await b.call('Page.addScriptToEvaluateOnNewDocument', { source: SPLOG(hold) + first });
    await b.call('Page.navigate', { url });
    if (mode === 'press' || mode === 'reduce') {
      // the page is loaded before the press, so what the click changes is the click's; the held splash is still up, or it never was
      await until(b, READY); const up = await b.evalIn(SPLASH); if (!up.up) return { up, log: await log() };
      if (mode === 'press') await until(b, `(${ART}).op > 0 || !(${LOGGED('set')})`);
      const art = await b.evalIn(ART), held = await b.evalIn('window.__splashMs'), p0 = await b.evalIn(PAGE), at = await b.evalIn(MIXAT); if (!at) return { up, art, held, log: await log() };
      await click(b, at); await sleep(60); const mid = await b.evalIn(SPLASH); if (mode === 'reduce') return { up, held, mid, log: await log() };
      const p1 = await b.evalIn(PAGE); for (let i = 0; i < 120 && (await b.evalIn(SPLASH)).up; i++) await sleep(50);
      // the control: the tab measured again (the page can shift while it loads, and a stale point misses), and the switch polled for, not slept on
      // (a fixed 300 ms read red under load on main, the lead's report 2026-11-08: the splash had gone, the page hadn't switched yet)
      const gone = !(await b.evalIn(SPLASH)).up, p2 = await b.evalIn(PAGE), at2 = await b.evalIn(MIXAT) || at; await click(b, at2);
      let p3 = p2; for (let i = 0; i < 60 && p3 === p2; i++) { await sleep(50); p3 = await b.evalIn(PAGE); }
      return { up, art, held, mid, swallowed: p1 === p0 && p2 === p0, gone, control: p3 !== p2 && /mix/i.test(p3), log: await log() };
    }
    await until(b, LOGGED('remove', ...(hold ? ['hello2000'] : ['set4000'])));
    if (!hold) await until(b, `(${ART}).op > 0 || !(${LOGGED('set')})`);
    return { art: await b.evalIn(ART), held: await b.evalIn('window.__splashMs'), log: await log(), csp: await b.evalIn('window.__csp || []').catch(() => []) };
  } finally { b.ws.close(); b.proc.kill(); await sleep(200); await rm(dir, { recursive: true, force: true }); }
}
function splashVerdict(sp, red) {
  const P = 'splash (GUI-54): ', C = 'CONTROL: ' + P, f = sp.press, has = (log, k) => log.some(e => e[0] === k);
  if (!f.up.up) red.push(P + 'no splash over the lab page at load');
  else {
    if (!f.up.covers) red.push(P + 'it does not cover the window');
    if (unpainted(f.art)) red.push(P + `the art is not painted (${artSays(f.art)})`);
    if (!f.swallowed) red.push(P + 'a click on the Mix tab under it changed the page: the first click must do nothing else');
    if (f.up.out || !f.mid || !(f.mid.out || !f.mid.up)) red.push(P + 'a click did not start the fade');
    if (!f.gone) red.push(P + 'it never went after a click');
    if (!f.control) red.push(C + 'the same click on Mix once it had gone did not open Mix, so the swallow proves nothing');
  }
  const t = sp.timer.log, o = span(t, 'set', 'out');
  if (!before(t, 'out', 'set4000') || before(t, 'out', 'set2000')) red.push(P + `with no input the fade ${o === null ? 'never started' : 'started ' + o + ' ms after its timer was set'}, not at 2.5 s`);
  if (before(t, 'out', 'set1200') || before(t, 'remove', 'set1200')) red.push(C + 'it was gone or fading before 1.2 s with no input');
  const r = sp.reduce; if (!r.up.up) red.push(P + 'under reduced motion there was no splash to press');
  else if (has(r.log, 'out')) red.push(P + 'under reduced motion a press faded it instead of removing it at once');
  else if (!r.mid || r.mid.up) red.push(P + 'under reduced motion a press did not remove it');
  if (!sp.deaf.mid || !sp.deaf.mid.up) red.push(C + 'under reduced motion a splash that never heard the press still went, so the press proves nothing');
  // the hold must have caught the splash's own timer, the 2.5 s one: holding some other would let the splash leave by itself mid-press
  Object.entries({ press: f, reduce: r, deaf: sp.deaf, 'first_open false': sp.notFirst }).forEach(([k, x]) => { if (!(x.held >= 2000 && x.held <= 4000)) red.push(C + `the ${k} case held ${x.held === undefined || x.held === null ? 'no timer' : 'a ' + x.held + ' ms timer'}, not the splash’s own`); });
  const n = sp.notFirst.log, y = sp.first.log, nr = span(n, 'hello', 'remove');
  if (!has(n, 'hello')) red.push(C + 'on the plug-in the stand-in never answered hello');
  else if (has(n, 'out') || !before(n, 'hello', 'remove') || !before(n, 'remove', 'hello2000')) red.push(P + `on the plug-in, hello's first_open false ${!has(n, 'remove') ? 'never took it away' : has(n, 'out') ? 'took it away only after a fade' : 'took it away ' + nr + ' ms after the answer'}`);
  if (!has(y, 'out') || before(y, 'out', 'set2000')) red.push(C + `on the plug-in with first_open true it ${has(y, 'out') ? 'faded at ' + span(y, 'set', 'out') + ' ms' : 'never faded'}, not on its timer`);
  if (unpainted(sp.first.art)) red.push(P + `under the plug-in page’s policy the art is not painted (${artSays(sp.first.art)})`);
  (sp.first.csp || []).concat(sp.notFirst.csp || []).forEach(v => red.push(P + 'blocked by the page policy: ' + v));
}
/* The splash's six loads and their verdict. `slow` slows the page's CPU that many times (--splash N); the gate runs at 1. */
async function splashPart(chrome, base, eb, frames, red, slow) {
  const csp = 'window.__csp = []; document.addEventListener("securitypolicyviolation", e => window.__csp.push(e.violatedDirective + " " + (e.blockedURI || "inline")));';
  const lab = (mode, o) => runSplash(chrome, base + '?fast#osc1', mode, { slow, ...o }), plug = (first_open, hold) => runSplash(chrome, eb, 'plugin', { slow, hold, first: NATIVE(frames, { first_open }) + csp });
  splashVerdict({ press: await lab('press', { hold: true }), timer: await lab('timer'), reduce: await lab('reduce', { hold: true }), deaf: await lab('reduce', { hold: true, first: DEAF }),
    notFirst: await plug(false, true), first: await plug(true, false) }, red);
}

/* THE BRIDGE'S PAGE SIDE (B628, docs/proposals/gui-on-engine.md section 7). The page loads on GUI3_REPLAY, the frames the plug-in's
   bridge would hand it, through ReplayTransport, which runs the same decode as the plug-in's NativeTransport. Until the lead's
   recorded fixture exists (tools/labharness/fixtures/gui3-replay.json, used when present), the frames are SYNTHETIC, written here:
   three notes taking turns and a preset bank. Asserted: every message carries a seq; the first `want` asks Main's two
   oscillators with members and Osc 1's asks [1], and every want asks the morph; a rack row is dimmed and an engine row isn't;
   the morph switch is live (the plug-in plays the morph, GUI-59): a click sends morph.on, the Morph page shows what a
   frame's morph member reports, the frame's position holds (the pad follows host automation), and the Morph mode control reads
   the law a frame reports, Blend and back to Quantum; the bank's
   names reach the preset bar and its next button sends `preset`; and the feed's gates change as frames
   play. The control: the same load with the replay frozen must show ONE set of gates, or the detector can't see frames advance. */
/* The plug-in build's two steps (B628): gui3_inline.py, then embed_file.py's policy. Python, as the build is; a failure is red. */
function embedPage(swaps = []) {   // swaps: [text, text] pairs changed before the policy is written, for a page broken on purpose
  const tools = resolve(dirname(fileURLToPath(import.meta.url)), '..');
  const r = spawnSync('python3', ['-c', 'import sys; sys.path.insert(0, sys.argv[1]); import json, gui3_inline, embed_file\nt = gui3_inline.inline()\nfor a, b in json.loads(sys.argv[2]):\n    assert t.count(a) == 1, "a plant no longer matches the page: " + a\n    t = t.replace(a, b)\nsys.stdout.write(embed_file.with_csp(t))', tools, JSON.stringify(swaps)], { encoding: 'utf8', maxBuffer: 1 << 26 });
  if (r.status !== 0) throw new Error('building the embedded page failed: ' + (r.stderr || '').trim().split('\n').slice(-1)[0]);
  return r.stdout;
}
const FIXTURE = join(dirname(fileURLToPath(import.meta.url)), 'fixtures/gui3-replay.json');
function syntheticFrames() {
  const keys = [60, 64, 67], fr = [];
  for (let i = 0; i < 30; i++) {
    const k = keys[Math.floor(i / 10)], ph = Array.from({ length: 8 }, (_, m) => (i * 0.05 + m / 8) % 1);   // θ in cycles
    fr.push({ observe: { sounding: true, meters: { osc1: { peak: 0.2, clip: false }, out: { peak: 0.25, clip: false } },
      voices: [{ level: 0.5, env: [1, 0, 0, 0], notes: { key: k, vel: 0.8, gate: true }, osc: [{ R: 0.6, psi: i * 0.1, frame: 0, phases: ph, levels: ph.map(() => 1), blades: [{ pos: 0.3, width: 0.1 }, null] }, null] }] } });
  }
  Object.assign(fr[0], { params: { 'voice.mode': 0 }, presets: { names: ['Glass horde pad', 'Crushed bells', 'Undertone cathedral'], index: 0 }, plugin: { build: 'synthetic' } });
  return fr;
}
const PROBE = `(async () => {
  const B = window.GUI3_BRIDGE, wait = ms => new Promise(r => setTimeout(r, ms)), sent = () => B.transport.sent, wants = () => sent().filter(m => m.type === 'want');
  const want0 = wants().slice(-1)[0] || null;
  const rack = window.GUI3_DATA.params.find(r => r.target === 'rack' && document.querySelector('[data-key="' + r.key + '"]'));
  const rackEl = rack && document.querySelector('[data-key="' + rack.key + '"]'), engEl = document.querySelector('[data-key="osc1.detune"]');
  const gates = new Set(); for (let i = 0; i < 14; i++) { const f = B.dev.feed(); if (f) gates.add(f.gates.join()); await wait(100); }
  const bar = document.querySelector('#presetHost .pb-name'), barName = bar ? bar.textContent : '';
  document.querySelectorAll('#presetHost .pb-step')[1]?.click(); await wait(50);
  const pre = sent().filter(m => m.type === 'preset').slice(-1)[0] || null;
  B.selectPage('osc1'); await wait(400); const want1 = wants().slice(-1)[0] || null;
  const ring = () => { const w = B.pics['osc1/osc1'] && B.pics['osc1/osc1'].swarm(); return w ? { engine: !!w.engine, phase: w.phase.map(x => +x.toFixed(5)), w1: w.blades[0] && +w.blades[0].w1.toFixed(5) } : null; };
  const ringA = ring(); await wait(450); const ringB = ring();
  const sw = document.getElementById('morphOn'), n0 = sent().length; sw.click(); await wait(80);
  const morphSent = sent().slice(n0).some(m => m.type === 'morph' && m.settings && m.settings['morph.on'] === 1);
  B.transport.push({ ack: sent().slice(-1)[0].seq, morph: { x: .3, y: .6, dropped: 1, unknown: 0, levels: [1, .25, 0, null], counters: { refusedWaypoints: 0, refusedLocks: 0, droppedInputs: 0, droppedEvents: 0 } } });
  B.selectPage('morph'); await wait(300); const mline = (document.getElementById('morphBridge') || {}).textContent || '', hostPos = [B.dev.morph().x, B.dev.morph().y].join();
  // The lead's guard (2026-11-07, a report the human could not recreate): the Morph mode control reads the law the plug-in reports, both ways
  const lawNow = () => { const e = [...document.querySelectorAll('[data-key="morph.law"] [role="radio"][aria-checked="true"]')].find(x => x.offsetParent); return e ? e.title : null; };
  const lawFrame = v => B.transport.push({ ack: sent().slice(-1)[0].seq, morph: { x: .3, y: .6, dropped: 1, unknown: 0, settings: { 'morph.law': v } } });
  const law0 = lawNow(); lawFrame(0); await wait(250); const lawBlend = lawNow(); lawFrame(.5); await wait(250); const lawQuantum = lawNow();
  sw.click(); await wait(80);
  return { seqs: sent().every(m => typeof m.seq === 'number'), want0, want1, gates: [...gates], barName, pre, morphSent, mline, hostPos, wantsMorph: wants().every(m => m.morph === true),
    law0, lawBlend, lawQuantum,
    morphOff: document.getElementById('morphOn').disabled, rackInert: !!rackEl && rackEl.classList.contains('inert') && +getComputedStyle(rackEl).opacity < 1,
    engLive: !!engEl && !engEl.classList.contains('inert'), ringA, ringB, notes: document.querySelectorAll('.inert-note').length };
})()`;
async function runReplay(chrome, url, frames, frozen) {
  const dir = await mkdtemp(join(tmpdir(), 'gui3-replay-')), b = await cdp(chrome, dir);
  try {
    await b.call('Page.addScriptToEvaluateOnNewDocument', { source: 'window.GUI3_REPLAY = ' + JSON.stringify(frames) + ';' + (frozen ? 'window.GUI3_REPLAY_FROZEN = true;' : '') +
      'window.__csp = []; document.addEventListener("securitypolicyviolation", e => window.__csp.push(e.violatedDirective + " " + (e.blockedURI || "inline")));' });
    await b.call('Page.navigate', { url });
    let ready = false; for (let i = 0; i < 60 && !ready; i++) { await sleep(500); try { ready = await b.evalIn(`/Ready/.test((document.getElementById('status') || {}).textContent || '') && !!window.GUI3_BRIDGE`); } catch {} }
    const thrown = b.events.filter(e => e.method === 'Runtime.exceptionThrown').map(e => (e.params.exceptionDetails.exception || {}).description || e.params.exceptionDetails.text);
    return { ready, thrown, p: ready ? await b.evalIn(PROBE) : null, csp: await b.evalIn('window.__csp || []').catch(() => ['unreadable']) };
  } finally { b.ws.close(); b.proc.kill(); await sleep(200); await rm(dir, { recursive: true, force: true }); }
}
/* THE PLUG-IN'S MODE (B628): the page loaded as the bridge loads it, with `hordeNativeSend` bound before it, and a stand-in bridge
   that answers `hello` with the first frame, its build and no mismatch. Asserted: the page is in plug-in mode (the lab's header,
   description and status are gone and the device sits at the view's top-left); hello went out first with shell-data's hash;
   the build label reads the bridge's build; a mismatch the bridge reports shows as a banner naming a row, and goes when cleared. */
const NATIVE = (frames, more) => `window.__sent = []; window.hordeNativeSend = t => { const m = JSON.parse(t); window.__sent.push(m);
  if (m.type === 'hello') setTimeout(() => { if (window.__splashMark) window.__splashMark('hello', [2000]); window.hordeNativeSnapshot(Object.assign({}, ${JSON.stringify(frames[0])}, { ack: m.seq, hello: Object.assign({ build: 'stand-in', manifest_hash: m.manifest_hash }, ${JSON.stringify(more || {})}), mismatch: null, plugin: { build: 'stand-in' } })); }, 0); };`;
const NPROBE = `(async () => {
  const wait = ms => new Promise(r => setTimeout(r, ms)), R = e => e ? e.getBoundingClientRect() : null, vis = e => !!e && getComputedStyle(e).display !== 'none' && e.getClientRects().length > 0;
  const win = R(document.getElementById('win')), first = window.__sent[0] || null;
  const plugin = document.documentElement.classList.contains('plugin'), chrome = ['bar', 'sizeBar', 'status'].filter(id => vis(document.getElementById(id)));
  const build = (document.getElementById('buildLabel') || {}).textContent || '', bar = (document.querySelector('#presetHost .pb-name') || {}).textContent || '';
  /* The bridge's meaning (bridge_core.cpp check_hello): expected is the ENGINE's hash, got is the page's own. The banner must say
     which is which: the engine's beside "engine", the page's beside "page" (GUI-46 A3; it printed them swapped before). */
  const eng = 'e0e0e0e0e0e0beef', mine = window.GUI3_DATA.manifest_hash;
  window.hordeNativeSnapshot({ mismatch: { expected: eng, got: mine, keys: ['osc1.octave'] } }); await wait(150);
  const b = [...document.querySelectorAll('.bridge-banner')].find(x => !x.classList.contains('load-note')), bt = b ? b.textContent : '', shown = vis(b) && /osc1\\.octave/.test(bt);
  const sides = /engine\u2019s manifest hash e0e0e0e0e0e0/.test(bt) && bt.indexOf('page\u2019s ' + String(mine).slice(0, 12)) >= 0;
  window.hordeNativeSnapshot({ mismatch: null }); await wait(150);
  /* A project that asked for an effect this build lacks says so, a changed manifest doesn't, and the next clean load takes it away. */
  const ln = document.querySelector('.load-note'), loads = async l => { window.hordeNativeSnapshot({ load: l }); await wait(150); return vis(ln) ? ln.textContent : ''; };
  const lacks = await loads({ version: 7, migrated: false, notes: ['fx[gone]: this build hosts no such module; the sound plays without it', 'fx[a]: saved by manifest 1, loaded by 2; its keys load by address'] });
  if (ln) ln.click(); const closed = !vis(ln);
  const quiet = await loads({ version: 7, migrated: false, notes: ['fx[a]: saved by manifest 1, loaded by 2; its keys load by address'] }), refusal = await loads({ version: 9, migrated: false, refused: { reason: 'a newer version' } }), clean = await loads({ version: 7, migrated: false });
  const load = (lacks.includes('fx[gone]') || lacks.includes('an effect this build doesn’t have (gone)')) && !lacks.includes('manifest') && closed && !quiet && refusal.includes('a newer version') && !clean;
  return { plugin, chrome, load, top: win && Math.round(win.top), left: win && Math.round(win.left), w: win && Math.round(win.width), h: win && Math.round(win.height),
    first, hash: window.GUI3_DATA.manifest_hash, build, bar, shown, sides, bannerText: bt.slice(0, 160), gone: !vis(b) };
})()`;
/* GUI-73 (the human, build 13: "the main page having to scroll for the XYs"). In the plug-in the bridge dims what this engine can't act
   on, and the line saying so stood on the page, so Main's stage lost 30 px and the XY ran 29 px past the window. Asserted, in plug-in
   mode on the stand-in bridge: Main's page area doesn't scroll; the morph pad and the XY are square and wholly inside it; the note shows,
   in the header beside the page's tabs, meeting no tab, the preset bar, the colours or the switches; and no note is left on a page.
   THE CONTROL: the same load with the 30 px line planted back on Main must read red, or the measure can't see a cut XY. */
const FIT = `(async () => {
  const wait = ms => new Promise(r => setTimeout(r, ms)), R = e => e ? e.getBoundingClientRect() : null, $ = id => document.getElementById(id);
  [...document.querySelectorAll('#pnav .pn-g')].find(b => b.textContent.trim() === 'Main')?.click(); await wait(500);
  const pages = $('pages'), pr = R(pages), inside = r => !!r && r.width > 0 && r.top >= pr.top - .5 && r.bottom <= pr.bottom + .5;
  const sq = e => { const r = R(e); return r && r.width > 0 ? { w: Math.round(r.width), h: Math.round(r.height), square: Math.abs(r.width - r.height) < 1, inside: inside(r) } : null; };
  const note = $('inertNote'), nr = note && !note.hidden ? R(note) : null, nav = R($('pnav'));
  const meet = (a, b) => a.left < b.right - .5 && b.left < a.right - .5 && a.top < b.bottom - .5 && b.top < a.bottom - .5;
  const others = [...document.querySelectorAll('#pnav .pn-g, #pnav .pn-p, .logo, .switches')].concat([$('presetHost'), $('colourHost')]).filter(Boolean);
  return { scroll: pages.scrollHeight - pages.clientHeight, pad: sq($('mainPad')), xy: sq($('mainXY')),
    note: nr ? { text: note.textContent, inHeader: !!nav && nr.top >= nav.top - .5 && nr.bottom <= nav.bottom + .5, clash: others.filter(e => meet(R(e), nr)).map(e => (e.id || e.className || e.tagName).toString().slice(0, 24)) } : null,
    onPages: pages.querySelectorAll('.inert-note').length };
})()`;
function fitVerdict(f, control, red, play) {   // play: the 1.0 page (GUI-100) dims nothing, so its header must carry no note
  if (!f) { red.push('Main fit (GUI-73): the plug-in-mode load never got far enough to measure Main'); return; }
  const bad = [];
  if (f.scroll > 0) bad.push(`its page area scrolls by ${f.scroll} px`);
  [['the morph pad', f.pad], ['the XY', f.xy]].forEach(([n, q]) => { if (!q) bad.push(n + ' is missing'); else if (!q.square || !q.inside) bad.push(`${n} is ${q.w} x ${q.h}${q.inside ? '' : ', not wholly inside the page'}`); });
  if (play) { if (f.note) bad.push('the header says some controls are dimmed ("' + f.note.text + '"), and the 1.0 page has none'); }
  else if (!f.note) bad.push('the dimmed-controls note is missing from the header');
  else { if (!f.note.inHeader) bad.push('the note is outside the header'); if (f.note.clash.length) bad.push('the note meets ' + f.note.clash.join(', ')); }
  if (f.onPages) bad.push(f.onPages + ' note(s) still on a page');
  if (bad.length) red.push('Main fit (GUI-73), in plug-in mode: ' + bad.join('; '));
  if (!control || !control.fit || !(control.fit.scroll > 0 || (control.fit.xy && !control.fit.xy.inside))) red.push('CONTROL: with a 30 px line planted back on Main, the fit check still read ' + (control && control.fit ? 'no scroll and the XY inside' : 'nothing') + ', so it can\u2019t see a cut XY');
}
/* GUI-74 (the human, 2026-11-25: B, "A plus a test strip", the filter in its own card before Scape). On the test plug-in's bridge
   (B711) the plug-in's own filter and Scape arrive as `preview.*` keys with descriptors in hello.preview, and the FX page draws a
   test strip, a Test filter card and Scape's card bound to them. Asserted, on a stand-in bridge that publishes the descriptors (Scape's
   keys read from shell-data's rack rows, so every rack control has one) and echoes each set:
     * the strip holds Scape on, Space, Decay, Tone, Mix, Era and the filter's six; the filter's card sits before Scape's; Scape's card
       has no rack control left and nothing dimmed;
     * a real mouse drag on Scape's Decay sends one gesture begin, sets on preview.scape.decay only, then one end;
     * a frame's value (host automation) repaints the knob;
     * PREVIEW-ONLY: after the drag, History's Undo is still off.
   CONTROLS: the same load with no hello.preview draws no strip and no filter card and leaves Scape's rack card dimmed; and a drag on
   a live engine knob (the first one showing on the Osc group's first page) turns Undo on, or the Undo reading proves nothing. */
const PV_DESC = (() => {
  const keys = [...new Set((readFileSync(join(ROOT, 'design/gui3/shell-data.js'), 'utf8').match(/"fx\.scape\.(verb|io)\.[a-zA-Z]+"/g) || []).map(k => k.slice(1, -1).replace(/^fx\.scape\.(verb|io)\./, '')))];
  const rows = [['on', 'Filter on', ['off', 'on']], ['mode', 'Filter mode', ['LP', 'BP', 'HP', 'Notch', 'Peak']], ['cutoff', 'Filter cutoff'], ['resonance', 'Filter resonance'], ['ring', 'Filter ring'], ['mix', 'Filter mix']]
    .map(([k, n, l]) => Object.assign({ key: 'preview.filter.' + k, name: n, min: 0, max: l ? l.length - 1 : 1, default: 0, stepped: !!l, unit: '' }, l ? { labels: l } : {}));
  rows.push({ key: 'preview.scape.on', name: 'Scape on', min: 0, max: 1, default: 0, stepped: true, labels: ['off', 'on'], unit: '' });
  keys.forEach(k => rows.push(k === 'era' || k === 'delayMotion' ? { key: 'preview.scape.' + k, name: 'Scape ' + k, min: 0, max: 1, default: 0, stepped: true, labels: k === 'era' ? ['clean', 'vintage'] : ['crossfade', 'glide'], unit: '' }
    : { key: 'preview.scape.' + k, name: 'Scape ' + k, min: k === 'decay' ? 0.2 : 0, max: k === 'decay' ? 12 : 1, default: k === 'decay' ? 2.2 : 0.5, stepped: false, unit: k === 'decay' ? 's' : '' }));
  return { value: 'v = (host - min) / (max - min)', rows };
})();
const NATIVE_PV = (frames, pv) => `window.__sent = []; window.hordeNativeSend = t => { const m = JSON.parse(t); window.__sent.push(m);
  const PV = ${JSON.stringify(pv)};
  if (m.type === 'hello') setTimeout(() => { const f = Object.assign({}, ${JSON.stringify(frames[0])}); if (PV) f.params = Object.assign({}, f.params || {}, Object.fromEntries(PV.rows.map(d => [d.key, (d.default - d.min) / (d.max - d.min)])));
    window.hordeNativeSnapshot(Object.assign(f, { ack: m.seq, hello: Object.assign({ build: 'stand-in', manifest_hash: m.manifest_hash, first_open: false }, PV ? { preview: PV } : {}), mismatch: null, plugin: { build: 'stand-in' } })); }, 0);
  if (m.type === 'set' && PV) { const pv = {}; for (const k in m.values) if (k.startsWith('preview.')) pv[k] = m.values[k]; if (Object.keys(pv).length) setTimeout(() => window.hordeNativeSnapshot({ ack: m.seq, params: pv }), 0); } };`;
const PV_OPEN = `(async () => {
  const wait = ms => new Promise(r => setTimeout(r, ms)), go = x => [...document.querySelectorAll('#pnav .pn-g')].find(b => b.textContent.trim() === x)?.click();
  go('FX'); await wait(900);
  const fx = document.getElementById('page-fx'), strip = fx.querySelector('.preview-strip'), sv = e => e ? [...e.querySelectorAll('[data-preview]')].map(x => x.dataset.preview) : [];
  const fCard = fx.querySelector('section[aria-label="FX · Test filter"]'), sCard = [...fx.querySelectorAll('section')].find(x => x.getAttribute('aria-label') === 'FX · Scape' || (x.querySelector('[data-key^="fx.scape."]') && !x.closest('.preview-sec')));
  const kn = sCard && sCard.querySelector('[data-preview="preview.scape.decay"]'); if (kn) kn.scrollIntoView({ block: 'center' }); await wait(200);
  const r = kn && kn.getBoundingClientRect();
  return { strip: sv(strip), filterCard: sv(fCard), before: !!(fCard && sCard && (fCard.compareDocumentPosition(sCard) & Node.DOCUMENT_POSITION_FOLLOWING)),
    scapeBound: sv(sCard).length, scapeRack: sCard ? sCard.querySelectorAll('[data-key^="fx.scape."]').length : -1, scapeInert: sCard ? sCard.querySelectorAll('.inert').length : -1,
    knob: r ? { x: Math.round(r.left + r.width / 2), y: Math.round(r.top + r.height / 2) } : null, mark: window.__sent.length };
})()`;
const PV_AFTER = mark => `(async () => {
  const wait = ms => new Promise(r => setTimeout(r, ms)), sent = window.__sent.slice(${mark});
  const seq = sent.filter(m => m.type === 'gesture' || m.type === 'set').map(m => m.type === 'gesture' ? m.phase + ':' + m.key : 'set:' + Object.keys(m.values).join(','));
  const last = window.__sent[window.__sent.length - 1].seq; window.hordeNativeSnapshot({ ack: last, params: { 'preview.scape.decay': 0.25 } }); await wait(300);
  const k = document.querySelector('#page-fx section[aria-label="FX · Scape"] [data-preview="preview.scape.decay"] [role="slider"]');
  const undo = () => { const b = [...document.querySelectorAll('.hist-bar button')].find(x => x.textContent.trim() === 'Undo'); return b ? !b.disabled : null; };
  [...document.querySelectorAll('#pnav .pn-g')].find(b => b.textContent.trim() === 'History')?.click(); await wait(400);
  return { seq, shown: k ? k.getAttribute('aria-valuetext') : null, undo: undo() };
})()`;
/* GUI-100: inside the plug-in play.js turns the shell into the 1.0 page. NO_PLAY withholds the row list it needs, so the shell loads as it was
   before: GUI-73's note and GUI-74's preview card are still asserted there, unchanged, and the 1.0 page's own assertions read red on it (control). */
const NO_PLAY = "Object.defineProperty(window, 'HORDE_PLAY_ROWS', { value: null, writable: false });";
const PLAY_LOOK = `(async () => {
  const wait = ms => new Promise(r => setTimeout(r, ms)); [...document.querySelectorAll('#pnav .pn-g')].find(b => b.textContent.trim() === 'FX')?.click(); await wait(900);
  const fx = document.getElementById('page-fx'), cards = [...fx.querySelectorAll('.play-fx > section')], scape = cards.find(c => c.getAttribute('aria-label') === 'FX · Scape'), rows = Object.fromEntries(GUI3_DATA.params.map(r => [r.key, r]));
  const rest = scape && scape.querySelector('.play-rest'), more = scape && [...scape.querySelectorAll('button')].find(b => b.textContent === 'More'), shut = rest ? rest.offsetHeight : -1; if (more) more.click(); await wait(200); const opened = rest ? rest.offsetHeight : -1;
  const kn = scape && scape.querySelector('[data-key$=".decay"] [role="slider"], [data-key$=".decay"][role="slider"]'); if (kn) kn.scrollIntoView({ block: 'center' }); await wait(200); const r = kn && kn.getBoundingClientRect();
  const undo = document.querySelector('.play-presets [aria-label="Undo"]');
  return { cards: cards.map(c => c.getAttribute('aria-label')), preview: document.querySelectorAll('[data-preview]').length, shut, opened, oscs: [1, 2, 3].filter(n => document.getElementById('page-osc' + n)).length,
    off: [...new Set([...document.querySelectorAll('.page [data-key]')].map(e => e.dataset.key).filter(k => /blade/i.test(k) || (rows[k] && rows[k].baked)))], undo: undo ? !undo.disabled : null,
    key: kn ? kn.closest('[data-key]').dataset.key : null, knob: r ? { x: Math.round(r.left + r.width / 2), y: Math.round(r.top + r.height / 2) } : null, mark: window.__sent.length };
})()`;
const PLAY_AFTER = (mark, key) => `(async () => {
  const wait = ms => new Promise(r => setTimeout(r, ms)), seq = window.__sent.slice(${mark}).filter(m => m.type === 'gesture' || m.type === 'set').map(m => m.type === 'gesture' ? m.phase + ':' + m.key : 'set:' + Object.keys(m.values).join(','));
  const k = () => { const e = document.querySelector('#page-fx [data-key="${key}"] [role="slider"], #page-fx [data-key="${key}"][role="slider"]'); return e ? e.getAttribute('aria-valuetext') : null; }, was = k(), undo = document.querySelector('.play-presets [aria-label="Undo"]'), can = undo ? !undo.disabled : null;
  const last = window.__sent[window.__sent.length - 1].seq; window.hordeNativeSnapshot({ ack: last, params: { '${key}': 0.03 } }); await wait(300);
  return { seq, was, shown: k(), undo: can };
})()`;
/* What only the plug-in can say (GUI-100 A1): which effects this build holds and a late one's option names, the user's presets, the undo's next
   step. The card is read before the rack is described, with it, and with the module gone; the presets after a frame that names only the current one. */
const PLAY_SAID = `(async () => {
  const wait = ms => new Promise(r => setTimeout(r, ms)), say = async f => { window.hordeNativeSnapshot(Object.assign({ ack: window.__sent[window.__sent.length - 1].seq }, f)); await wait(300); };
  const late = HORDE_PLAY_ROWS.slots.find(s => s.late), card = [...document.querySelectorAll('#page-fx .play-fx > section')].find(c => c.getAttribute('aria-label') === 'FX · ' + late.name), names = ['One', 'Two', 'Three', 'Four', 'Five'];
  const read = () => ({ says: /Not in this build/.test(card.innerText), live: [...card.querySelectorAll('button, select, [role="slider"]')].filter(e => e.getClientRects().length).length, names: [...card.querySelectorAll('select')].map(s => [...s.options].map(o => o.text).join())[0] });
  const pick = HORDE_PLAY_ROWS.rows.find(r => r.key.startsWith('fx/' + late.slot + '/') && /patch$/.test(r.key)).key, rack = slots => say({ hello: { build: 'stand-in', manifest_hash: GUI3_DATA.manifest_hash, slots: { refused: [], slots } } });
  const unsaid = read(); await rack([{ slot: late.slot, module: late.module, usable: true, keys: [{ key: pick, labels: names }] }]); const here = read(), at = window.__sent.length, s = card.querySelector('select');
  s.value = '3'; s.dispatchEvent(new Event('change', { bubbles: true })); await wait(200); const sent = window.__sent.slice(at).filter(m => m.type === 'set').map(m => m.values[pick]); await rack([]); const gone = read();
  const asks = window.__sent.slice(0, 4).map(m => m.type + (m.op ? '/' + m.op : ''));
  await say({ library: { presets: [{ name: 'Glass', author: '', favourite: false, readable: true, why: '' }], trash: [], current: { name: 'Glass', user: true, edited: false } }, history: { undo: { kind: 'library', key: '', label: 'Load Glass' }, redo: null } });
  await say({ library: { current: { name: 'Glass', user: true, edited: true } } }); document.querySelector('#presetHost .pb-name').click(); await wait(200);
  const list = (document.querySelector('.play-list') || {}).innerText || ''; return { unsaid, here, gone, sent, asks, order: [...document.querySelectorAll('#page-fx .play-fx > section')].map(c => c.getAttribute('aria-label').slice(5)).join(), rack: HORDE_PLAY_ROWS.slots.slice().sort((a, b) => a.chain - b.chain).map(s => s.name).join(),
    listed: /Glass/.test(list), undo: document.querySelector('.play-presets [aria-label="Undo"]').title };
})()`;
/* The preset menu stands inside the device with no name cut short, and an LFO's Triplets and Dotted filter its Division menu (RC-7.4) in all
   four combinations: real clicks on the switches, the chosen row kept when its switch goes off, and no division sent by a switch. */
const BANK_NAMES = ((t, d) => t.patches.map(x => x.name).concat(d.presets.map(x => 'Demo (morph): ' + x.name)))(...['test_bank', 'demo_bank'].map(f => JSON.parse(readFileSync(join(ROOT, '../tools/engine-preview/' + f + '.json'), 'utf8'))));   // the names the plug-in sends
const PLAY_MENUS = `(async () => {
  const wait = ms => new Promise(r => setTimeout(r, ms)), say = async f => { window.hordeNativeSnapshot(Object.assign({ ack: window.__sent[window.__sent.length - 1].seq }, f)); await wait(250); };
  await say({ presets: { names: ${JSON.stringify(BANK_NAMES)}, index: 0 } });
  const bar = document.querySelector('#presetHost .pb-name'); if (!document.querySelector('.play-list')) { bar.click(); await wait(200); }
  const list = document.querySelector('.play-list'), L = list && list.getBoundingClientRect(), W = document.getElementById('win').getBoundingClientRect();
  const menu = list && { left: Math.round(L.left - W.left), right: Math.round(W.right - L.right), down: Math.round(W.bottom - L.bottom), names: list.querySelectorAll('.play-cols > :last-child .pb-item').length, side: list.scrollWidth - list.clientWidth,
    cut: [...list.querySelectorAll('.pb-item')].filter(e => e.scrollWidth > e.clientWidth || e.getBoundingClientRect().right > W.right).map(e => e.textContent) };
  if (list) bar.click();
  [...document.querySelectorAll('#pnav .pn-g')].find(b => b.textContent.trim() === 'Mod')?.click(); await wait(500);
  const lfos = []; for (const n of [1, 2, 3, 4]) {
    const q = s => document.querySelector('#page-mod [data-key="lfo' + n + '.' + s + '"]'), src = [...document.querySelectorAll('#page-mod button, #page-mod [role="option"], #page-mod [role="tab"], #page-mod [tabindex]')].find(e => e.textContent.trim().startsWith('LFO ' + n));
    if (!q('division') && src) { src.click(); await wait(300); }
    const sel = q('division') && q('division').querySelector('select'), press = async s => { q(s).querySelector('button').click(); await wait(200); }, rows = () => [...sel.options].map(o => o.text).join();
    if (!sel || !q('triplet') || !q('dotted')) { lfos.push({ n, missing: true }); continue; }
    await say({ params: { ['lfo' + n + '.sync']: 1 } });
    const at = window.__sent.length, none = rows(); await press('triplet'); const t = rows(); await press('dotted'); const both = rows(); await press('triplet'); const d = rows(); await press('dotted'); const back = rows();
    const moved = window.__sent.slice(at).some(m => m.type === 'set' && ('lfo' + n + '.division') in m.values);
    await press('triplet'); const one = [...sel.options].find(o => o.text === '1/8T'); if (one) { sel.value = one.value; sel.dispatchEvent(new Event('change', { bubbles: true })); await wait(200); }
    const sets = window.__sent.filter(m => m.type === 'set' && ('lfo' + n + '.division') in m.values), sent = sets.length ? sets[sets.length - 1].values['lfo' + n + '.division'] : null;
    await press('triplet'); const kept = sel.selectedOptions[0] && sel.selectedOptions[0].text, left = rows();
    lfos.push({ n, none, t, d, both, back, moved, sent, kept, left });
  }
  // the morph step's own Division menu, under Stepped and Sync, set by its own controls and put back after
  [...document.querySelectorAll('#pnav .pn-g')].find(b => b.textContent.trim() === 'Morph')?.click(); await wait(500);
  const g = s => document.querySelector('#page-morph [data-key="morph.' + s + '"]'), radios = () => [...g('law').querySelectorAll('[role="radio"]')], law = async i => { radios()[i].click(); await wait(200); }, flip = async s => { g(s).querySelector('button').click(); await wait(200); };
  const ms = g('stepDivision') && g('stepDivision').querySelector('select'); let step = { missing: true };
  if (ms && g('stepTriplet') && g('stepDotted')) { const was = radios().findIndex(b => b.getAttribute('aria-checked') === 'true'), rows = () => [...ms.options].map(o => o.text).join(), D = 'morph.stepDivision';
    await law(window.GUI3_DATA.params.find(r => r.key === 'morph.law').options.indexOf('Stepped')); await flip('stepSync'); const at = window.__sent.length, none = rows(); await flip('stepTriplet'); const t = rows(); await flip('stepDotted'); const both = rows(); await flip('stepTriplet'); const d = rows(); await flip('stepDotted'); const back = rows();
    const moved = window.__sent.slice(at).some(m => m.type === 'morph' && D in m.settings), idle = g('stepDivision').classList.contains('idle');
    await flip('stepTriplet'); const one = [...ms.options].find(o => o.text === '1/8T'); if (one) { ms.value = one.value; ms.dispatchEvent(new Event('change', { bubbles: true })); await wait(200); }
    const sets = window.__sent.filter(m => m.type === 'morph' && D in m.settings), sent = sets.length ? sets[sets.length - 1].settings[D] : null; await flip('stepTriplet'); const kept = ms.selectedOptions[0] && ms.selectedOptions[0].text, left = rows();
    step = { none, t, d, both, back, moved, sent, kept, left, idle }; await flip('stepSync'); await law(was); }
  return { menu, lfos, step };
})()`;
const DIVS = ['1/32', '1/16T', '1/32D', '1/16', '1/8T', '1/16D', '1/8', '1/4T', '1/8D', '1/4', '1/2T', '1/4D', '1/2', '1 bar T', '1/2D', '1 bar', '2 bars T', '1 bar D', '2 bars', '4 bars T', '2 bars D', '4 bars'];   // RC-7.4's table, in its order
function menuFaults(m) {
  if (!m) return ['the page never got far enough to open its menus'];
  const bad = [], list = (t, d, now) => DIVS.filter(x => x === now || (/T$/.test(x) ? t : /D$/.test(x) ? d : true)).join(), p = m.menu;
  if (!p) bad.push('the preset bar opened no menu');
  else if (p.left < 0 || p.right < 0 || p.down < 0 || p.side > 0 || p.cut.length || p.names !== BANK_NAMES.length) bad.push(`the preset menu is not whole inside the window: ${p.left} px from its left, ${p.right} from its right, ${p.down} from its foot, ${p.names} factory names, ${p.cut.length} cut short (${p.cut.slice(0, 3).join(', ')})`);
  m.lfos.map(l => ({ ...l, who: 'LFO ' + l.n })).concat({ ...m.step, who: 'the morph step' }).forEach(l => {
    if (l.missing) { bad.push(`${l.who} shows no Division, Triplets and Dotted together`); return; }
    if (l.none !== list(0, 0) || l.t !== list(1, 0) || l.d !== list(0, 1) || l.both !== list(1, 1) || l.back !== l.none) bad.push(`${l.who}'s Triplets and Dotted don't filter its Division menu: ${[l.none, l.t, l.d, l.both].map(x => x.split(',').length).join('/')} rows, not 8/15/15/22, or the wrong ones`);
    if (l.idle) bad.push(`${l.who}: its Division stayed idle with Sync on, so nothing here was heard`);
    if (l.moved) bad.push(`${l.who}: a menu switch sent a division`);
    if (l.sent === null || Math.abs(l.sent - 4 / 21) > 1e-9 || l.kept !== '1/8T' || l.left !== list(0, 0, '1/8T')) bad.push(`${l.who}: 1/8T sent ${l.sent} and reads ${l.kept} with Triplets off again`);
  });
  return bad;
}
/* GUI-100 A2: a pad drag is one touch to the host on both axes, begun before the first value and ended after the last. Real drags on a hosted
   effect's pad, on Main's Morph pad and on the Morph page's (pressed off the puck), then a click on a corner's pin, which touches nothing. */
const PAD_AT = {
  effect: `(async () => { const wait = ms => new Promise(r => setTimeout(r, ms)), late = HORDE_PLAY_ROWS.slots.find(s => s.late), patch = HORDE_PLAY_ROWS.rows.find(r => r.key.startsWith('fx/' + late.slot + '/') && /patch$/.test(r.key)).key;
    window.hordeNativeSnapshot({ ack: window.__sent[window.__sent.length - 1].seq, hello: { build: 'stand-in', manifest_hash: GUI3_DATA.manifest_hash, slots: { refused: [], slots: [{ slot: late.slot, module: late.module, usable: true, keys: [{ key: patch, labels: ['One', 'Two', 'Three', 'Four', 'Five'] }] }] } } });
    [...document.querySelectorAll('#pnav .pn-g')].find(b => b.textContent.trim() === 'FX').click(); await wait(600); const el = document.querySelector('#page-fx .play-xy'); el.scrollIntoView({ block: 'center' }); await wait(200); const r = el.getBoundingClientRect(); return { x: r.left, y: r.top, w: r.width, h: r.height, keys: HORDE_PLAY.pads[late.module] }; })()`,
  ...Object.fromEntries([['main', 'Main', '#mainPad #padHost'], ['morph', 'Morph', '#morphPad']].map(([id, nav, sel]) => [id, `(async () => { const wait = ms => new Promise(r => setTimeout(r, ms)); if (document.getElementById('morphOn').getAttribute('aria-checked') !== 'true') document.getElementById('morphOn').click();
    [...document.querySelectorAll('#pnav .pn-g')].find(b => b.textContent.trim() === '${nav}').click(); await wait(900); const el = document.querySelector('${sel}'), r = el.getBoundingClientRect(), c = el.querySelector('.corner').getBoundingClientRect(); return { x: r.left, y: r.top, w: r.width, h: r.height, keys: ['morph.x', 'morph.y'], pin: [c.left + c.width / 2, c.top + c.height / 2] }; })()`])) };
async function padDrags(b) {
  const out = {}, mark = () => b.evalIn('window.__sent.length'), ev = (type, x, y, buttons) => b.call('Input.dispatchMouseEvent', { type, x, y, button: buttons || type === 'mouseReleased' ? 'left' : 'none', buttons, clickCount: 1 });
  const since = (n, keys) => b.evalIn(`window.__sent.slice(${n}).map(m => m.type === 'gesture' ? m.phase + ':' + m.key : m.type === 'position' ? 'at:' + m.x.toFixed(3) + ',' + m.y.toFixed(3) : m.type === 'set' && Object.keys(m.values).some(k => ${JSON.stringify(keys)}.includes(k)) ? 'at:' + Object.entries(m.values).map(([k, v]) => k + '=' + v.toFixed(3)).join() : null).filter(Boolean)`);
  for (const id of ['effect', 'main', 'morph']) {
    const p = await b.evalIn(PAD_AT[id]), n = await mark(), X = i => p.x + p.w * (.3 + i * .05), Y = i => p.y + p.h * (.35 + i * .03);
    await ev('mouseMoved', X(0), Y(0), 0); await ev('mousePressed', X(0), Y(0), 1); await sleep(60); for (let i = 1; i <= 8; i++) { await ev('mouseMoved', X(i), Y(i), 1); await sleep(30); } await ev('mouseReleased', X(8), Y(8), 0); await sleep(300);
    out[id] = { keys: p.keys, seq: await since(n, p.keys) };
    if (p.pin) { const q = await mark(); await ev('mouseMoved', p.pin[0], p.pin[1], 0); await ev('mousePressed', p.pin[0], p.pin[1], 1); await ev('mouseReleased', p.pin[0], p.pin[1], 0); await sleep(200); out[id].pin = (await since(q, p.keys)).filter(x => !x.startsWith('at:'));
      await ev('mousePressed', p.pin[0], p.pin[1], 1); await ev('mouseReleased', p.pin[0], p.pin[1], 0); await sleep(100); }   // the pin off again
  }
  return out;
}
function padFaults(d) {
  if (!d) return ['the page never got far enough to drag a pad'];
  const bad = []; Object.entries(d).forEach(([id, { keys, seq, pin }]) => {
    const n = w => keys.map(k => seq.filter(x => x === w + ':' + k).length), ats = seq.filter(x => x.startsWith('at:')).length, mid = seq.slice(2, -2);
    if (n('begin').join() !== '1,1' || n('end').join() !== '1,1' || ats < 4 || mid.some(x => !x.startsWith('at:'))) bad.push(`a drag on the ${id} pad sent ${n('begin').join('+')} begins and ${n('end').join('+')} ends around ${ats} values, not one of each per axis with every value between them: ${seq.slice(0, 3).join(' ')} \u2026 ${seq.slice(-3).join(' ')}`);
    if (pin && pin.length) bad.push(`a click on a corner\u2019s pin on the ${id} pad sent ${pin.join(' ')}`);
  });
  return bad;
}
/* The control's page: the kit's own left edge back on the menu, a Division menu no switch filters, and pads that hold no touch. */
/* GUI-100 A3: what the 1.0 page says in words. Every control and section on every page is hovered, as a player would, and its box read. Each must
   say something, and neither the box nor anything else written on a page may hold a ruling number, a spec clause, a row key or a lab word. The
   Wave buttons leave out Pulse until a sound uses it, writing every index as before; the CPU cost of High stands on the Set page. The
   CONTROL is the page with one sentence gone, a clause number in another, no menu filter and no cost (MENU_PLANT), which must read red on all four. */
const PLAY_WORDS = `(async () => {
  const wait = ms => new Promise(r => setTimeout(r, ms)), T = id => document.getElementById(id).textContent, say = async f => { window.hordeNativeSnapshot(Object.assign({ ack: window.__sent[window.__sent.length - 1].seq }, f)); await wait(250); };
  const code = /\\b(ADR|GUI|GB|GN|RC|IF|PA|MO|SW|SN|VO|LF|MS|MD|RS|WT|SPEC)-\\d|\\bB\\d{2,}\\b|\\bMOCK\\b|\\bSAMPLE\\b|\\bmanifest\\b|\\bstructural rows\\b|\\u00a7|\\bspec\\b|\\[Q\\d|\\b(osc\\d|env\\d|lfo\\d|voice|morph|sub|noise|filter\\d?|glide|fx\\/\\d)\\.[a-z]/i;
  const silent = [], coded = new Set(), lost = [], seen = new Set(), nav = () => [...document.querySelectorAll('#pnav button')], cur = () => (([...document.querySelectorAll('.page')].find(x => !x.hidden) || {}).id || '').slice(5);
  const go = async p => { const L = p.id === 'settings' ? 'set' : p.label.toLowerCase(), hit = () => nav().find(b => b.textContent.trim().toLowerCase() === L); if (!hit()) { const o = nav().find(b => b.textContent.trim() === 'Osc'); if (o) o.click(); await wait(150); } if (hit()) hit().click(); await wait(350); if (cur() !== p.id) lost.push(p.id + ' (got ' + cur() + ')'); };
  const over = e => e.dispatchEvent(new PointerEvent('pointerover', { bubbles: true })), box = () => ['infoName', 'infoTag', 'infoKey', 'infoText', 'infoMeta', 'infoLive'].map(T);
  const open = n => { const e = [...document.querySelectorAll('#page-mod button, #page-mod [role="option"], #page-mod [role="tab"], #page-mod [tabindex]')].find(e => e.textContent.trim().startsWith(n)); if (e) e.click(); };   // the Mod page mounts one source's controls at a time
  for (const [p, src] of window.GUI3_DATA.pages.flatMap(p => p.id === 'mod' ? ['ENV 2', 'ENV 3', 'LFO 1', 'LFO 2', 'LFO 3', 'LFO 4'].map(n => [p, n]) : [[p, null]])) { await go(p); if (src) { open(src); await wait(300); } const pg = document.getElementById('page-' + p.id);
    for (const e of pg.querySelectorAll('[data-key]')) { over(e); const t = box(); seen.add(e.dataset.key); if (!t[3]) silent.push(e.dataset.key); if (code.test(t.join(' | '))) coded.add(e.dataset.key + ': ' + t.join(' | ').slice(0, 90)); }
    for (const e of pg.querySelectorAll('[data-section]')) { over(e); const t = box(); if (!t[3]) silent.push('section ' + e.dataset.section); if (code.test(t.join(' | '))) coded.add('section ' + e.dataset.section + ': ' + t.join(' | ').slice(0, 90)); }
    pg.querySelectorAll('*').forEach(e => { const s = [...e.childNodes].filter(x => x.nodeType === 3).map(x => x.data).join(' '); [s, e.title || ''].forEach(x => { if (code.test(x)) coded.add('on ' + p.id + ': ' + x.trim().slice(0, 90)); }); }); }
  const keys = new Set(window.GUI3_DATA.pages.flatMap(p => p.groups.flatMap(g => g.controls.map(c => c.key)))), unseen = [...keys].filter(k => !seen.has(k));
  const sub = window.GUI3_DATA.pages.find(p => p.id === 'sub'); await go(sub);
  const waves = () => [...document.querySelectorAll('#page-sub .pv-grid [data-key="sub.wave"] [role="radio"]')].filter(b => b.getClientRects().length).map(b => b.title).join();
  await say({ params: { 'sub.wave': 3 / 6 } }); const without = waves(), at = window.__sent.length, sq = [...document.querySelectorAll('#page-sub .pv-grid [data-key="sub.wave"] [role="radio"]')].find(b => b.title === 'bump'); if (sq) sq.click(); await wait(200);
  const wrote = (window.__sent.slice(at).find(m => (m.type === 'set' || m.type === 'corner') && 'sub.wave' in m.values) || { values: {} }).values['sub.wave']; await say({ params: { 'sub.wave': 4 / 6 } }); const used = waves();
  await go(window.GUI3_DATA.pages.find(p => p.id === 'settings')); const cost = /uses more CPU/.test(document.getElementById('page-settings').textContent);
  const vol = window.GUI3_DATA.params.find(r => r.key === 'fx/3/io.outGain'), volume = [0, .5, vol.default_v].map(v => window.GUI3Engine.display(vol, v)).join();
  return { n: seen.size, silent, coded: [...coded], lost, unseen, without, wrote, used, cost, volume };
})()`;
function wordFaults(w) {
  if (!w) return ['the page’s words were never read'];
  const bad = [], few = a => a.slice(0, 4).join('; ') + (a.length > 4 ? ` and ${a.length - 4} more` : '');
  if (w.lost.length) bad.push('pages not reached: ' + few(w.lost));
  if (w.n < 300 || w.unseen.length) bad.push(`${w.n} controls read, ${w.unseen.length} never met (${few(w.unseen)})`);
  if (w.silent.length) bad.push('no words for ' + few(w.silent));
  if (w.coded.length) bad.push('developer text: ' + few(w.coded));
  if (w.without !== 'sine,triangle,square,saw,bump,smooth square' || w.used !== 'sine,triangle,square,saw,pulse,bump,smooth square' || !(Math.abs(w.wrote - 5 / 6) < 1e-6)) bad.push(`the Wave buttons read ${w.without}, with Pulse in use ${w.used}, and Bump wrote ${w.wrote}`);
  if (w.volume !== '\u221224.00 dB,\u221212.00 dB,0.00 dB') bad.push('the limiter\u2019s Volume reads ' + w.volume + ' at the bottom, the middle and its default, not what the rack plays there');
  if (!w.cost) bad.push('nothing beside Quality says what High costs');
  return bad;
}
const WORD_PLANT = [["'env#.attack': 'Time from the start of a note to full level.', ", ''], ["'Time from full level down to Sustain.'", "'Time from full level down to Sustain (VO-8).'"], ["text: 'High quality uses more CPU.'", "text: ''"], ["cut = q.law === 'io-cut';", 'cut = false;']];
const PAD_PLANT = [["dev.begin(path + ' (drag)', keys)", "dev.begin(path + ' (drag)')"], ['if (!HOST || on === padHeld', 'if (HOST || on === padHeld']];
const MENU_PLANT = [...PAD_PLANT, ...WORD_PLANT, ['.play-presets .play-list {', '.play-list {'], ['const offer = offered(row), sel', 'const offer = null, sel']];
function menuVerdict(r, plant, red) {
  const pads = padFaults(r.pads), padSeen = padFaults(plant.pads); if (pads.length) red.push('The 1.0 page\u2019s pads: ' + pads.join('; '));
  if (padSeen.filter(x => /0\+0 begins/.test(x)).length !== 3) red.push('CONTROL: with the pads\u2019 touches withheld the page read ' + (padSeen.join('; ') || 'clean') + ', so the count of touches proves nothing');
  const words = wordFaults(r.words), wordSeen = wordFaults(plant.words).join('; '); if (words.length) red.push('The 1.0 page\u2019s words: ' + words.join('; '));
  if (!/developer text/.test(wordSeen) || !/Wave buttons/.test(wordSeen) || !/what High costs/.test(wordSeen) || !/limiter\u2019s Volume/.test(wordSeen) || !/no words for/.test(wordSeen)) red.push('CONTROL: with a sentence gone, a clause number in another, and the Wave filter, the cost and the limiter’s gain law withheld, the page read ' + (wordSeen || 'clean') + ', so the reading of its words proves nothing');
  const bad = menuFaults(r.menus), seen = menuFaults(plant.menus).join('; '); if (bad.length) red.push('The 1.0 page\u2019s menus: ' + bad.join('; '));
  if (!/not whole inside/.test(seen) || (seen.match(/don't filter/g) || []).length !== 5) red.push('CONTROL: with both menu fixes withheld the page read ' + (seen || 'clean') + ', so these assertions prove nothing');
}
async function runPlay(chrome, url, frames, off) {
  const dir = await mkdtemp(join(tmpdir(), 'gui3-play-')), b = await cdp(chrome, dir);
  try {
    await b.call('Page.addScriptToEvaluateOnNewDocument', { source: (off ? NO_PLAY : '') + NATIVE_PV(frames, PV_DESC) });
    await b.call('Page.navigate', { url });
    let ready = false; for (let i = 0; i < 60 && !ready; i++) { await sleep(500); try { ready = await b.evalIn(`!!(window.__sent || []).length && !!document.querySelector('#presetHost .pb-name')`); } catch {} }
    if (!ready) return { ready }; await sleep(800);
    const at = await b.evalIn(PLAY_LOOK); if (!at || !at.knob) return { ready, at };
    const { x, y } = at.knob, ev = (type, yy, buttons) => b.call('Input.dispatchMouseEvent', { type, x, y: yy, button: buttons || type === 'mouseReleased' ? 'left' : 'none', buttons, clickCount: 1 });
    await ev('mouseMoved', y, 0); await ev('mousePressed', y, 1); for (let i = 1; i <= 10; i++) await ev('mouseMoved', y - i * 4, 1); await ev('mouseReleased', y - 40, 0); await sleep(300);
    return { ready, at, after: await b.evalIn(PLAY_AFTER(at.mark, at.key)), said: await b.evalIn(PLAY_SAID), menus: off ? null : await b.evalIn(PLAY_MENUS), pads: off ? null : await padDrags(b), words: off ? null : await b.evalIn(PLAY_WORDS), thrown: b.events.filter(e => e.method === 'Runtime.exceptionThrown').length };
  } finally { b.ws.close(); b.proc.kill(); await sleep(200); await rm(dir, { recursive: true, force: true }); }
}
function playFaults(r) {
  if (!r.ready || !r.at) return ['the page never got far enough to look'];
  const a = r.at, bad = [], want = ['Filter', 'Scape', 'Echo', 'Drive', 'EQ', 'Mangle', 'Compressor', 'Limiter'].map(n => 'FX · ' + n), q = r.after ? r.after.seq : [], sets = q.filter(x => x.startsWith('set:'));
  if (want.some(n => !a.cards.includes(n))) bad.push('the FX page lacks ' + want.filter(n => !a.cards.includes(n)).join(', '));
  if (a.preview) bad.push(a.preview + ' preview control(s) drawn beside the effects themselves');
  if (a.oscs !== 3) bad.push(a.oscs + ' oscillator pages, not 3');
  if (a.off.length) bad.push('controls the scope baked or removed are on a page: ' + a.off.slice(0, 6).join(', '));
  if (a.shut !== 0 || !(a.opened > 20)) bad.push(`More took Scape’s other controls from ${a.shut} px to ${a.opened} px`);
  if (!a.knob) bad.push('no Decay knob on Scape’s card');
  else if (q[0] !== 'begin:' + a.key || q[q.length - 1] !== 'end:' + a.key || !sets.length || sets.some(x => x !== 'set:' + a.key) || q.filter(x => x.startsWith('begin')).length !== 1) bad.push('a drag on Decay sent ' + JSON.stringify(q) + ', not one begin, its sets, one end');
  if (r.after && (!r.after.shown || r.after.shown === r.after.was)) bad.push('a frame’s Decay left the knob reading ' + JSON.stringify(r.after.shown));
  if (a.undo !== false || !r.after || r.after.undo !== true) bad.push('Undo read ' + a.undo + ' before the drag and ' + (r.after && r.after.undo) + ' after it, not false then true');
  const s = r.said;
  if (s) {
    if (!s.unsaid.says || s.unsaid.live || !s.gone.says || s.gone.live) bad.push('an effect this build lacks doesn’t say so, or holds something to press: ' + JSON.stringify([s.unsaid, s.gone]));
    if (s.here.says || !s.here.live || s.here.names !== 'One,Two,Three,Four,Five' || s.sent.length !== 1 || Math.abs(s.sent[0] - .75) > 1e-9) bad.push('a late effect the plug-in describes reads ' + JSON.stringify(s.here) + ' and its fourth of five options sent ' + JSON.stringify(s.sent));
    if (s.order !== s.rack) bad.push('the effect cards run ' + s.order + ', and the rack ' + s.rack);
    if (s.asks[0] !== 'hello' || !s.asks.includes('library/list')) bad.push('no library/list after hello, so the plug-in’s presets and undo stay off: ' + s.asks.join(' '));
    if (!s.listed) bad.push('a frame naming only the current preset emptied the preset list');
    if (s.undo !== 'Undo: Load Glass') bad.push('the next undo step reads "' + s.undo + '"');
  }
  if (r.thrown) bad.push(r.thrown + ' uncaught error(s)');
  return bad;
}
function playVerdict(r, off, red) {
  const bad = playFaults(r), plant = playFaults(off).join('; '); if (bad.length) red.push('The 1.0 page (GUI-100), on the bridge: ' + bad.join('; '));
  if (!/lacks/.test(plant) || !/baked or removed/.test(plant) || !/not 3/.test(plant)) red.push('CONTROL: with the 1.0 layer withheld the page still read ' + (plant || 'clean') + ', so its assertions prove nothing');
}
async function runPreview(chrome, url, frames, pv, engineDrag) {
  const dir = await mkdtemp(join(tmpdir(), 'gui3-preview-')), b = await cdp(chrome, dir);
  try {
    await b.call('Page.addScriptToEvaluateOnNewDocument', { source: NO_PLAY + NATIVE_PV(frames, pv) });
    await b.call('Page.navigate', { url });
    let ready = false; for (let i = 0; i < 60 && !ready; i++) { await sleep(500); try { ready = await b.evalIn(`!!(window.__sent || []).length && !!document.querySelector('#presetHost .pb-name')`); } catch {} }
    if (!ready) return { ready };
    await sleep(800);
    let at;
    if (engineDrag) {   // the control: a drag on an engine knob must turn Undo on
      await b.evalIn(`[...document.querySelectorAll('#pnav .pn-g')].find(b => b.textContent.trim() === 'Osc')?.click()`); await sleep(600);
      at = await b.evalIn(`(() => { const e = [...document.querySelectorAll('.page:not([hidden]) .ctl[data-w="knob"] [role="slider"]')].find(x => x.getClientRects().length && !x.closest('.inert, .idle')); if (!e) return null; e.scrollIntoView({ block: 'center' }); const r = e.getBoundingClientRect(); return { knob: { x: Math.round(r.left + r.width / 2), y: Math.round(r.top + r.height / 2) }, key: e.closest('[data-key]').dataset.key, mark: window.__sent.length }; })()`);   // the first live engine knob on the Osc group's first page
    } else at = await b.evalIn(PV_OPEN);
    if (at && at.knob) {
      const { x, y } = at.knob;
      await b.call('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y });
      await b.call('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', buttons: 1, clickCount: 1 });
      for (let i = 1; i <= 10; i++) await b.call('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y: y - i * 4, button: 'left', buttons: 1 });
      await b.call('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y: y - 40, button: 'left', buttons: 0, clickCount: 1 });
      await sleep(300);
    }
    return { ready, at, after: at ? await b.evalIn(PV_AFTER(at.mark)) : null };
  } finally { b.ws.close(); b.proc.kill(); await sleep(200); await rm(dir, { recursive: true, force: true }); }
}
function previewVerdict(r, none, eng, red) {
  const pre = 'Scape panel (GUI-74), on the bridge: ', want = ['preview.scape.on', 'preview.scape.size', 'preview.scape.decay', 'preview.scape.damp', 'preview.scape.mix', 'preview.scape.era', ...['on', 'mode', 'cutoff', 'resonance', 'ring', 'mix'].map(k => 'preview.filter.' + k)];
  if (!r.ready || !r.at) { red.push(pre + 'the page never got far enough to look'); return; }
  const a = r.at, bad = [], scapeKeys = PV_DESC.rows.filter(d => d.key.startsWith('preview.scape.') && d.key !== 'preview.scape.on').length;
  const miss = want.filter(k => !a.strip.includes(k)); if (miss.length) bad.push('the strip lacks ' + miss.join(', '));
  if (a.filterCard.length < 5) bad.push(`the Test filter card holds ${a.filterCard.length} controls, not 5`);
  if (!a.before) bad.push('the Test filter card is not before Scape’s');
  if (a.scapeBound !== scapeKeys || a.scapeRack || a.scapeInert) bad.push(`Scape’s card binds ${a.scapeBound} of ${scapeKeys}, with ${a.scapeRack} rack control(s) left and ${a.scapeInert} dimmed`);
  const q = r.after ? r.after.seq : [], sets = q.filter(x => x.startsWith('set:'));
  if (!a.knob) bad.push('no Decay knob to drag');
  else if (q[0] !== 'begin:preview.scape.decay' || q[q.length - 1] !== 'end:preview.scape.decay' || !sets.length || sets.some(x => x !== 'set:preview.scape.decay') || q.filter(x => x.startsWith('begin')).length !== 1) bad.push('a drag on Decay sent ' + JSON.stringify(q) + ', not one begin, its sets, one end');
  if (!r.after || !/3\.15/.test(r.after.shown || '')) bad.push('a frame’s Decay of 0.25 (3.15 s) shows as ' + JSON.stringify(r.after && r.after.shown));
  if (!r.after || r.after.undo !== false) bad.push('after the drag Undo reads ' + (r.after ? r.after.undo : 'nothing') + ', so a preview edit reached the patch’s history');
  if (bad.length) red.push(pre + bad.join('; '));
  if (!none.ready || !none.at || none.at.strip.length || none.at.filterCard.length || !none.at.scapeRack || !none.at.scapeInert) red.push('CONTROL: with no hello.preview the FX page still drew ' + JSON.stringify(none.at && { strip: none.at.strip.length, filter: none.at.filterCard.length, rack: none.at.scapeRack, inert: none.at.scapeInert }) + ', so the panel’s reading proves nothing');
  if (!eng.ready || !eng.after || eng.after.undo !== true) red.push('CONTROL: a drag on the engine knob ' + (eng.at && eng.at.key) + ' left Undo ' + (eng.after ? eng.after.undo : 'unread') + ', so "Undo stays off" proves nothing');
}
async function runNative(chrome, url, frames, noFrames, plantCss, off) {
  const dir = await mkdtemp(join(tmpdir(), 'gui3-native-')), b = await cdp(chrome, dir);
  try {
    // noFrames: a window that draws no frames (offscreen, or not yet attached: the lead's first window test). requestAnimationFrame never calls back.
    await b.call('Page.addScriptToEvaluateOnNewDocument', { source: (off ? NO_PLAY : '') + (noFrames ? 'window.requestAnimationFrame = () => 0;' : '') + NATIVE(frames) + 'window.__csp = []; document.addEventListener("securitypolicyviolation", e => window.__csp.push(e.violatedDirective + " " + (e.blockedURI || "inline")));' +
      (plantCss ? `document.addEventListener('DOMContentLoaded', () => { const s = document.createElement('style'); s.textContent = ${JSON.stringify(plantCss)}; document.head.append(s); });` : '') });
    await b.call('Page.navigate', { url });
    let ready = false; for (let i = 0; i < 60 && !ready; i++) { await sleep(500); try { ready = await b.evalIn(noFrames ? `!!(window.__sent || []).length && !!document.querySelector('#presetHost .pb-name')` : `/Ready/.test((document.getElementById('status') || {}).textContent || '') && !!(window.__sent || []).length`); } catch {} }
    const thrown = b.events.filter(e => e.method === 'Runtime.exceptionThrown').map(e => (e.params.exceptionDetails.exception || {}).description || e.params.exceptionDetails.text);
    return { ready, thrown, n: ready ? await b.evalIn(NPROBE) : null, fit: ready && !noFrames ? await b.evalIn(FIT) : null, csp: await b.evalIn('window.__csp || []').catch(() => ['unreadable']) };
  } finally { b.ws.close(); b.proc.kill(); await sleep(200); await rm(dir, { recursive: true, force: true }); }
}
function nativeVerdict(r, red, frames, noFrames) {
  const first = frames.find(f => f.presets) || {}, names = (first.presets || {}).names || [], at = (first.presets || {}).index || 0;
  if (noFrames) {
    if (!r.ready) { red.push('plug-in mode with no frames: the page never sent hello'); return; }
    if (names.length && !r.n.bar.startsWith(names[at])) red.push(`plug-in mode with no frames: the preset bar reads "${r.n.bar}", not "${names[at]}" (the bank paints only on a frame)`);
    if (r.n.build !== 'Build stand-in') red.push('plug-in mode with no frames: the build label reads "' + r.n.build + '"');
    return;
  }
  if (names.length && r.ready && !r.n.bar.startsWith(names[at])) red.push(`plug-in mode: the preset bar reads "${r.n.bar}", not "${names[at]}"`);
  if (!r.ready) { red.push('plug-in mode: the page never said Ready with hordeNativeSend bound'); return; }
  r.thrown.forEach(t => red.push('plug-in mode, uncaught: ' + String(t).split('\\n')[0]));
  r.csp.forEach(v => red.push('plug-in mode, blocked by the page policy: ' + v));
  const n = r.n;
  if (!n.plugin || n.chrome.length) red.push('plug-in mode: the lab chrome still shows (' + (n.plugin ? n.chrome.join(', ') : 'no plugin class') + ')');
  if (n.top > 1 || n.left > 1) red.push(`plug-in mode: the device starts at ${n.left}, ${n.top}, not the view's top-left`);
  if (!n.first || n.first.type !== 'hello' || n.first.manifest_hash !== n.hash) red.push('plug-in mode: the first message was ' + JSON.stringify(n.first) + ', not hello with shell-data\\u2019s hash');
  if (n.build !== 'Build stand-in') red.push('plug-in mode: the build label reads "' + n.build + '"');
  if (!n.load) red.push('plug-in mode: what a project asked for and this build lacks is not said in the window, or stays after a clean load');
  if (!n.shown || !n.gone) red.push(`plug-in mode: a reported mismatch ${n.shown ? '' : 'never showed a banner naming its row'}${!n.shown || n.gone ? '' : ' stayed after it was cleared'}`);
  if (n.shown && !n.sides) red.push(`plug-in mode: the mismatch banner doesn't put the engine's hash (the bridge's expected) beside "engine" and the page's (got) beside "page": "${n.bannerText}"`);
}
function replayVerdict(r, rc, frames, red) {
  if (!r.ready) { red.push('replay: the page never said Ready on GUI3_REPLAY'); return; }
  r.thrown.forEach(t => red.push('replay, uncaught: ' + String(t).split('\n')[0]));
  r.csp.forEach(v => red.push('replay, blocked by the page policy: ' + v));
  // What the recording holds decides what is asserted: the lead's frames carry the engine as it is (preset 1, sparse source meters,
  // only sounding voices), the synthetic ones carry everything. Nothing is asserted that the frames can't show.
  const p = r.p, first = frames.find(f => f.presets) || {}, names = (first.presets || {}).names || [], at = (first.presets || {}).index || 0;
  const oscFrames = frames.map(f => ((((f.observe || {}).voices || [])[0] || {}).osc || [])[0]).filter(c => c && c.phases && c.phases.length);
  const noteKeys = new Set(frames.map(f => (((f.observe || {}).voices || []).map(v => v.notes && v.notes.gate ? v.notes.key : '').join())));
  if (!p.seqs) red.push('replay: a message went out without a seq');
  if (!p.want0 || JSON.stringify(p.want0.osc) !== '[1,2]' || !p.want0.members || p.want0.cycles) red.push('replay: Main’s want is ' + JSON.stringify(p.want0) + ', not osc [1,2] with members and no cycles');
  if (!p.want1 || JSON.stringify(p.want1.osc) !== '[1]') red.push('replay: Osc 1’s want is ' + JSON.stringify(p.want1));
  if (p.morphOff || !p.rackInert || !p.engLive || !p.notes) red.push(`replay: inert state wrong (morph switch disabled ${p.morphOff}, a rack row dimmed ${p.rackInert}, osc1.detune live ${p.engLive}, notes ${p.notes})`);
  if (!p.morphSent || !p.wantsMorph) red.push(`replay: the plug-in's morph isn't driven (a click on the switch sent morph.on ${p.morphSent}, every want asks the morph ${p.wantsMorph})`);
  if (p.hostPos !== '0.3,0.6') red.push('replay: a frame\u2019s position (host automation) didn\u2019t hold: the morph reads ' + p.hostPos + ', so the pad pushed its own back');
  if (p.law0 !== 'Quantum' || p.lawBlend !== 'Blend' || p.lawQuantum !== 'Quantum') red.push(`replay: the Morph mode control doesn\u2019t read the plug-in\u2019s law: ${p.law0} at the start (D.2's Quantum), ${p.lawBlend} after a frame reporting Blend, ${p.lawQuantum} after one reporting Quantum`);
  if (!/Osc 2 25 %/.test(p.mline) || !/Refused edits 1\b/.test(p.mline)) red.push('replay: the Morph page doesn\u2019t show the frame\u2019s morph report: "' + p.mline + '"');
  if (names.length && (!p.barName.startsWith(names[at]) || !p.pre || p.pre.index !== (at + 1) % names.length)) red.push(`replay: the preset bar reads "${p.barName}", not "${names[at]}" (index ${at}), or next sent ${JSON.stringify(p.pre)}`);
  const recordedPhases = new Set(frames.flatMap(f => (((f.observe || {}).voices || [])[0] || { osc: [] }).osc.filter(Boolean).map(c => (c.phases || []).map(x => +(+x).toFixed(5)).join())));
  if (oscFrames.length && (!p.ringA || !p.ringA.engine || !recordedPhases.has(p.ringA.phase.join()))) red.push('replay: Osc 1\u2019s ring isn\u2019t drawing a recorded frame\u2019s members: ' + JSON.stringify(p.ringA));
  if (new Set(oscFrames.map(c => c.phases.join())).size > 1 && p.ringA && p.ringB && p.ringA.phase.join() === p.ringB.phase.join()) red.push('replay: Osc 1\u2019s ring held still while frames played');
  if (oscFrames.length && rc.p && (!rc.p.ringA || !rc.p.ringB || rc.p.ringA.phase.join() !== rc.p.ringB.phase.join())) red.push('CONTROL: with the replay frozen, Osc 1\u2019s ring still changed, so a moving ring proves nothing');
  if (noteKeys.size > 1 && p.gates.length < 2) red.push('replay: the feed’s gates never changed as frames played (' + p.gates.join(' | ') + ')');
  if (!rc.ready || !rc.p || (noteKeys.size > 1 && rc.p.gates.length > 1)) red.push('CONTROL: with the replay frozen the feed showed ' + (rc.p ? rc.p.gates.length : 'no') + ' sets of gates, not one, so a moving feed proves nothing');
}

const chrome = findChrome();
if (!chrome) { console.log('gui3_browser_check: HOLE -- no headless Chrome found (set HORDE_CHROME); nothing was checked'); process.exit(3); }
const srv = await serve(), base = `http://127.0.0.1:${srv.address().port}/design/gui3.html`;
let red = [];
if (process.argv[2] === '--splash') {   // a hand tool for a slow page (GUI-54 A2). Its line never reads like the gate's.
  const slow = +process.argv[3] || 1; embedded = embedPage();
  try { await splashPart(chrome, base, base.replace('/design/gui3.html', EMBEDDED), existsSync(FIXTURE) ? JSON.parse(await readFile(FIXTURE, 'utf8')) : syntheticFrames(), red, slow); } finally { srv.close(); }
  console.log(`splash part ONLY, CPU slowed ${slow} times: ` + (red.length ? 'RED\n  ' + red.join('\n  ') : 'green')); process.exit(red.length ? 1 : 0);
}
try {
  const r = await run(chrome, base + '#osc1');
  if (!r.st || !r.st.ready) red.push('the page never finished its self-checks');
  if (r.st && !r.st.ok) red.push('no self-check printed OK');
  if (r.st) r.st.failed.forEach(f => red.push('self-check: ' + f));
  r.thrown.forEach(t => red.push('uncaught: ' + String(t).split('\n')[0]));
  const still = MOVERS.filter(n => !r.pics.some(p => p.name.startsWith(n) && p.moved));
  if (still.length) red.push('frozen after the self-checks: ' + still.join(', '));
  r.sel = await runSelect(chrome, base + '?fast#osc1');
  if (!r.sel || r.sel.missing) red.push('text selection (GUI-61 r3): the probe found no ' + (r.sel ? r.sel.missing : 'page') + ' to drag onto');
  else {
    [['a knob', r.sel.knob], ['the Morph pad', r.sel.pad]].forEach(([n, d]) => {
      if (!d) red.push(`text selection (GUI-61 r3): ${n} or a paragraph beside it was not found`);
      else if (d.sel || !d.held || !d.cleared) red.push(`text selection (GUI-61 r3): ${n} dragged onto a paragraph ${d.held ? '' : 'left the page selectable mid-drag, '}${d.cleared ? '' : 'left it unselectable after release, '}${d.sel ? 'selected ' + d.sel + ' characters' : ''}`.replace(/, $/, ''));
    });
    if (!r.sel.control || !r.sel.control.sel || r.sel.control.held) red.push('CONTROL: a drag across the paragraph itself ' + (r.sel.control && r.sel.control.held ? 'set hd-nosel' : 'selected nothing') + ', so the guard\u2019s reading proves nothing');
  }
  const c = await run(chrome, base + '#osc1', FREEZE), seen = MOVERS.filter(n => c.pics.some(p => p.name.startsWith(n) && p.moved));
  if (seen.length) red.push('CONTROL: with frames stopped the detector still read motion in ' + seen.join(', ') + ', so it can’t tell stillness');
  const recorded = existsSync(FIXTURE), frames = recorded ? JSON.parse(await readFile(FIXTURE, 'utf8')) : syntheticFrames();
  embedded = embedPage();
  const eb = base.replace('/design/gui3.html', EMBEDDED);
  replayVerdict(await runReplay(chrome, eb, frames, false), await runReplay(chrome, eb, frames, true), frames, red);
  const nat = await runNative(chrome, eb, frames); nativeVerdict(nat, red, frames);
  const fitPlant = await runNative(chrome, eb, frames, false, '#page-main::before { content: ""; display: block; flex: 0 0 30px; height: 30px; }'); fitVerdict(nat.fit, fitPlant, red, true);
  const fitOff = await runNative(chrome, eb, frames, false, '', true); fitVerdict(fitOff.fit, fitPlant, red);
  const play = await runPlay(chrome, eb, frames); playVerdict(play, await runPlay(chrome, eb, frames, true), red);
  { const whole = embedded; embedded = embedPage(MENU_PLANT); let plant; try { plant = await runPlay(chrome, eb, frames); } finally { embedded = whole; } menuVerdict(play, plant, red); }
  previewVerdict(await runPreview(chrome, eb, frames, PV_DESC), await runPreview(chrome, eb, frames, null), await runPreview(chrome, eb, frames, PV_DESC, true), red);
  nativeVerdict(await runNative(chrome, eb, frames, true), red, frames, true);
  await splashPart(chrome, base, eb, frames, red, 1);
  console.log(red.length ? 'gui3_browser_check: RED\n  ' + red.join('\n  ')
    : `gui3_browser_check: GREEN -- ${r.st.ok} self-checks pass in a real browser, ${MOVERS.join(', ')} move after them, and with frames stopped they read frozen (control); ` +
      `a knob and the Morph pad dragged onto a paragraph make the page unselectable mid-drag and selectable again on release, where a drag across the paragraph sets nothing and selects ${r.sel.control.sel} characters (control; headless Chrome can't show the WebKit bug itself); ` +
      `the Mindlathe splash covers the window painted (under the plug-in's policy too), swallows the first click and fades, fades on its own at 2.5 s, goes at once on a press under reduced motion, and goes when hello says it isn't the first opening (controls: a later click opens Mix, it's still up at 1.2 s, a splash that can't hear the press stays, and first_open true keeps it); ` +
      `the plug-in's one-file page runs under its policy with no violation, its bridge side holds on ${recorded ? 'the recorded' : 'SYNTHETIC'} frames, and a frozen replay reads frozen (control); ` +
      `in plug-in mode the ${nat.n.w} x ${nat.n.h} device fills the view's top-left with no lab chrome, says hello with its hash, shows and clears a mismatch with the engine's and the page's hashes each named as theirs, and paints its bank and build with no frames drawn; Main fits the window there with no scroll, its pad ${nat.fit.pad.w} px and XY ${nat.fit.xy.w} px square and inside, no dimmed-controls note on the 1.0 page, and in the header meeting nothing with that layer withheld (control: a 30 px line planted back on Main reads red); on the bridge's preview keys the FX page draws the test strip, the Test filter card before Scape's and Scape's card bound to them, a Decay drag is one gesture of preview sets, a frame repaints it and Undo stays off (controls: no hello.preview draws none of it, and an engine drag turns Undo on); the 1.0 page has its eight effect cards, three oscillators, no baked or blade control, More opens the rest, and an effect drag is one gesture that Undo sees (control: with the layer withheld each reads red)`);
} finally { srv.close(); }
process.exit(red.length ? 1 : 0);
