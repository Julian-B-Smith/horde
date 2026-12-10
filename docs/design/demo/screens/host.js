/* screens/host.js: the job demo's runtime for the FX modules' own screens (GUI-78 A3).

   WHAT IT DOES. The shell draws a labelled placeholder where a module's screen goes (ADR-235). The demo's build patches
   that spot to ask this runtime first: HORDE_SCREENS.box(name, groupId) returns a mounted screen, a plain note for a
   module that has no screen yet, or null (the shell's placeholder stays). One requestAnimationFrame loop draws every
   mounted screen that is on view, and tells the audio which slots to tap (only those, so a hidden screen costs nothing).

   THE CONTRACT for an adapter (screens/<module>.js, built into <out>/screens/<Name>.js by screens/<module>_build.py):
     HORDE_SCREENS.add('<Name>', { mount(el, host) { ...; return { frame(t) {}, destroy() {} }; } })
   `el` is an empty box in the module's card; the adapter appends its own canvas and sizes it. `host` is the module's
   slot, through the shell's own device (demo-host.js screenHost), so a screen and the knobs can never disagree:
     host.slot                   the rack slot id ('comp', 'filter', ...)
     host.keys()                 the module keys the demo exposes (fx_key names; '@on', '@mix', '@preset', '@dryWet' for host rows)
     host.row(k)                 that key's row: label, unit, law, lo, hi, options, fx_values
     host.value(k)               its current value in the module's own units (a step key gives its fx_values entry)
     host.on()                   whether the slot is switched on
     host.set(k, x)              write a value in the module's units through the shell (knobs, undo and audio follow)
     host.begin(label), host.end()  bracket a drag so it is one undo step
     host.tap()                  the latest audio read, or null before audio starts or while the screen is hidden:
                                 { on, latched, inPeak, outPeak, in: Float32Array(1024), out: Float32Array(1024),
                                   meters: the module's own meter block or null, t: performance.now() of arrival }
     host.sr()                   the sample rate
   An adapter draws only from host; it never reads another module's state, never allocates per frame what it can keep,
   and anything it cannot get from host it draws from its own defaults, saying so on the screen (never a silent fake). */
(function () {
  'use strict';
  const defs = Object.create(null), live = [];
  // Modules with no screen on their main branch yet: their card says so plainly instead of the shell's placeholder.
  const NOT_YET = { Echo: 'Echo has not drawn its screen yet.', Kiln: 'Kiln has not drawn its screen yet.' };
  let watching = '';

  function note(el, text) { const s = document.createElement('span'); s.className = 'hd-hint'; s.textContent = text; el.append(s); return el; }
  function box(name, gid) {
    const slot = String(gid || '').replace(/^fx\//, '');
    const el = document.createElement('div');
    el.className = 'viz dm-screen'; el.setAttribute('role', 'img'); el.setAttribute('aria-label', name + ' screen'); el.dataset.screen = name;
    const def = defs[name];
    if (!def) return NOT_YET[name] ? note(el, NOT_YET[name]) : null;
    // The shell builds its cards before the demo's host exists, so a screen mounts on its first frame, not here
    live.push({ name, slot, el, def, inst: null, dead: false });
    return el;
  }
  const onView = el => { if (!el.isConnected || el.offsetParent === null) return false; const r = el.getBoundingClientRect();
    return r.bottom > 0 && r.top < innerHeight && r.width > 0; };
  function loop(t) {
    const ids = [];
    for (let i = live.length - 1; i >= 0; i--) {
      const s = live[i];
      if (!s.el.isConnected) { try { s.inst && s.inst.destroy && s.inst.destroy(); } catch (e) { /* gone either way */ } live.splice(i, 1); continue; }
      if (s.dead || !onView(s.el)) continue;
      if (!s.inst) {
        if (!window.GUI3_DEMO || !window.GUI3_DEMO.screenHost) continue;
        try { s.inst = s.def.mount(s.el, window.GUI3_DEMO.screenHost(s.slot)) || {}; }
        catch (e) { s.dead = true; console.error(s.name + ' screen', e); note(s.el, s.name + '’s screen did not start: ' + (e && e.message || e)); continue; }
      }
      if (ids.indexOf(s.slot) < 0) ids.push(s.slot);
      try { s.inst.frame && s.inst.frame(t); }
      catch (e) { s.dead = true; console.error(s.name + ' screen', e); note(s.el, s.name + '’s screen stopped: ' + (e && e.message || e)); }
    }
    const w = ids.sort().join(',');
    if (w !== watching && window.GUI3_DEMO && window.GUI3_DEMO.watch) { watching = w; window.GUI3_DEMO.watch(ids); }
    requestAnimationFrame(loop);
  }
  requestAnimationFrame(loop);
  window.HORDE_SCREENS = {
    add(name, def) { defs[name] = def; },
    box,
    has: name => name in defs,
    live: () => live.map(s => ({ name: s.name, slot: s.slot, dead: s.dead, onView: onView(s.el) })),
  };
})();
