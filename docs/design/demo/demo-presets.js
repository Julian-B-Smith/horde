/* demo-presets.js: the job demo's own factory presets and the tables they read (GUI-87). Provenance: the GUI session, 2026-12-11,
   for the human's request "I want some fresh presets in here ... a greater diversity of sounds, and presets that take advantage of the FX".

   WHERE IT RUNS. build.py cuts the wavetable lab's engine whole and wraps it with wt-api.js; this file is spliced into that same
   scope between the lab's code and wt-api.js (extract_wt), so FACTORY, BANK, TB, L4, SINE5 ... are the lab's own names. The lab
   stays the one source of the engine, and nothing in docs/wavetable is edited: this file only ADDS to two of its lists.

   WHAT IT ADDS.
     1. Tables, pushed onto the lab's FACTORY list (so the corner-table menus offer them and the factory build makes them, with the
        lab's own gates). Seven are the human's "Breath and Plink Tables" kit (made with the lead, 2026-11-24): the 16 frames the kit
        carries, 128 samples each (kit-tables.json, spliced in below by build.py), analysed here into harmonics by a plain DFT.
        Three are generated: Throat formants, Struck metal, Glass choir. Every generator is a closed formula (no Math.random; the
        one pseudo-random phase set comes from the lab's seeded mulberry32).
     2. Presets, spliced into BANK after the lab's "Start" group. `x` is what the shell holds that the lab's corner values do not:
        the Sub's and the Noise's rows, the FX rack's rows and the FX routing; demo-host.js applies it (and resets it for EVERY
        preset, so one preset's FX never leaks into the next).

   THE `x` FORMAT. { rows: { <row key>: value | [A, B, C, D] }, wires: [[from, to, [A, B, C, D]], ...] }. A row's value is in its
   own units (dB, Hz, seconds, percent as the row states them); a stepped row takes its option's name (or its index). `wires`
   replaces everything after Filter 2 (the modules' chain); a level of 0 is no wire at that corner. A preset with no `wires` leaves the
   default chain (every source -> Filter 1 -> Filter 2 -> the nine modules in order -> Out), where a module's own power decides.

   HONEST LIMITS OF THE KIT PORT (what the demo's engine has no row for): a noise band-pass or odd-harmonic comb on the breath (the
   breath here is the Noise source, pitched LFSR or pink, under its own envelope), a second noise band, an envelope delay, an LFO
   fade-in, a short second envelope for the toy piano's click and 250 ms partial (ENV 2 is shared by every route in a voice), legato
   glide, and note-number or velocity as a frame source. Each preset's description says what it stands in for. */

const KIT_TABLES = /*KIT_TABLES*/null;
const DEMO_TWO_PI = 2 * Math.PI;

// ---- the kit's tables: 16 frames of 128 samples each, to harmonics 1..63 by a DFT; x(p) = sum re cos + im sin (the lab's convention)
function kitFrame(name, f, re, im, o) {
  const w = KIT_TABLES[name][f], N = w.length;
  for (let n = 1; n < N / 2; n++) {
    let c = 0, s = 0;
    for (let k = 0; k < N; k++) { const a = DEMO_TWO_PI * n * k / N; c += w[k] * Math.cos(a); s += w[k] * Math.sin(a); }
    re[o + n] = 2 * c / N; im[o + n] = 2 * s / N;
  }
}
const KIT_NAMES = [["flute", "Breath flute (kit)"], ["panflute-siku", "Pan flute, siku (kit)"], ["panflute-nai", "Pan flute, nai (kit)"],
  ["whistle", "Whistle (kit)"], ["toy-piano", "Toy piano strike (kit)"], ["music-box", "Music box (kit)"], ["water-blips", "Water drop (kit)"]];
KIT_NAMES.forEach(([k, name]) => FACTORY.push({ gen: "demo/kit-" + k, name, g(t, re, im, o) { kitFrame(k, Math.round(t * 15), re, im, o); } }));

// ---- three generated tables, for the sounds the kit does not cover (each frame is a closed formula of t = frame / 15)
const dmGauss = (x, c, w) => Math.exp(-0.5 * ((x - c) / w) * ((x - c) / w));
FACTORY.push(
  /* A saw with two formant humps that sweep up and down across the harmonics (on a log axis, so a bass note and a lead both
     get a vowel-like 'yoi'): the growl bass reads it with an LFO on the frame. */
  { gen: "demo/throat", name: "Throat formants", g(t, re, im, o) {
      const c1 = 1.1 + 3.4 * t, c2 = 4.6 - 1.7 * t;
      for (let n = 1; n <= NH; n++) { const l = Math.log2(n); im[o + n] = -Math.pow(n, -0.85) * (0.12 + 2.4 * dmGauss(l, c1, 0.3) + 1.6 * dmGauss(l, c2, 0.26)); } } },
  /* A struck bar: the partials of a clamped bar (about 1, 2.76, 5.40, 8.93, 13.34, 18.64, 24.8 x the fundamental) rounded to the
     nearest harmonic, with a half-strength neighbour beside each so the bar's inharmonic beating survives the rounding. Frame 1 is
     bright and ringing, frame 16 nearly pure: ENV 2 on the frame is the strike. Phases from the lab's seeded mulberry32. */
  { gen: "demo/metal", name: "Struck metal", g(t, re, im, o) {
      const r = L.mulberry32(0x6d65746c), k = 0.025 + 0.4 * t * t, M = [1, 2.76, 5.4, 8.93, 13.34, 18.64, 24.8, 31.5];
      const ph = []; for (let n = 0; n <= NH; n++) ph[n] = DEMO_TWO_PI * r();
      M.forEach((m, j) => { const n = Math.round(m), a = Math.exp(-(m - 1) * k) / Math.pow(m, 0.3);
        [[n, a], [n + 1, a * 0.5]].forEach(([h, x]) => { if (h <= NH) { re[o + h] += x * Math.cos(ph[h]); im[o + h] += x * Math.sin(ph[h]); } }); }); } },
  /* A sine-ish voice with a shimmer: a soft 1/n choir below, and a bell-like bloom of partials 6 to 16 that drifts upward across
     the frames, breathing with a cosine (the pad's table). */
  { gen: "demo/glass", name: "Glass choir", g(t, re, im, o) {
      for (let n = 1; n <= NH; n++) { const base = Math.pow(n, -1.25), bloom = 0.55 * dmGauss(n, 6 + 10 * t, 1.7 + 1.5 * t) * (0.6 + 0.4 * Math.cos(DEMO_TWO_PI * (n / 3 - t)));
        im[o + n] = -(base + bloom); } } },
  /* An electric-piano tine: a sine with a 2nd and 3rd that bark on the strike, and a bell of partials 5 to 9 around 6.5x. Frame 1
     is the strike, frame 16 the pure ringing tail: ENV 2 on the frame is the hammer, the second oscillator's level the bell. */
  { gen: "demo/tine", name: "Tine and bark", g(t, re, im, o) {
      const b = 1 - t; im[o + 1] = 1; im[o + 2] = 0.05 + 0.5 * b; re[o + 2] = 0.2 * b; im[o + 3] = 0.18 * b; im[o + 4] = 0.1 * b * b;
      for (let n = 5; n <= 9; n++) { im[o + n] = 0.45 * b * b * dmGauss(n, 6.5, 1.1); re[o + n] = 0.2 * b * b * dmGauss(n, 6.5, 1.1); } } },
  /* A cowbell: two square-ish tones a fifth apart (harmonics 2 and 3 with their odd multiples, the 540/800 Hz pair's ratio of 1.48
     rounded to 1.5) and a weak fundamental; later frames are darker, as a damped bell is. */
  { gen: "demo/cowbell", name: "Cowbell", g(t, re, im, o) {
      const lp = n => Math.exp(-n * (0.02 + 0.1 * t)); im[o + 1] = 0.12;
      for (let k = 1; 2 * k <= NH; k += 2) { im[o + 2 * k] += lp(2 * k) / k; if (3 * k <= NH) im[o + 3 * k] += 0.9 * lp(3 * k) / k; } } },
  /* A sine that grows odd harmonics across the frames, a clipped 808 sub: frame 1 is pure, frame 16 square-ish. */
  { gen: "demo/808", name: "808 sine to square", g(t, re, im, o) {
      im[o + 1] = 1; for (let n = 2; n <= NH; n++) im[o + n] = (n % 2 ? 1.1 : 0.12) * t / n * Math.exp(-n * 0.01); } });

// ---- the presets ----
const KT = n => "demo/kit-" + n, DT = n => "demo/" + n;

/* Bulwark's ATM preset (a sibling's presets/bulwark-module-presets.json, "atm"; the demo's Bulwark screen loads the same set): three-band
   upward and downward compression, loud by design. internal_defaults copied as they stand; the slots at their homes (Depth 1, Tilt 0.5,
   Time 0.2314, Upward 1) evaluated by the screen's own rule (lin lo+(hi-lo)v; log lo(hi/lo)^v), so a preset loads exactly what the
   screen's ATM does. A copy, not a read: the sibling's tree is not ours. Every bassy preset spreads ATM_ROWS into its FX rows. */
const ATM_DEFAULTS = {"comp.thr":-18,"comp.ratio":4,"comp.knee":6,"comp.atk":10,"comp.rel":150,"comp.makeup":0,"comp.detector":0,"comp.rms":0,"comp.rmsTime":10,"comp.autoRel":0,"comp.relShort":40,"comp.relLong":600,"comp.regen":0,"comp.scHz":80,"comp.link":1,"comp.stereo":0,"comp.bands":3,"comp.mb.xLo":88.3,"comp.mb.xHi":2500,"comp.mb.floor":-60,"comp.mb.lo.dnThr":-35.9,"comp.mb.lo.dnRatio":50,"comp.mb.lo.upThr":-43,"comp.mb.lo.upRatio":3.97,"comp.mb.lo.atk":6.2,"comp.mb.lo.rel":30.9,"comp.mb.mid.dnThr":-31.8,"comp.mb.mid.dnRatio":50,"comp.mb.mid.upThr":-43.6,"comp.mb.mid.upRatio":4.1,"comp.mb.mid.atk":6,"comp.mb.mid.rel":30.9,"comp.mb.mid.gain":9.05,"comp.mb.hi.dnThr":-38.7,"comp.mb.hi.dnRatio":50,"comp.mb.hi.upThr":-44.4,"comp.mb.hi.upRatio":3.96,"comp.mb.hi.atk":9.7,"comp.mb.hi.rel":10.4};
const ATM_SLOTS = {"comp.mb.depth": 1, "comp.mb.lo.gain": 20.03 + (8.03 - 20.03) * 0.5, "comp.mb.hi.gain": 8.06 + (20.06 - 8.06) * 0.5,
  "comp.mb.time": 0.5 * Math.pow(10 / 0.5, 0.23137821315975918), "comp.mb.upCap": 12.717884130982368};
const ATM_ROWS = { "fx.bulwark.on": 1, "fx.bulwark.mix": 1 };
for (const [k, v] of Object.entries({ ...ATM_DEFAULTS, ...ATM_SLOTS })) ATM_ROWS["fx.bulwark.compressor." + k] = k === "comp.bands" ? "3" : v;
const SAW = TB.SS, SYNC = TB.SY, FOLD = TB.FO, VOWEL = TB.VO, ORG = TB.OR, FMT = TB.FM;
const DEMO_PRESETS = [
 {id: "d-toy-piano", group: "Breath and plink (from the kit)", name: "Toy piano",
  desc: "The kit's toy piano: the strike table is bright at frame 1 and a plain sine by 16, ENV 2 sweeps it, and a second sine at 6.27× (the rod's mode, +31.78 st) fades with it. Echo and a small room. A the toy piano · B the music box's table, 5.4× · C an octave up, dotted-eighth echo · D an octave down, doubled, longer echo and room. Stands in for the kit's 4.5 kHz click and the 250 ms partial: ENV 2 is shared, so the partial fades over the frame's time.",
  build(set, st, R) { st.tables = [[KT("toy-piano"), KT("music-box"), KT("toy-piano"), KT("toy-piano")], [SAW, SAW, SAW, SAW]]; st.puck = [0, 0];
   set("osc1.wt.frame", 1); set("osc1.unison", [1, 1, 1, 2]); set("osc1.detune", [0, 0, 0, .05]); set("osc1.width", .5); set("osc1.octave", [0, 0, 1, -1]); set("mix.osc1", 1);
   set("osc2.on", 1); set("osc2.wt.frame", 0); set("osc2.unison", 1); set("osc2.octave", 2); set("osc2.semitone", [7, 5, 7, 7]); set("osc2.fine", [78, 20, 78, 78]); set("mix.osc2", -60);
   R(1, 3, "osc1.wt.frame", -1); R(2, 3, "osc2.level", .72);
   set("env1.attack", .002); set("env1.decay", [1.6, 3.5, 1.6, 2.2]); set("env1.sustain", 0); set("env1.release", [.4, .9, .5, 1.2]);
   set("env2.attack", .001); set("env2.decay", [.9, 1.2, .8, .9]); set("env2.sustain", 0); set("env2.release", .3); },
  x: {rows: {"fx.echo.on": [0, 0, 1, 1], "fx.echo.time.mode": "sec", "fx.echo.time.ms": [375, 375, 375, 500], "fx.echo.mix": [0, 0, 28, 35], "fx.echo.fb.amount": 38,
    "fx.scape.on": 1, "fx.scape.verb.mix": [.18, .25, .28, .32], "fx.scape.verb.decay": [1.2, 2, 1.6, 3], "fx.scape.verb.size": .4}}},

 {id: "d-music-box", group: "Breath and plink (from the kit)", name: "Music box",
  desc: "The kit's music box: a softer, longer ring than the toy piano, the second mode at 5.4×, a long decay. Ping-pong echo and a bright room. A the music box · B an octave up with a bell's FM bark on the strike · C a wash: long echo, long room · D the toy piano's table an octave down, a wind-up. Stands in for the kit's 6 kHz click (no short second envelope here).",
  build(set, st, R) { st.tables = [[KT("music-box"), KT("music-box"), KT("music-box"), KT("toy-piano")], [SAW, SAW, SAW, SAW]]; st.puck = [0, 0];
   set("osc1.wt.frame", [1, 1, 1, .9]); set("osc1.unison", 1); set("osc1.width", .5); set("osc1.octave", [0, 1, 0, -1]); set("mix.osc1", 3);
   set("osc1.fm.source", 0); set("osc1.fm.type", 0); set("osc1.fm.shape", 0); set("osc1.fm.ratio", 3.5); set("osc1.fm.index", 0);
   set("osc2.on", 1); set("osc2.wt.frame", 0); set("osc2.unison", 1); set("osc2.octave", 2); set("osc2.semitone", 5); set("osc2.fine", 20); set("mix.osc2", -60);
   R(1, 3, "osc1.wt.frame", -1); R(2, 3, "osc2.level", .6); R(3, 3, "osc1.fm.index", [0, .3, 0, 0]);
   set("env1.attack", .002); set("env1.decay", [4, 5, 6, 3]); set("env1.sustain", 0); set("env1.release", [1.2, 1.5, 2.5, 1]);
   set("env2.attack", .001); set("env2.decay", [.7, .5, 1, .8]); set("env2.sustain", 0); set("env2.release", .3); },
  x: {rows: {"fx.echo.on": 1, "fx.echo.time.mode": "sec", "fx.echo.time.ms": [310, 310, 440, 310], "fx.echo.route.mode": "pingpong", "fx.echo.mix": [14, 22, 38, 18], "fx.echo.fb.amount": [32, 38, 58, 30],
    "fx.scape.on": 1, "fx.scape.verb.mix": [.28, .34, .5, .26], "fx.scape.verb.decay": [2.5, 3.5, 6.5, 2], "fx.scape.verb.size": [.5, .6, .8, .4]}}},

 {id: "d-water-drops", group: "Breath and plink (from the kit)", name: "Water drops and bloops",
  desc: "The kit's drop: a near-sine that chirps up 4.5 semitones in 45 ms and dies as fast (the rise of a bubble's resonance), the pitch carried by ENV 2. Ping-pong echo into a big hall. A the drop · B the cartoon bloop, 10 st in 80 ms · C a slower drip, 5 st · D a deep bloop, 10 st, longer. The chirp is up to five routes of ENV 2 to pitch, each worth 2 st; a sixth sweeps the frame from bright to dull with it.",
  build(set, st, R) { st.tables = [[KT("water-blips"), KT("water-blips"), KT("water-blips"), KT("water-blips")], [SAW, SAW, SAW, SAW]]; st.puck = [0, 0];
   set("osc1.wt.frame", [.25, .45, .2, .5]); set("osc1.unison", 1); set("osc1.width", .5); set("osc1.octave", [0, 0, 1, -1]); set("mix.osc1", 6);
   R(1, 3, "osc1.fine", -1); R(2, 3, "osc1.fine", -1); R(3, 3, "osc1.fine", [-.25, -1, -.5, -1]); R(4, 3, "osc1.fine", [0, -1, 0, -1]); R(5, 3, "osc1.fine", [0, -1, 0, -1]); R(6, 3, "osc1.wt.frame", -.6);
   set("env1.attack", .001); set("env1.decay", [.06, .1, .08, .14]); set("env1.sustain", 0); set("env1.release", .05);
   set("env2.attack", .001); set("env2.decay", [.045, .08, .06, .1]); set("env2.sustain", 0); set("env2.release", .05); },
  x: {rows: {"fx.echo.on": 1, "fx.echo.time.mode": "sec", "fx.echo.time.ms": [250, 250, 333, 250], "fx.echo.route.mode": "pingpong", "fx.echo.mix": [30, 30, 35, 35], "fx.echo.fb.amount": [45, 50, 55, 60],
    "fx.scape.on": 1, "fx.scape.verb.mix": .35, "fx.scape.verb.decay": [3, 3, 4.5, 5], "fx.scape.verb.size": .7}}},

 {id: "d-concert-flute", group: "Breath and plink (from the kit)", name: "Concert flute, breathy",
  desc: "The kit's concert flute v3: its breath table with a 5 Hz vibrato (±2.5 frames, ±7 ct) on one LFO, the breath a pitched, noisy LFSR under the tone on its own level, and a room. A the flute · B tongued: ENV 2 puffs the frame brighter on each note · C the kit's whistle table, ±20 ct vibrato, the ocarina · D brighter and wider with an echo. Stands in for the kit's comb on the noise (the LFSR rings at the note's pitch) and its slurred legato (the demo has no glide).",
  build(set, st, R) { st.tables = [[KT("flute"), KT("flute"), KT("whistle"), KT("flute")], [SAW, SAW, SAW, SAW]]; st.puck = [0, 0];
   set("osc1.wt.frame", [.55, .4, .7, .85]); set("osc1.unison", 1); set("osc1.width", .3); set("mix.osc1", -3);
   st.lfo = [L4(SINE5), L4(SINE5)]; set("lfo1.rate", [5, 5, 5.5, 5]);
   R(1, 1, "osc1.wt.frame", [.167, .167, .1, .2]); R(2, 1, "osc1.fine", [.035, .035, .1, .04]); R(3, 3, "osc1.wt.frame", [0, .35, 0, 0]);
   set("env1.attack", [.07, .012, .1, .06]); set("env1.decay", .3); set("env1.sustain", .92); set("env1.release", [.25, .15, .35, .3]);
   set("env2.attack", .001); set("env2.decay", .1); set("env2.sustain", 0); set("env2.release", .1); },
  x: {rows: {"noise.on": 1, "noise.type": "LFSR", "noise.length": "511", "noise.colour": 0, "noise.env": "ENV 1", "mix.noise": [-24, -20, -26, -22],
    "fx.scape.on": 1, "fx.scape.verb.mix": [.3, .28, .35, .4], "fx.scape.verb.decay": [2.6, 2, 3.5, 4], "fx.scape.verb.size": [.55, .5, .6, .7],
    "fx.echo.on": [0, 0, 0, 1], "fx.echo.time.mode": "sec", "fx.echo.time.ms": 420, "fx.echo.mix": 22, "fx.echo.fb.amount": 34}}},

 {id: "d-pan-siku", group: "Breath and plink (from the kit)", name: "Pan flute, siku",
  desc: "The kit's Andean siku A: hollow (odd harmonics), chuffed. Each note starts on the overblown frame and falls back in 120 ms (ENV 2 on the frame), scoops up 60 ct, with a 5.5 Hz vibrato and a steady breath. A the siku · B overblown harder, breath up · C the nai's smooth table, ±15 ct vibrato · D an octave up with a long echo. Stands in for the kit's odd comb on the breath (the Noise source has no odd-harmonic mode) and its 3.5 and 7 kHz chiff band.",
  build(set, st, R) { st.tables = [[KT("panflute-siku"), KT("panflute-siku"), KT("panflute-nai"), KT("panflute-siku")], [SAW, SAW, SAW, SAW]]; st.puck = [0, 0];
   set("osc1.wt.frame", [.25, .25, .5, .25]); set("osc1.unison", 1); set("osc1.width", .3); set("osc1.octave", [0, 0, 0, 1]); set("mix.osc1", 2);
   st.lfo = [L4(SINE5), L4(SINE5)]; set("lfo1.rate", 5.5);
   R(1, 3, "osc1.wt.frame", [.7, .85, .2, .7]); R(2, 3, "osc1.fine", [-.3, -.3, -.2, -.3]); R(3, 1, "osc1.fine", [.03, .03, .075, .03]);
   set("env1.attack", [.04, .03, .08, .04]); set("env1.decay", .2); set("env1.sustain", .9); set("env1.release", [.25, .25, .3, .25]);
   set("env2.attack", .001); set("env2.decay", .12); set("env2.sustain", 0); set("env2.release", .1); },
  x: {rows: {"noise.on": 1, "noise.type": "LFSR", "noise.length": "127", "noise.colour": .2, "noise.env": "ENV 1", "mix.noise": [-18, -14, -30, -18],
    "fx.scape.on": 1, "fx.scape.verb.mix": [.32, .32, .4, .45], "fx.scape.verb.decay": [2.4, 2.4, 3, 4.5], "fx.scape.verb.size": .55,
    "fx.echo.on": [1, 1, 0, 1], "fx.echo.time.mode": "sec", "fx.echo.time.ms": [280, 280, 280, 560], "fx.echo.mix": [14, 14, 0, 30], "fx.echo.fb.amount": [25, 25, 25, 45]}}},

 {id: "d-pan-nai", group: "Breath and plink (from the kit)", name: "Pan flute, nai and ocarina",
  desc: "The kit's Romanian nai B: smooth and hollow, vibrato 5.2 Hz and ±15 ct, low breath. A the nai · B the nai with a second nai an octave up, airy · C the nai's upper register, brighter, in an echo · D the kit's whistle table played low and soft, the ocarina. The kit's frame-by-register is a fixed frame per corner here (no note-number source).",
  build(set, st, R) { st.tables = [[KT("panflute-nai"), KT("panflute-nai"), KT("panflute-nai"), KT("whistle")], [KT("panflute-nai"), KT("panflute-nai"), KT("panflute-nai"), KT("whistle")]]; st.puck = [0, 0];
   set("osc1.wt.frame", [.35, .4, .8, .2]); set("osc1.unison", 1); set("osc1.width", .3); set("osc1.octave", [0, 0, 0, -1]); set("mix.osc1", 3);
   set("osc2.on", [0, 1, 0, 0]); set("osc2.wt.frame", .4); set("osc2.unison", 2); set("osc2.detune", .04); set("osc2.octave", 1); set("mix.osc2", -8);
   st.lfo = [L4(SINE5), L4(SINE5)]; set("lfo1.rate", [5.2, 5.2, 5.2, 5.5]);
   R(1, 3, "osc1.fine", -.2); R(2, 1, "osc1.fine", [.075, .075, .075, .1]); R(3, 1, "osc2.fine", .075); R(4, 1, "osc1.wt.frame", .1);
   set("env1.attack", [.06, .08, .05, .12]); set("env1.decay", .2); set("env1.sustain", .9); set("env1.release", [.3, .35, .4, .5]);
   set("env2.attack", .001); set("env2.decay", .15); set("env2.sustain", 0); set("env2.release", .1); },
  x: {rows: {"noise.on": 1, "noise.type": "Clean", "noise.colour": [.1, .1, .3, -.2], "noise.env": "ENV 1", "mix.noise": [-36, -34, -30, -24],
    "fx.scape.on": 1, "fx.scape.verb.mix": [.35, .4, .4, .5], "fx.scape.verb.decay": [3, 3.5, 3, 5], "fx.scape.verb.size": .6,
    "fx.echo.on": [0, 0, 1, 0], "fx.echo.time.mode": "sec", "fx.echo.time.ms": 360, "fx.echo.mix": 26, "fx.echo.fb.amount": 40}}},

 {id: "d-rhodes-keys", group: "Keys and stabs", name: "Electric piano, tine and bark",
  desc: "A tine electric piano: the Tine and bark table (a sine whose 2nd and 3rd bark on the strike and relax to pure), ENV 2 on the frame as the hammer, a bell an octave and a half up that rings and goes, and a 4.6 Hz tremolo (LFO 1 on the level). Kiln's tube drive gives it grit, a small room and echo finish it. A the electric piano · B hard-hit: brighter, a longer bark and bell · C a dark, suitcase tone (low-pass), slower tremolo · D a bell piano an octave down, widened, in an echo.",
  build(set, st, R) { st.tables = [[DT("tine"), DT("tine"), DT("tine"), DT("tine")], [DT("tine"), DT("tine"), DT("tine"), DT("tine")]]; st.puck = [0, 0];
   set("osc1.wt.frame", 1); set("osc1.unison", [1, 1, 1, 2]); set("osc1.detune", .04); set("osc1.width", .6); set("osc1.octave", [0, 0, 0, -1]); set("mix.osc1", 1);
   set("osc2.on", 1); set("osc2.wt.frame", 1); set("osc2.unison", 1); set("osc2.octave", 2); set("osc2.semitone", 7); set("osc2.fine", 0); set("mix.osc2", -60);
   st.lfo = [L4(SINE5), L4(SINE5)]; set("lfo1.rate", [4.6, 5.2, 3.4, 4.6]);
   R(1, 3, "osc1.wt.frame", -1); R(2, 3, "osc2.level", [.55, .8, .4, .9]); R(3, 1, "osc1.level", [.12, .08, .15, .12]);
   set("filter.mode", 1); set("filter.cutoff", [6000, 9000, 2500, 7000]); set("filter.resonance", .1); set("filter.keytrack", .5); set("filter.envAmt", 0);
   set("env1.attack", .002); set("env1.decay", [1.8, 1.5, 2.2, 1.4]); set("env1.sustain", [.25, .35, .2, .3]); set("env1.release", [.5, .4, .6, .5]);
   set("env2.attack", .001); set("env2.decay", [.5, .9, .3, .7]); set("env2.sustain", 0); set("env2.release", .3); },
  x: {rows: {"fx.drive.on": 1, "fx.drive.drive.autogain": "on", "fx.drive.drive.curve": "tube", "fx.drive.drive.amount": [3, 5, 2, 4], "fx.drive.drive.mix": .4,
    "fx.scape.on": 1, "fx.scape.verb.mix": [.15, .15, .2, .25], "fx.scape.verb.decay": [1.5, 1.5, 2, 3], "fx.scape.verb.size": .4,
    "fx.echo.on": [0, 0, 0, 1], "fx.echo.time.mode": "sec", "fx.echo.time.ms": 375, "fx.echo.mix": 25, "fx.echo.fb.amount": 35,
    "fx.bulwark.on": 1, "fx.bulwark.compressor.comp.thr": -20, "fx.bulwark.compressor.comp.ratio": 2.5}}},

 {id: "d-rnb-keys", group: "Keys and stabs", name: "R&B keys, silky",
  desc: "Silky R&B keys: a soft tine on the glass choir's pad, the frame breathing slowly on LFO 1 and the hammer on ENV 2, ping-pong echo at a dotted eighth and a long, dark room, Bulwark gluing it. A the keys · B brighter and more bark, the pad up · C a dark rhodes under a deep room · D the keys an octave up with a shimmer-fog wash from Sluice.",
  build(set, st, R) { st.tables = [[DT("tine"), DT("tine"), DT("tine"), DT("tine")], [DT("glass"), DT("glass"), DT("glass"), DT("glass")]]; st.puck = [0, 0];
   set("osc1.wt.frame", [.3, .15, .5, .3]); set("osc1.unison", 2); set("osc1.detune", [.05, .06, .04, .07]); set("osc1.width", .8); set("osc1.octave", [0, 0, 0, 1]); set("mix.osc1", 0);
   set("osc2.on", 1); set("osc2.wt.frame", .4); set("osc2.unison", 3); set("osc2.detune", .12); set("osc2.octave", 0); set("mix.osc2", [-13, -10, -14, -12]);
   st.lfo = [L4(SINE5), L4(SINE5)]; set("lfo1.rate", [.35, .5, .25, .4]);
   R(1, 3, "osc1.wt.frame", [-.3, -.4, -.2, -.3]); R(2, 1, "osc1.wt.frame", .12); R(3, 1, "osc2.wt.frame", .2);
   set("filter.mode", 1); set("filter.cutoff", [5000, 7000, 3000, 6500]); set("filter.resonance", .12);
   set("env1.attack", [.008, .006, .02, .008]); set("env1.decay", 1.6); set("env1.sustain", [.55, .6, .5, .55]); set("env1.release", [.9, .8, 1.2, 1]);
   set("env2.attack", .001); set("env2.decay", .6); set("env2.sustain", 0); set("env2.release", .3); },
  x: {rows: {"fx.echo.on": 1, "fx.echo.time.mode": "sec", "fx.echo.time.ms": 375, "fx.echo.route.mode": "pingpong", "fx.echo.mix": [20, 22, 18, 24], "fx.echo.fb.amount": 38,
    "fx.scape.on": 1, "fx.scape.verb.mix": [.3, .28, .4, .35], "fx.scape.verb.decay": [3, 2.8, 4.5, 4], "fx.scape.verb.size": [.6, .55, .75, .65],
    "fx.sluice.on": [0, 0, 0, 1], "fx.sluice.preset": "shimmer fog", "fx.sluice.dryWet": .3,
    "fx.bulwark.on": 1, "fx.bulwark.compressor.comp.thr": -20, "fx.bulwark.compressor.comp.ratio": 3}}},

 {id: "d-house-stab", group: "Keys and stabs", name: "Deep house organ stab",
  desc: "A deep-house chord stab: the Organ registrations table (frame wandering on LFO 1) and a second oscillator a fifth or a minor seventh above, a short, filtered hit (ENV 2 on the filter and the frame) into a dotted-eighth ping-pong echo and a tight room. A the minor-seventh stab · B a fifth, brighter · C a lower, darker minor-third stab with more room · D a wide, open stab of three members.",
  build(set, st, R) { st.tables = [[ORG, ORG, ORG, ORG], [SAW, SAW, SAW, SAW]]; st.puck = [0, 0];
   set("osc1.wt.frame", [.3, .45, .2, .5]); set("osc1.unison", [2, 2, 2, 3]); set("osc1.detune", [.05, .05, .06, .12]); set("osc1.width", .7); set("osc1.octave", [0, 0, -1, 0]); set("mix.osc1", -8);
   set("osc2.on", 1); set("osc2.wt.frame", .7); set("osc2.unison", 2); set("osc2.detune", .05); set("osc2.octave", [0, 0, -1, 0]); set("osc2.semitone", [10, 7, 3, 10]); set("mix.osc2", -11);
   st.lfo = [L4(SINE5), L4(SINE5)]; set("lfo1.rate", .3);
   R(1, 3, "osc1.wt.frame", [.3, .3, .35, .3]); R(2, 1, "osc1.wt.frame", .15);
   set("filter.mode", 1); set("filter.cutoff", [1800, 2600, 1200, 3500]); set("filter.resonance", .25); set("filter.keytrack", .5); set("filter.envAmt", 2);
   set("env1.attack", .003); set("env1.decay", [.35, .25, .5, .3]); set("env1.sustain", [.15, .1, .25, .1]); set("env1.release", [.25, .2, .3, .2]);
   set("env2.attack", .001); set("env2.decay", .25); set("env2.sustain", 0); set("env2.release", .2); },
  x: {rows: {"fx.echo.on": 1, "fx.echo.time.mode": "sec", "fx.echo.time.ms": 375, "fx.echo.route.mode": "pingpong", "fx.echo.mix": [28, 28, 28, 32], "fx.echo.fb.amount": 42,
    "fx.scape.on": 1, "fx.scape.verb.mix": [.3, .25, .35, .35], "fx.scape.verb.decay": [2.2, 1.6, 3, 3], "fx.scape.verb.size": .45,
    "fx.bulwark.on": 1, "fx.bulwark.compressor.comp.thr": -20, "fx.bulwark.compressor.comp.ratio": 3}}},

 {id: "d-growl-throat", group: "Bass and leads", name: "Throat growl bass",
  desc: "A talking growl: the Throat formants table, two humps sweeping across the harmonics under LFO 1, against a detuned saw an octave down and a sine sub, through Weir's low-pass and Shriek's overdrive, then Bulwark. A the growl, 2 Hz · B faster, 7 ct beating, more resonant · C slow and low · D deepest and fastest, three members, Mangle's delta mod biting on top.",
  build(set, st, R) { st.tables = [[DT("throat"), DT("throat"), DT("throat"), DT("throat")], [SAW, SAW, SAW, SAW]]; st.puck = [0, 0];
   set("osc1.wt.frame", [.2, .4, .1, .5]); set("osc1.octave", -1); set("osc1.unison", [1, 2, 1, 3]); set("osc1.detune", .06); set("osc1.width", .4); set("mix.osc1", -3);
   set("osc2.on", 1); set("osc2.wt.frame", 1); set("osc2.octave", -1); set("osc2.unison", 1); set("osc2.fine", [7, -6, 0, 9]); set("mix.osc2", [-14, -12, -14, -10]);
   st.lfo = [L4(TRI5, SINE5, RUP5, WOB5), L4(SINE5)]; set("lfo1.rate", [2, 3.5, 1.2, 6]); set("lfo2.rate", .3);
   R(1, 1, "osc1.wt.frame", [.6, .5, .7, .5]); R(2, 1, "filter.cutoff", [.1, .12, .08, .14]);
   set("filter.mode", 1); set("filter.cutoff", [900, 1200, 700, 1600]); set("filter.resonance", [.35, .45, .3, .5]); set("filter.keytrack", .3); set("filter.envAmt", [1, 1.5, .5, 2]);
   set("env1.attack", .003); set("env1.decay", .4); set("env1.sustain", .85); set("env1.release", .12);
   set("env2.attack", .001); set("env2.decay", .25); set("env2.sustain", 0); set("env2.release", .2); },
  x: {rows: {"sub.on": 1, "sub.wave": "sine", "sub.octave": 1, "sub.env": "ENV 1", "mix.sub": -8,
    "fx.shriek.on": 1, "fx.shriek.auto": 1, "fx.shriek.s1.drive": [24, 30, 20, 34], "fx.shriek.s1.a": "Overdrive", "fx.shriek.s1.b": "Fold", "fx.shriek.s1.morph": [.2, .4, .1, .6], "fx.shriek.wet": 1, "fx.shriek.out": -20,
    ...ATM_ROWS,
    "fx.mangle.on": [0, 0, 0, 1], "fx.mangle.mangle.mode": "delta mod", "fx.mangle.mangle.mix": .35}}},

 {id: "d-metal-skin", group: "Pads and resonance", name: "Metal and skin",
  desc: "Metallic and organic resonance: the Struck metal table (a bar's inharmonic partials, ENV 2 sweeping bright to pure) with inharmonic FM on the strike, into Sluice's resonant networks. A a metal veil · B a membrane, a skin drum · C a skin, tuned lower · D bells and whistles. The pad moves the FM ratio and Sluice's patch together (Sluice's patch is one corner's choice, by the pick).",
  build(set, st, R) { st.tables = [[DT("metal"), DT("metal"), DT("metal"), DT("metal")], [SAW, SAW, SAW, SAW]]; st.puck = [0, 0];
   set("osc1.wt.frame", 1); set("osc1.unison", [1, 1, 2, 1]); set("osc1.detune", .03); set("osc1.width", .7); set("osc1.octave", [0, -1, -1, 1]); set("mix.osc1", [2, -12, -10, 2]);
   set("osc1.fm.source", 0); set("osc1.fm.type", 0); set("osc1.fm.shape", 0); set("osc1.fm.ratio", [1.4142, 3.5, 2.76, 5.19]); set("osc1.fm.index", [.3, .25, .4, .2]);
   R(1, 3, "osc1.wt.frame", -1); R(2, 3, "osc1.fm.index", [.4, .4, .35, .45]);
   set("env1.attack", .001); set("env1.decay", [3.5, 2.5, 4, 2]); set("env1.sustain", 0); set("env1.release", [2, 1.5, 3, 1.5]);
   set("env2.attack", .001); set("env2.decay", [1.8, 1.2, 2.2, .9]); set("env2.sustain", 0); set("env2.release", .5); },
  x: {rows: {"fx.sluice.on": 1, "fx.sluice.preset": ["metal veil", "membrane", "skin", "bells & whistles"], "fx.sluice.dryWet": [.45, .5, .5, .5],
    "fx.scape.on": 1, "fx.scape.verb.mix": .25, "fx.scape.verb.decay": [2.5, 1.8, 1.8, 3.5], "fx.scape.verb.size": .5}}},

 {id: "d-trance-lead", group: "Bass and leads", name: "Trance lead, dotted echo",
  desc: "A supersaw lead for the dotted-eighth echo: nine detuned saws and a second, a low-pass opened by ENV 2, Echo at the dotted eighth, Scape and Bulwark's glue. A the pluck lead · B sync: the ratio swoops into each note · C an octave up, tighter · D a long, open pad-lead with a bigger room. Echo's time is 375 ms, the dotted eighth at 120 bpm.",
  build(set, st, R) { st.tables = [[SAW, SYNC, SAW, SAW], [SAW, SAW, SAW, SAW]]; st.puck = [0, 0];
   set("osc1.wt.frame", [.55, .55, .55, .7]); set("osc1.unison", [9, 7, 7, 9]); set("osc1.detune", [.3, .25, .2, .35]); set("osc1.width", 1); set("osc1.coupling", 0); set("osc1.octave", [0, 0, 1, 0]); set("mix.osc1", -9);
   set("osc1.wt.syncIn", 0); set("osc1.wt.sync", [1, 1.5, 1, 1]); set("osc1.wt.syncSoft", .3);
   set("osc2.on", 1); set("osc2.wt.frame", 1); set("osc2.unison", 3); set("osc2.detune", .15); set("osc2.octave", [0, 0, 1, -1]); set("mix.osc2", -12);
   R(1, 3, "osc1.wt.sync", [0, .15, 0, 0]); R(2, 3, "osc1.wt.frame", [.45, .45, .45, .3]);
   set("filter.mode", 1); set("filter.cutoff", [2800, 3500, 2200, 4500]); set("filter.resonance", [.25, .2, .35, .15]); set("filter.keytrack", .6); set("filter.envAmt", [2.5, 3, 2, 1.5]);
   set("env2.attack", .001); set("env2.decay", [.18, .25, .15, .5]); set("env2.sustain", [.1, .2, 0, .4]); set("env2.release", .3);
   set("env1.attack", .003); set("env1.decay", .3); set("env1.sustain", [.8, .9, .7, .9]); set("env1.release", [.25, .3, .2, .5]); },
  x: {rows: {"fx.echo.on": 1, "fx.echo.time.mode": "sec", "fx.echo.time.ms": 375, "fx.echo.mix": [22, 22, 22, 28], "fx.echo.fb.amount": 38,
    "fx.scape.on": 1, "fx.scape.verb.mix": [.18, .18, .2, .35], "fx.scape.verb.decay": [1.8, 1.8, 1.8, 3.5],
    "fx.bulwark.on": 1, "fx.bulwark.compressor.comp.thr": -18, "fx.bulwark.compressor.comp.ratio": 3}}},

 {id: "d-reese-dnb", group: "Bass and leads", name: "Reese, drum and bass",
  desc: "A neuro Reese: two saws an octave down, detuned so they beat, a low-pass LFO 1 sweeps, a sine sub, Kiln's tube drive and Bulwark; Shriek's fold and Mangle bite further round the pad. A the roller · B faster sweep, deeper beating, Shriek folding · C slow and low · D wide and hard: three members, Shriek and Mangle together.",
  build(set, st, R) { st.tables = [[SAW, SAW, SAW, SAW], [SAW, SAW, SAW, SAW]]; st.puck = [0, 0];
   set("osc1.wt.frame", .8); set("osc1.octave", -1); set("osc1.unison", [2, 3, 2, 3]); set("osc1.detune", [.15, .2, .12, .25]); set("osc1.width", .6); set("mix.osc1", -12);
   set("osc2.on", 1); set("osc2.wt.frame", 1); set("osc2.octave", -1); set("osc2.unison", 1); set("osc2.fine", [12, 18, 8, 24]); set("mix.osc2", -13);
   st.lfo = [L4(SINE5, TRI5, SINE5, WOB5), L4(SINE5)]; set("lfo1.rate", [.6, 1.4, .25, 2.2]); set("lfo2.rate", .2);
   R(1, 1, "filter.cutoff", [.15, .2, .1, .25]); R(2, 2, "osc1.wt.frame", .2);
   set("filter.mode", 1); set("filter.cutoff", [450, 600, 350, 900]); set("filter.resonance", [.3, .4, .3, .45]); set("filter.keytrack", .4); set("filter.envAmt", [1, 1.5, .5, 1]);
   set("env1.attack", .004); set("env1.decay", .4); set("env1.sustain", .9); set("env1.release", .15);
   set("env2.attack", .001); set("env2.decay", .3); set("env2.sustain", 0); set("env2.release", .2); },
  x: {rows: {"sub.on": 1, "sub.wave": "sine", "sub.octave": 1, "sub.env": "ENV 1", "mix.sub": -16,
    "fx.drive.on": 1, "fx.drive.drive.autogain": "on", "fx.drive.drive.curve": "tube", "fx.drive.drive.amount": [6, 9, 5, 12], "fx.drive.drive.mix": .6,
    "fx.shriek.on": [0, 1, 0, 1], "fx.shriek.auto": 1, "fx.shriek.out": -10, "fx.shriek.s1.a": "Fold", "fx.shriek.s1.b": "Tube", "fx.shriek.s1.drive": [12, 18, 12, 24],
    "fx.mangle.on": [0, 0, 0, 1], "fx.mangle.mangle.mode": "classic crush", "fx.mangle.mangle.mix": .3,
    ...ATM_ROWS}}},

 {id: "d-glass-choir", group: "Pads and resonance", name: "Glass choir, ambient",
  desc: "An ambient pad on the Glass choir table (a soft 1/n choir with a bloom of bell-like partials that drifts up across the frames), nine slow members and an octave of shimmer, in a long Scape. A a choir of glass · B the vowel table, ah to ee · C the organ's registrations, breathing · D the glass again, in a wash of Echo and Sluice's shimmer fog. LFO 1 drifts the frame and LFO 2 the filter; nothing here moves the pad.",
  build(set, st, R) { st.tables = [[DT("glass"), VOWEL, ORG, DT("glass")], [DT("glass"), DT("glass"), DT("glass"), DT("glass")]]; st.puck = [.3, .3];
   set("osc1.wt.frame", [.3, .4, .5, .5]); set("osc1.unison", 9); set("osc1.detune", [.2, .22, .15, .25]); set("osc1.coupling", .1); set("osc1.width", 1); set("mix.osc1", -2);
   set("osc2.on", 1); set("osc2.wt.frame", .6); set("osc2.unison", 3); set("osc2.detune", .1); set("osc2.octave", 1); set("mix.osc2", -10);
   st.lfo = [L4(SINE5), L4(SINE5, TRI5, SINE5, TRI5)]; set("lfo1.rate", .13); set("lfo2.rate", .05);
   R(1, 1, "osc1.wt.frame", .15); R(2, 2, "filter.cutoff", .12);
   set("filter.mode", 1); set("filter.cutoff", 4500); set("filter.resonance", .1);
   set("env1.attack", [1.2, 1.5, 1, 2]); set("env1.decay", 1); set("env1.sustain", .9); set("env1.release", [3, 3.5, 3, 5]); },
  x: {rows: {"fx.scape.on": 1, "fx.scape.verb.mix": [.45, .5, .5, .55], "fx.scape.verb.decay": [6, 8, 7, 10], "fx.scape.verb.size": .8,
    "fx.echo.on": [0, 1, 0, 1], "fx.echo.time.mode": "sec", "fx.echo.time.ms": 480, "fx.echo.mix": 30, "fx.echo.fb.amount": 55,
    "fx.sluice.on": [0, 0, 0, 1], "fx.sluice.preset": "shimmer fog", "fx.sluice.dryWet": .4}}},

 {id: "d-electro-bleeps", group: "Bass and leads", name: "Electro bleeps",
  desc: "Ear candy for the FX rack: short synced and folded bleeps with a pitch zap from ENV 2, and a routing that changes under the pad. A Mangle's crush into Echo and the room · B clean into Echo, the room · C crushed, then the room alone · D crushed, then Echo alone. The wires: Filter 2 > Mangle > Echo > Scape and the others, each corner its own set (see the routing board on the FX page).",
  build(set, st, R) { st.tables = [[SYNC, FMT, FOLD, SAW], [SAW, SAW, SAW, SAW]]; st.puck = [0, 0];
   set("osc1.wt.frame", [.4, .5, .3, 1]); set("osc1.unison", 1); set("osc1.width", .5); set("mix.osc1", 3);
   R(1, 3, "osc1.wt.frame", [.4, .3, .5, -.3]); R(2, 3, "osc1.fine", [-.5, 0, -1, -.25]);
   set("env1.attack", .001); set("env1.decay", [.18, .12, .25, .3]); set("env1.sustain", 0); set("env1.release", .05);
   set("env2.attack", .001); set("env2.decay", [.1, .08, .12, .15]); set("env2.sustain", 0); set("env2.release", .05); },
  x: {rows: {"fx.mangle.on": 1, "fx.mangle.mangle.mode": ["classic crush", "delta mod", "noise-shaped", "period lock"], "fx.mangle.mangle.poverty": [.35, .5, .3, .6], "fx.mangle.mangle.mix": .6,
    "fx.echo.on": 1, "fx.echo.time.mode": "sec", "fx.echo.time.ms": [187, 187, 250, 125], "fx.echo.route.mode": "pingpong", "fx.echo.mix": [30, 30, 30, 36], "fx.echo.fb.amount": 50,
    "fx.scape.on": 1, "fx.scape.verb.mix": .25, "fx.scape.verb.decay": 1.8},
   wires: [["f2", "mangle", [1, 0, 1, 1]], ["mangle", "echo", [1, 0, 0, 1]], ["mangle", "scape", [0, 0, 1, 0]], ["f2", "echo", [0, 1, 0, 0]], ["echo", "scape", [1, 1, 0, 0]],
    ["echo", "out", [0, 0, 0, 1]], ["scape", "out", [1, 1, 1, 0]]]}},
 {id: "d-synthwave-lead", group: "Bass and leads", name: "Synthwave lead, night drive",
  desc: "A chorused analog lead: three detuned saws and an octave below, a 5.2 Hz vibrato on LFO 1, ENV 2 opening the filter and the frame on each note, Kiln's tube for warmth, a dotted-eighth ping-pong echo and a long room. A the lead · B darker, slower vibrato, wider · C hard-synced: an octave up with a swooping sync · D a pad-lead: a slow attack, five members and a wash.",
  build(set, st, R) { st.tables = [[SAW, SAW, SYNC, SAW], [SAW, SAW, SAW, SAW]]; st.puck = [0, 0];
   set("osc1.wt.frame", [.6, .5, .55, .6]); set("osc1.unison", [3, 3, 3, 5]); set("osc1.detune", [.12, .15, .1, .2]); set("osc1.width", 1); set("osc1.octave", [0, 0, 1, 0]); set("mix.osc1", -6);
   set("osc1.wt.syncIn", 0); set("osc1.wt.sync", [1, 1, 1.5, 1]); set("osc1.wt.syncSoft", .3);
   set("osc2.on", 1); set("osc2.wt.frame", 1); set("osc2.octave", -1); set("osc2.unison", 2); set("osc2.detune", .1); set("mix.osc2", -11);
   st.lfo = [L4(SINE5), L4(SINE5)]; set("lfo1.rate", [5.2, 4.2, 5.5, 3.5]);
   R(1, 1, "osc1.fine", [.06, .06, .05, .05]); R(2, 3, "osc1.wt.frame", [.3, .3, .3, .25]); R(3, 3, "osc1.wt.sync", [0, 0, .15, 0]);
   set("filter.mode", 1); set("filter.cutoff", [3200, 2500, 4200, 2000]); set("filter.resonance", .2); set("filter.keytrack", .5); set("filter.envAmt", [1.5, 1, 1.8, 1]);
   set("env1.attack", [.01, .01, .005, .4]); set("env1.decay", .3); set("env1.sustain", [.8, .8, .75, .9]); set("env1.release", [.5, .6, .4, 1.5]);
   set("env2.attack", .001); set("env2.decay", [.4, .5, .3, .9]); set("env2.sustain", [.3, .3, .2, .5]); set("env2.release", .4); },
  x: {rows: {"fx.drive.on": 1, "fx.drive.drive.autogain": "on", "fx.drive.drive.curve": "tube", "fx.drive.drive.amount": 3, "fx.drive.drive.mix": .3,
    "fx.echo.on": 1, "fx.echo.time.mode": "sec", "fx.echo.time.ms": 375, "fx.echo.route.mode": "pingpong", "fx.echo.mix": [25, 25, 28, 30], "fx.echo.fb.amount": 40,
    "fx.scape.on": 1, "fx.scape.verb.mix": [.3, .3, .3, .45], "fx.scape.verb.decay": [3, 3.5, 3, 6], "fx.scape.verb.size": .65,
    "fx.bulwark.on": 1, "fx.bulwark.compressor.comp.thr": -20, "fx.bulwark.compressor.comp.ratio": 3}}},

 {id: "d-synthwave-pad", group: "Pads and resonance", name: "Analog pad, neon",
  desc: "A warm analog pad: seven detuned saws and a shimmer an octave up, a slow attack, LFO 1 breathing the frame and LFO 2 the filter, ENV 2 blooming it open, in dotted echo and a huge room. A the pad · B slower and wider, darker · C an octave down, a drone · D bright and wide, five seconds of release.",
  build(set, st, R) { st.tables = [[SAW, SAW, SAW, SAW], [SAW, SAW, SAW, SAW]]; st.puck = [0, 0];
   set("osc1.wt.frame", .5); set("osc1.unison", 7); set("osc1.detune", [.25, .3, .2, .35]); set("osc1.coupling", .05); set("osc1.width", 1); set("osc1.octave", [0, 0, -1, 0]); set("mix.osc1", -3);
   set("osc2.on", 1); set("osc2.wt.frame", .8); set("osc2.unison", 3); set("osc2.detune", .15); set("osc2.octave", 1); set("mix.osc2", -10);
   st.lfo = [L4(SINE5), L4(SINE5, TRI5, SINE5, TRI5)]; set("lfo1.rate", [.2, .15, .1, .25]); set("lfo2.rate", [.08, .06, .05, .1]);
   R(1, 1, "osc1.wt.frame", .2); R(2, 2, "filter.cutoff", .15); R(3, 3, "osc1.wt.frame", .25);
   set("filter.mode", 1); set("filter.cutoff", [1800, 1300, 1000, 3500]); set("filter.resonance", .15); set("filter.keytrack", .4);
   set("env1.attack", [.8, 1.2, 1.5, .6]); set("env1.decay", 1); set("env1.sustain", .9); set("env1.release", [2.5, 3.5, 4, 5]);
   set("env2.attack", [.8, 1.2, 1.5, .6]); set("env2.decay", 2); set("env2.sustain", .5); set("env2.release", 2); },
  x: {rows: {"fx.echo.on": 1, "fx.echo.time.mode": "sec", "fx.echo.time.ms": 375, "fx.echo.route.mode": "pingpong", "fx.echo.mix": [22, 25, 20, 28], "fx.echo.fb.amount": 45,
    "fx.scape.on": 1, "fx.scape.verb.mix": [.4, .45, .5, .45], "fx.scape.verb.decay": [4, 5, 6, 7], "fx.scape.verb.size": .8}}},

 {id: "d-hyperpop-lead", group: "Bass and leads", name: "Hyperpop lead, glitter",
  desc: "A bright, detuned lead with a pitch zap: five to seven hard-synced saws, ENV 2 dropping the pitch into each note and sweeping the frame, a whistle an octave above, Mangle's crush for the glitter, a short ping-pong echo and a bright room. A the glitter lead · B folded and wider, more crush · C a darker detuned chord-stack · D the synced screech, three-times sync.",
  build(set, st, R) { st.tables = [[SYNC, FOLD, SAW, SYNC], [KT("whistle"), KT("whistle"), KT("whistle"), KT("whistle")]]; st.puck = [0, 0];
   set("osc1.wt.frame", [.5, .35, .7, .6]); set("osc1.unison", [5, 7, 5, 5]); set("osc1.detune", [.4, .5, .3, .45]); set("osc1.width", 1); set("osc1.coupling", 0); set("mix.osc1", -7);
   set("osc1.wt.syncIn", 0); set("osc1.wt.sync", [1.5, 1, 1, 3]); set("osc1.wt.syncSoft", .2);
   set("osc2.on", 1); set("osc2.wt.frame", .5); set("osc2.unison", 1); set("osc2.octave", 1); set("mix.osc2", -11);
   st.lfo = [L4(SINE5), L4(SINE5)]; set("lfo1.rate", [6, 6.5, 5, 7]);
   R(1, 3, "osc1.fine", [.6, .4, .8, .5]); R(2, 3, "osc1.wt.frame", [.4, .4, .3, .4]); R(3, 1, "osc1.fine", .05);
   set("filter.mode", 1); set("filter.cutoff", [9000, 7000, 5000, 11000]); set("filter.resonance", .15); set("filter.keytrack", .6);
   set("env1.attack", .002); set("env1.decay", .3); set("env1.sustain", [.7, .7, .6, .8]); set("env1.release", [.3, .25, .3, .35]);
   set("env2.attack", .001); set("env2.decay", [.12, .1, .15, .08]); set("env2.sustain", 0); set("env2.release", .1); },
  x: {rows: {"fx.mangle.on": [1, 1, 0, 1], "fx.mangle.mangle.mode": "classic crush", "fx.mangle.mangle.poverty": [.3, .45, .3, .35], "fx.mangle.mangle.mix": [.3, .45, .3, .4],
    "fx.echo.on": 1, "fx.echo.time.mode": "sec", "fx.echo.time.ms": 187, "fx.echo.route.mode": "pingpong", "fx.echo.mix": [26, 28, 24, 30], "fx.echo.fb.amount": 42,
    "fx.scape.on": 1, "fx.scape.verb.mix": [.25, .28, .3, .25], "fx.scape.verb.decay": [1.8, 2, 2.5, 1.8], "fx.scape.verb.size": .45,
    "fx.bulwark.on": 1, "fx.bulwark.compressor.comp.thr": -18, "fx.bulwark.compressor.comp.ratio": 3}}},

 {id: "d-phonk-808", group: "Bass and leads", name: "Phonk cowbell and 808",
  desc: "Cowbell and a distorted 808: the Cowbell table (two square tones a fifth apart) for the bell, the 808 table (a sine that clips toward a square) with ENV 2 dropping the pitch for the slide. Shriek's overdrive and fold, then Bulwark's ATM preset, with a sine sub under the 808. A the cowbell in a short echo · B a clean 808 slide · C a long, hard-clipped 808 · D both together, the bell high over the bass.",
  build(set, st, R) { st.tables = [[DT("cowbell"), DT("808"), DT("808"), DT("cowbell")], [DT("808"), DT("808"), DT("808"), DT("808")]]; st.puck = [0, 0];
   set("osc1.wt.frame", [.35, .15, .55, .3]); set("osc1.unison", 1); set("osc1.width", .4); set("osc1.octave", [1, -1, -1, 1]); set("mix.osc1", -8);
   set("osc2.on", [0, 0, 0, 1]); set("osc2.wt.frame", .45); set("osc2.unison", 1); set("osc2.octave", -1); set("mix.osc2", -9);
   R(1, 3, "osc1.fine", [0, .8, .8, 0]); R(2, 3, "osc1.fine", [0, .8, .8, 0]); R(3, 3, "osc1.wt.frame", [-.2, .3, .25, -.2]); R(4, 3, "osc2.fine", [0, 0, 0, .8]);
   set("filter.mode", 1); set("filter.cutoff", [6000, 2500, 2500, 6000]); set("filter.resonance", .15);
   set("env1.attack", .001); set("env1.decay", [.2, 1.1, 1.6, .35]); set("env1.sustain", [0, .4, .5, 0]); set("env1.release", [.12, .35, .5, .2]);
   set("env2.attack", .001); set("env2.decay", [.1, .09, .12, .1]); set("env2.sustain", 0); set("env2.release", .1); },
  x: {rows: {"sub.on": [0, 1, 1, 1], "sub.wave": "sine", "sub.octave": 1, "sub.env": "ENV 1", "mix.sub": -8,
    "fx.shriek.on": 1, "fx.shriek.auto": 1, "fx.shriek.s1.drive": [14, 22, 34, 24], "fx.shriek.s1.a": "Overdrive", "fx.shriek.s1.b": "Fold", "fx.shriek.s1.morph": [.2, .3, .7, .4], "fx.shriek.wet": 1, "fx.shriek.out": -14,
    ...ATM_ROWS,
    "fx.echo.on": [1, 0, 0, 1], "fx.echo.time.mode": "sec", "fx.echo.time.ms": 250, "fx.echo.mix": 22, "fx.echo.fb.amount": 38,
    "fx.scape.on": 1, "fx.scape.verb.mix": [.12, .08, .1, .12], "fx.scape.verb.decay": 1.4}}},

 {id: "d-acid-line", group: "Bass and leads", name: "Acid line, techno",
  desc: "A squelching acid bass line: one saw an octave down, a screaming low-pass whose cutoff ENV 2 slams open and whose LFO 1 breathes, Shriek's overdrive, Bulwark's ATM preset, a dotted-eighth echo. A the acid line · B a tighter, shorter squelch · C a deep, heavy line, resonance up · D two detuned members, a snarling hoover.",
  build(set, st, R) { st.tables = [[SAW, SAW, SAW, SAW], [SAW, SAW, SAW, SAW]]; st.puck = [0, 0];
   set("osc1.wt.frame", [.9, .5, .9, .7]); set("osc1.octave", -1); set("osc1.unison", [1, 1, 1, 2]); set("osc1.detune", .1); set("osc1.width", .4); set("mix.osc1", -14);
   st.lfo = [L4(SINE5, TRI5, SINE5, WOB5), L4(SINE5)]; set("lfo1.rate", [.4, .5, .2, .8]);
   R(1, 1, "filter.cutoff", [.1, .15, .08, .2]); R(2, 3, "osc1.wt.frame", .3);
   set("filter.mode", 1); set("filter.cutoff", [350, 500, 300, 450]); set("filter.resonance", [.8, .7, .85, .75]); set("filter.keytrack", .5); set("filter.envAmt", [4, 3.5, 4.5, 3]);
   set("env1.attack", .002); set("env1.decay", .3); set("env1.sustain", .8); set("env1.release", .08);
   set("env2.attack", .001); set("env2.decay", [.18, .12, .3, .15]); set("env2.sustain", 0); set("env2.release", .1); },
  x: {rows: {"sub.on": 1, "sub.wave": "sine", "sub.octave": 1, "sub.env": "ENV 1", "mix.sub": -18,
    "fx.shriek.on": 1, "fx.shriek.auto": 1, "fx.shriek.s1.drive": [14, 20, 12, 24], "fx.shriek.s1.a": "Overdrive", "fx.shriek.s1.b": "Tube", "fx.shriek.s1.morph": [.2, .3, .1, .5], "fx.shriek.wet": 1, "fx.shriek.out": -14,
    ...ATM_ROWS,
    "fx.echo.on": 1, "fx.echo.time.mode": "sec", "fx.echo.time.ms": 375, "fx.echo.mix": [18, 22, 15, 28], "fx.echo.fb.amount": 35,
    "fx.scape.on": 1, "fx.scape.verb.mix": .12, "fx.scape.verb.decay": 1.2}}},

 {id: "d-neuro-formant", group: "Bass and leads", name: "Neuro bass, formant",
  desc: "A neuro, vowel-talking bass: the Formant table sweeping on LFO 1 at 3 to 8 Hz, inharmonic FM breathing with ENV 2, two members and a beating second saw, a sine sub; Shriek's fold and overdrive into Bulwark's ATM preset. A the neuro · B faster, harder · C slow, low and wide · D the fastest, three members, Mangle's delta mod on the edge.",
  build(set, st, R) { st.tables = [[FMT, FMT, FMT, FMT], [SAW, SAW, SAW, SAW]]; st.puck = [0, 0];
   set("osc1.wt.frame", [.3, .5, .2, .7]); set("osc1.octave", -1); set("osc1.unison", [2, 2, 3, 3]); set("osc1.detune", [.1, .15, .2, .25]); set("osc1.width", .6); set("mix.osc1", -14);
   set("osc1.fm.source", 0); set("osc1.fm.type", 0); set("osc1.fm.shape", 0); set("osc1.fm.ratio", 2.01); set("osc1.fm.index", [.1, .3, .2, .4]);
   set("osc2.on", 1); set("osc2.wt.frame", 1); set("osc2.octave", -1); set("osc2.unison", 1); set("osc2.fine", [9, -11, 14, 17]); set("mix.osc2", -15);
   st.lfo = [L4(SINE5, TRI5, SINE5, WOB5), L4(SINE5)]; set("lfo1.rate", [3, 5.5, 1.5, 8]); set("lfo2.rate", .25);
   R(1, 1, "osc1.wt.frame", [.5, .6, .5, .6]); R(2, 1, "filter.cutoff", .15); R(3, 3, "osc1.fm.index", .15); R(4, 2, "osc1.wt.frame", .1);
   set("filter.mode", 1); set("filter.cutoff", [1400, 1800, 1000, 2400]); set("filter.resonance", .35); set("filter.keytrack", .4); set("filter.envAmt", 1);
   set("env1.attack", .004); set("env1.decay", .4); set("env1.sustain", .9); set("env1.release", .12);
   set("env2.attack", .001); set("env2.decay", .3); set("env2.sustain", 0); set("env2.release", .2); },
  x: {rows: {"sub.on": 1, "sub.wave": "sine", "sub.octave": 1, "sub.env": "ENV 1", "mix.sub": -12,
    "fx.shriek.on": 1, "fx.shriek.auto": 1, "fx.shriek.s1.drive": [28, 32, 24, 36], "fx.shriek.s1.a": "Fold", "fx.shriek.s1.b": "Overdrive", "fx.shriek.s1.morph": [.5, .6, .3, .8], "fx.shriek.wet": 1, "fx.shriek.out": -16,
    ...ATM_ROWS,
    "fx.mangle.on": [0, 0, 0, 1], "fx.mangle.mangle.mode": "delta mod", "fx.mangle.mangle.mix": .3,
    "fx.scape.on": 1, "fx.scape.verb.mix": .1, "fx.scape.verb.decay": 1.2}}},

 {id: "d-wobble-bass", group: "Bass and leads", name: "Wobble bass, half-time",
  desc: "A wobble: saws an octave down through a low-pass that LFO 1 sweeps deeply (the shapes change by corner: a sine, a triangle, a rising ramp, a wobble), LFO 2 breathing the frame, a sine sub; Shriek's tube and overdrive, then Bulwark's ATM preset. A a slow half-time wobble · B a medium wobble · C the ramp's rising growl · D fast and hard.",
  build(set, st, R) { st.tables = [[SAW, SAW, SAW, SAW], [SAW, SAW, SAW, SAW]]; st.puck = [0, 0];
   set("osc1.wt.frame", [.8, .9, .7, 1]); set("osc1.octave", -1); set("osc1.unison", [2, 2, 3, 3]); set("osc1.detune", [.1, .12, .15, .2]); set("osc1.width", .6); set("mix.osc1", -14);
   set("osc2.on", 1); set("osc2.wt.frame", 1); set("osc2.octave", -1); set("osc2.unison", 1); set("osc2.fine", [8, 10, 12, 14]); set("mix.osc2", -15);
   st.lfo = [L4(SINE5, TRI5, RUP5, WOB5), L4(SINE5)]; set("lfo1.rate", [1.5, 2.5, 4, 6]); set("lfo2.rate", .3);
   R(1, 1, "filter.cutoff", .3); R(2, 2, "osc1.wt.frame", .15);
   set("filter.mode", 1); set("filter.cutoff", [250, 300, 350, 400]); set("filter.resonance", [.45, .5, .55, .6]); set("filter.keytrack", .3); set("filter.envAmt", 1);
   set("env1.attack", .003); set("env1.decay", .4); set("env1.sustain", .9); set("env1.release", .12);
   set("env2.attack", .001); set("env2.decay", .3); set("env2.sustain", 0); set("env2.release", .2); },
  x: {rows: {"sub.on": 1, "sub.wave": "sine", "sub.octave": 1, "sub.env": "ENV 1", "mix.sub": -10,
    "fx.shriek.on": 1, "fx.shriek.auto": 1, "fx.shriek.s1.drive": [22, 26, 30, 34], "fx.shriek.s1.a": "Tube", "fx.shriek.s1.b": "Overdrive", "fx.shriek.s1.morph": [.2, .3, .4, .6], "fx.shriek.wet": 1, "fx.shriek.out": -16,
    ...ATM_ROWS,
    "fx.scape.on": 1, "fx.scape.verb.mix": .08, "fx.scape.verb.decay": 1}}},
];
/* LEVEL TRIM (the GUI session, 2026-12-11): every preset sits within about +-6 dB of Opening (peak .05 to .16 at C3 and C5, all four
   corners). DEMO_TRIM is a per-corner dB offset added to the SOURCES' mix levels only (mix.osc1, mix.osc2, mix.sub, mix.noise); the FX's
   own gains are left alone so the FX character stays. Measured by tapping the destination, playing C3 and C5 for 1.5 s. */
const DEMO_TRIM = {
  "d-toy-piano": [0, 0, 0, 5.5],
  "d-music-box": [0, 0, 4.5, 0],
  "d-concert-flute": [0, 0, 7.5, 0],
  "d-metal-skin": [0, -15, -17.5, -13.5],
  "d-glass-choir": [0, 4, 0, 5.5],
  "d-electro-bleeps": [0, 0, 4, 0],
  "d-rhodes-keys": [-12.5, -6.5, -8, -10],
  "d-house-stab": [0, 0, 5.5, -2],
  "d-synthwave-pad": [0, 0, 5, 0],
  "d-phonk-808": [-4, -7, -20.5, -17.5],
  "d-acid-line": [-4.5, 0, -5.5, -12.5],
  "d-neuro-formant": [-21.5, -23, -13, -23.5],
  "d-wobble-bass": [-5, -13.5, -16, -22],
  "d-growl-throat": [-14, -20, -5.5, -18],
  "d-reese-dnb": [0, -13.5, 0, -19]
};
DEMO_PRESETS.forEach(p => {
  const t = DEMO_TRIM[p.id]; if (!t) return;
  const plus = v => (Array.isArray(v) ? v : [v, v, v, v]).map((x, i) => x + t[i]);
  const b = p.build; p.build = (set, st, R) => b((k, v) => set(k, k === "mix.osc1" || k === "mix.osc2" ? plus(v) : v), st, R);
  if (p.x) for (const k of ["mix.sub", "mix.noise"]) if (p.x.rows[k] !== undefined) p.x.rows[k] = plus(p.x.rows[k]);
});
// right after the lab's "Start" group (opening, init), so the new sounds sit at the top of the menu
const DEMO_GROUPS = [...new Set(DEMO_PRESETS.map(p => p.group))];   // the menu builds one optgroup per run of a group, so keep each group together
DEMO_PRESETS.sort((a, b) => DEMO_GROUPS.indexOf(a.group) - DEMO_GROUPS.indexOf(b.group));
BANK.splice(2, 0, ...DEMO_PRESETS);
const DEMO_X = Object.fromEntries(DEMO_PRESETS.map(p => [p.id, p.x || null]));
