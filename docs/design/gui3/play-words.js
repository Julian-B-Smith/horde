/* WHAT EACH CONTROL DOES, IN ONE PLAIN SENTENCE (GUI-100 A3). Loaded after play.js and used only by the 1.0 page; the lab page keeps
   the spec's own text. A key stands for its whole family: osc#, env#, lfo#, filter# and eq.b# are any number, and comp.mb.~ is any band.
   Write for somebody playing: no row key, spec tag, ruling number or file name. gui3_browser_check reads every control's box and refuses one
   with no sentence here or with any of those in it. A fact about a module comes from that module's own manual or source, never from a guess. */
(function (root) {
  'use strict';
  var P = root.HORDE_PLAY; if (!P) return;

  var ENV = 'Which envelope shapes ', MUTE = 'Silences this source; it keeps running, so it comes back in place.', SOLO = 'While anything is soloed, only the soloed sources sound.';
  var IN = 'Level going into this effect.', OUT = 'Level coming out of this effect.';
  var FX = function (what) { return 'Switches ' + what + ' on. Off, the sound passes straight through.'; };
  var MENU = function (kind) { return 'Adds the ' + kind + ' lengths to the Division menu. It changes no sound by itself.'; };

  var WORDS = {
    // Voices and output
    'voice.mode': 'Poly plays every note you hold. Mono plays one at a time and restarts its envelopes on each note. Legato plays one and restarts them only when no key is held.',
    'voice.gravity': 'Pulls held notes toward pure intervals with one another, so chords settle and stop beating. At 0 they keep the keyboard’s tuning.',
    'voice.polyphony': 'How many notes can sound at once. Past that, a new note takes over an old one.',
    'quality': 'High runs the oscillators at twice the rate, which mostly cleans up Sync on bright, high notes. It uses more CPU.',
    'out.level': 'The instrument’s level, before the effects.',

    // Envelopes
    'env#.attack': 'Time from the start of a note to full level.', 'env#.decay': 'Time from full level down to Sustain.',
    'env#.sustain': 'The level held for as long as the key is down.', 'env#.release': 'Time from letting go of the key to silence.',
    'env#.velocity': 'How much harder playing raises this envelope. At 0 every note is the same, however hard you play.',

    // Oscillators
    'osc#.on': 'Switches this oscillator on. Off, it makes no sound and costs no CPU.',
    'osc#.unison': 'How many voices this oscillator stacks on each note. More is thicker and costs more CPU.',
    'osc#.octave': 'Moves the oscillator up or down in octaves.', 'osc#.semitone': 'Moves the oscillator up or down in semitones.',
    'osc#.pitch': 'Slides the pitch smoothly over several octaves, for sweeps and automation. It adds to Octave and Semitone.', 'osc#.fine': 'Fine tuning, in hundredths of a semitone.',
    'osc#.detune': 'How far apart in pitch the stacked voices sit. With Unison at 1 there is nothing to spread.',
    'osc#.coupling': 'Up, the stacked voices pull together until they lock as one. Down, they lock too, but spaced evenly around the wave, which sounds hollow. At 0 they ignore each other.',
    'osc#.pan': 'Moves the whole oscillator left or right.', 'osc#.width': 'How far the stacked voices spread between left and right. At 0 they are all in the middle.',
    'osc#.onsetLock': 'A burst at the start of each note that pulls the voices together, or pushes them apart when negative, before they loosen.',
    'osc#.dissolve': 'How long the Onset lock burst takes to fade.', 'osc#.driftDepth': 'How far each voice wanders in pitch by itself.',
    'osc#.phaseRandom': 'How scattered the voices’ starting points are. At 0 they all start together; at the top, anywhere in the wave.',
    'osc#.mute': MUTE, 'osc#.solo': SOLO,
    'osc#.table': 'The wavetable this oscillator plays: a set of waveforms you move through with Position.',
    'osc#.tablePos': 'Where in the wavetable the oscillator reads. Move it to change the waveform.',
    'osc#.tableSpread': 'Makes the stacked voices read different places in the table, around Position. At 0 they all read the same one. It works only when Blend is linear.',
    'osc#.tableLaw': 'How waveforms mix in between: linear crossfades them, and spectral log slides each harmonic’s level from one to the next.',
    'osc#.wt.sync': 'Restarts the waveform more than once in each cycle, for the tearing sound of hard sync. At 1 it does nothing.',
    'osc#.wt.syncSoft': 'Rounds off the jump at each Sync restart, from a hard edge to a smooth one. It needs Sync above 1.',
    'osc#.wt.asym': 'Squeezes one half of the waveform and stretches the other, a little like pulse width on any wave.',
    'osc#.wt.bend': 'Bunches the waveform toward its start or away from it, which changes its brightness.',
    'osc#.env': ENV + 'this oscillator’s level.',
    'mix.osc#': 'This oscillator’s level.', 'mix.sub': 'The sub’s level.', 'mix.noise': 'The noise’s level. All the way down is silent.',

    // Sub
    'sub.on': 'Switches the sub on. Off, it makes no sound and costs no CPU.', 'sub.pan': 'Moves the sub left or right.', 'sub.mute': MUTE, 'sub.solo': SOLO,
    'sub.env': ENV + 'the sub’s level.', 'sub.wave': 'The sub’s waveform. Sine is the purest; square and saw have the most harmonics.',
    'sub.octave': 'How many octaves below the played note the sub sits.',
    'sub.voiceMode': 'Per note gives every note its own sub. Mono plays one sub for the whole chord, which keeps the low end clean.',
    'sub.drive': 'Saturates the sub, so it can be heard on small speakers. At 0 it is clean.', 'sub.tone': 'A gentle filter that takes the top off the sub. Lower is darker.',

    // Noise
    'noise.on': 'Switches the noise on. Off, it makes no sound and costs no CPU.', 'noise.mute': MUTE, 'noise.solo': SOLO, 'noise.env': ENV + 'the noise’s level.',
    'noise.colour': 'From dark and rumbling, through pink in the middle, to bright white noise.', 'noise.pan': 'Moves the noise left or right.',
    'noise.resonator': 'Rings the noise at the pitch of the note, so it can be played like a blown or plucked string.', 'noise.feedback': 'How long the Resonator rings.',
    'noise.whisper': 'Shapes the noise into a whispered vowel.', 'noise.vowel': 'Which vowel the Whisper makes, sweeping through a, e, i, o and u.',
    'noise.wind': 'Turns the noise into a band that wanders up and down like wind.', 'noise.gust': 'How far and how fast the Wind wanders.',

    // LFOs
    'lfo#.voice': 'Global runs one LFO for every note. Per note gives each note its own.',
    'lfo#.kind': 'Drawn plays the shape you draw. S&H jumps to a new random value each cycle. Random glides between random values.',
    'lfo#.smooth': 'How Random moves from one value to the next: straight lines, rounded, or flowing curves.',
    'lfo#.travel': 'How a random value is reached: at once, in a set time, at a set speed, or on a spring that can overshoot.',
    'lfo#.travelTime': 'How long each move takes when Travel is Time.', 'lfo#.travelRate': 'How fast each move goes when Travel is Rate.',
    'lfo#.springHz': 'How tight the spring is when Travel is Spring. Higher gets there faster.', 'lfo#.springZeta': 'How quickly the spring settles. Low values overshoot and wobble.',
    'lfo#.strike': 'What a new note does to the random values: move on to the next, keep the current one, or go back to the first. In Global it needs Retrigger or Envelope mode on. In Per note, only Rewind makes a difference.',
    'lfo#.rate': 'How fast the LFO runs when Sync is off.', 'lfo#.sync': 'Locks the LFO to the song’s tempo, at the length set by Division.',
    'lfo#.division': 'The length of one LFO cycle in the song, when Sync is on.', 'lfo#.triplet': MENU('triplet'), 'lfo#.dotted': MENU('dotted'),
    'lfo#.retrig': 'Starts the LFO again on each new note.', 'lfo#.phase': 'Where in its shape the LFO starts on each note, with Retrigger or Envelope mode on. With only Sync on, it shifts the LFO against the song. With all three off, it changes nothing.',
    'lfo#.envMode': 'Plays the shape once for each note and holds its end while the key is down. Letting go drops it to the bottom over ENV 1’s Release.',

    // Morph
    'morph.on': 'Turns the morph pad on. Off, you hear one corner, and the other three stay as they are.',
    'morph.audible': 'Which corner you hear while the morph is off.',
    'morph.law': 'Blend mixes the corners’ settings. Quantum flips each setting to one corner at a time. Stepped moves the blend in steps.',
    'morph.count': 'How many corners a knob can blend at once: the two nearest, or all four. Blend and Stepped only.',
    'morph.glide': 'How long the sound takes to follow the pad.', 'morph.x': 'The pad’s left and right position.', 'morph.y': 'The pad’s up and down position.',
    'morph.temperature': 'Low, each corner owns a clear area of the pad. High, settings from every corner turn up all over it. In Blend and Stepped it affects only switches and menus.',
    'morph.cohesion': 'How much the settings change corner together rather than one by one. In Blend and Stepped it affects only switches and menus.',
    'morph.seed': 'Picks a different pattern of which setting goes to which corner. In Blend and Stepped it affects only switches and menus.',
    'morph.stepSync': 'Times the steps to the song’s tempo, at the length set by Division. Stepped only.', 'morph.stepRate': 'How many steps a second while Sync is off. Stepped only.',
    'morph.stepDivision': 'The length of each step in the song while Sync is on. Stepped only.', 'morph.stepTriplet': MENU('triplet'), 'morph.stepDotted': MENU('dotted'),

    // Voice filters
    'filter#.type': 'What the filter lets through: lows (LP), a band (BP), highs (HP), all but a notch, or a boosted peak. Off passes everything.',
    'filter#.cutoff': 'The frequency the filter works at.', 'filter#.resonance': 'Emphasis at the cutoff; high settings whistle and ring. On Notch it narrows the cut instead.',
    'filter#.keytrack': 'How much the cutoff follows the note you play, so high notes stay as bright as low ones.',
    'filter.order': 'How the filters join: 1 feeds 2, side by side, or 2 feeds 1. Each source enters at the filter its Route picks, so set Route to Both for side by side, or to Filter 2 for 2 into 1.',

    // Glide
    'glide.law': 'How a note slides to the next: in a set time, at a set speed, easing in, or on a spring that can overshoot.',
    'glide.time': 'How long a slide takes, near or far.', 'glide.rate': 'How fast a slide goes, so a bigger leap takes longer.',
    'glide.lag': 'How slowly the pitch eases into the new note.', 'glide.spring': 'How tight the spring is. Higher gets there faster.',
    'glide.damping': 'How quickly the spring settles. Low values overshoot and wobble around the note.',
    'glide.distance': 'How much more a big leap overshoots than a small one, when Glide is on spring and Damping is below 1. At 1 the overshoot grows in step with the leap.',
    'glide.from': 'When a note slides: only while another key is held, while an earlier note still rings, or always.',
    'glide.chord': 'Where a chord’s notes slide from: the nearest notes of the chord before, or one another.',
    'glide.quantize': 'Makes the slide move in steps, through every semitone or only the notes of a scale. The note you play keeps its pitch.',
    'glide.scale': 'The scale the slide steps through.', 'glide.root': 'The scale’s home note.',
    'glide.hysteresis': 'How firmly the slide holds each step before moving on, which stops it fluttering between two notes.',
    'glide.stepTime': 'The shortest time the slide spends on each step. At 0 it steps as fast as it moves.',
    'glide.bendRange': 'How far the pitch wheel bends, in semitones.',

    // Drive
    'fx/5.on': FX('Drive'), 'fx/5/drive.curve': 'The kind of distortion: soft rounds off, hard clips, tube adds warm even harmonics, and diode squashes one side of the wave.',
    'fx/5/drive.amount': 'How hard the sound is pushed into the distortion.',
    'fx/5/drive.shape': 'Changes the curve’s character: a harder edge on soft, a rounder corner on hard, more even harmonics on tube, a more lopsided wave on diode.',
    'fx/5/drive.mix': 'Blends the clean sound with the distorted one.', 'fx/5/io.inGain': 'Level going into Drive. More gain distorts more.', 'fx/5/io.outGain': OUT,
    'fx/5/drive.autogain': 'Evens out the level as you turn up Amount. Off, more Amount is also louder.', 'fx/5/drive.output': 'Level after the distortion. Unlike the other Output, it belongs to the sound.',

    // Mangle
    'fx/7.on': FX('Mangle'), 'fx/7/mangle.mode': 'The way the sound is broken down, each like a different kind of old or faulty digital gear.',
    'fx/7/mangle.poverty': 'How crude the sound gets. At 0 some modes are nearly clean, but others still change the sound.',
    'fx/7/mangle.character': 'The flavour of the damage. What it changes depends on Mode.', 'fx/7/mangle.mix': 'Blends the clean sound with the damaged one.',
    'fx/7/mangle.residue': 'Turns from the damaged sound to only what the damage took away. Halfway, you hear the clean sound.', 'fx/7/io.inGain': IN, 'fx/7/io.outGain': OUT,

    // Filter in the effects
    'fx/1.on': FX('the filter'), 'fx/1/fxfilter.mode': 'What the filter lets through: lows (LP), a band (BP), highs (HP), all but a notch, or a boosted peak.',
    'fx/1/fxfilter.cutoff': 'The frequency the filter works at.', 'fx/1/fxfilter.resonance': 'Emphasis at the cutoff. Near the top it rings.',
    'fx/1/fxfilter.mix': 'Blends the clean sound with the filtered one.',
    'fx/1/fxfilter.morph': 'How long the filter keeps ringing after a hit, up to ten times longer. You hear it only with Resonance near the very top, above about 97 %.',
    'fx/1/io.inGain': IN, 'fx/1/io.outGain': OUT,

    // EQ
    'fx/6.on': FX('the EQ'), 'fx/6/eq.b#.on': 'Switches this band on.', 'fx/6/eq.b#.type': 'What the band does: cuts the lows or highs away, lifts or lowers everything beyond a point (shelf), or works around one spot (peak).',
    'fx/6/eq.b#.freq': 'The frequency this band works at.', 'fx/6/eq.b#.gain': 'How much the band boosts or cuts. The two cut types don’t use it.',
    'fx/6/eq.b#.q': 'How narrow a peak is. On a shelf or a cut, higher adds a bump at the edge.', 'fx/6/eq.b#.slope': 'How steeply a cut falls away. Only the two cut types use it.',
    'fx/6/io.inGain': IN, 'fx/6/io.outGain': OUT,

    // Compressor
    'fx/8.on': FX('the compressor'), 'fx/8/comp.thr': 'The level above which the compressor turns the sound down.', 'fx/8/comp.ratio': 'How strongly it turns down what goes over the threshold.',
    'fx/8/comp.atk': 'How quickly it turns down when the sound gets loud. Slower lets the hit through.', 'fx/8/comp.rel': 'How quickly it lets go again. Auto Release takes this over when it is on.',
    'fx/8/comp.makeup': 'Raises the level afterwards, to make up for what was turned down.', 'fx/8/comp.knee': 'How gradually it starts around the threshold. At 0 it starts at once.',
    'fx/8/comp.detector': 'How it follows the level: Branching is exact, Smooth is rounder. Auto Release works only with Branching.',
    'fx/8/comp.rms': 'Whether it listens to peaks or to average loudness. Higher is more like the ear hears.', 'fx/8/comp.rmsTime': 'How long a stretch of sound the average covers.',
    'fx/8/comp.autoRel': 'Sets the release from the music: quick after short hits, slow after long loud parts.', 'fx/8/comp.relShort': 'The quick release that Auto Release uses after short hits.',
    'fx/8/comp.relLong': 'The slow release that Auto Release uses after long loud parts.', 'fx/8/comp.regen': 'Makes it listen to its own output, for a softer, more relaxed grip. Ratio then acts more gently.',
    'fx/8/comp.scOn': 'Stops the low end from driving the compressor. It changes only what the compressor listens to, not what you hear.', 'fx/8/comp.scHz': 'Below this frequency the compressor stops listening, when SC Filter is on.',
    'fx/8/comp.link': 'How much left and right are turned down together. Full keeps the stereo picture still.', 'fx/8/comp.stereo': 'Works on left and right, or on the middle and the sides.',
    'fx/8/comp.bypass': 'Lets the sound through uncompressed, to compare.', 'fx/8/comp.bands': 'One compressor for the whole sound, or three for lows, mids and highs.', 'fx/8/io.inGain': IN, 'fx/8/io.outGain': OUT,
    'fx/8/comp.mb.xLo': 'Where the lows end and the mids begin.', 'fx/8/comp.mb.xHi': 'Where the mids end and the highs begin.',
    'fx/8/comp.mb.depth': 'How much of the three-band compression you get, from none to full.', 'fx/8/comp.mb.time': 'Speeds up or slows down every band’s attack and release together.',
    'fx/8/comp.mb.upCap': 'The most that quiet parts can be raised.', 'fx/8/comp.mb.floor': 'Below this level quiet parts are left alone, so noise isn’t raised.',
    'fx/8/comp.mb.~.dnThr': 'Above this level the ~ are turned down.', 'fx/8/comp.mb.~.dnRatio': 'How strongly the ~ are turned down when loud.',
    'fx/8/comp.mb.~.upThr': 'Below this level the ~ are raised.', 'fx/8/comp.mb.~.upRatio': 'How strongly the ~ are raised when quiet.',
    'fx/8/comp.mb.~.atk': 'How quickly the compressor reacts in the ~.', 'fx/8/comp.mb.~.rel': 'How quickly the compressor lets go in the ~.', 'fx/8/comp.mb.~.gain': 'The level of the ~ afterwards.',

    // Echo
    'fx/4.on': FX('the echo'), 'fx/4/time.mode': 'Sets the echo time in milliseconds, as a rate, or locked to the song’s tempo.', 'fx/4/time.ms': 'The time between echoes, when Time Mode is sec or hz.',
    'fx/4/time.div': 'The time between echoes in the song, when Time Mode is sync.', 'fx/4/fb.amount': 'How much of each echo is repeated. Higher goes on longer.', 'fx/4/mix': 'Blends the clean sound with the echoes.',
    'fx/4/io.inGain': IN, 'fx/4/io.outGain': OUT, 'fx/4/time.offL': 'Makes the left side’s echoes earlier or later than the set time.', 'fx/4/time.offR': 'Makes the right side’s echoes earlier or later than the set time.',
    'fx/4/time.change': 'What you hear when the time changes: the echoes bend in pitch, fade across to the new time, or jump.', 'fx/4/time.law': 'How the pitch bends with repitch: like tape changing speed, or an even slide.',
    'fx/4/time.tempoMode': 'What the echoes do when the song’s tempo changes: fade across without bending, slide, or follow it exactly.',
    'fx/4/time.glide': 'How long the echoes take to bend to a new time.', 'fx/4/time.xfadeMs': 'How long the fade to a new time lasts.',
    'fx/4/route.mode': 'Standard keeps left and right apart, pingpong bounces the echoes from side to side, and midside echoes the middle and the sides.',
    'fx/4/filt.in.on': 'Filters the sound once, on its way into the echo.', 'fx/4/filt.in.hpHz': 'Takes out the lows below this before the echo.', 'fx/4/filt.in.lpHz': 'Takes out the highs above this before the echo.',
    'fx/4/filt.loop.on': 'Filters every repeat again, so the echoes change as they fade.', 'fx/4/filt.loop.hpHz': 'Each repeat loses more of the lows below this.', 'fx/4/filt.loop.lpHz': 'Each repeat loses more of the highs above this.',
    'fx/4/filt.out.on': 'Filters all the echoes once, on their way out.', 'fx/4/filt.out.hpHz': 'Takes out the lows below this from the echoes.', 'fx/4/filt.out.lpHz': 'Takes out the highs above this from the echoes.',
    'fx/4/mod.depthMs': 'How much the echo time wavers, for chorus and worn tape.', 'fx/4/mod.rateHz': 'How fast the echo time wavers.', 'fx/4/mod.shape': 'Wavers evenly, or wanders at random.',
    'fx/4/mod.spread': 'How differently left and right waver, which widens the echoes.', 'fx/4/mod.seed': 'Picks a different random pattern for drift.',

    // Sluice
    'fx/9.on': FX('Sluice'), 'fx/9/sluice.patch': 'Which of Sluice’s patches is playing. Some have different sounds in the pad’s corners; many have just one.', 'fx/9/sluice.x': 'Moves left and right between the patch’s corners. It does nothing on a patch with just one sound.', 'fx/9/sluice.y': 'Moves up and down between the patch’s corners. It does nothing on a patch with just one sound.',
    'fx/9/sluice.dryWet': 'More clean sound or more effect than the patch has. In the middle it is the patch’s own balance.', 'fx/9/sluice.width': 'Narrower or wider than the patch. In the middle it is the patch’s own width.',
    'fx/9/sluice.time': 'Shortens or stretches every delay in the patch, up to four times. In the middle it is the patch’s own.', 'fx/9/sluice.tune': 'Tunes the patch up or down by as much as two octaves. In the middle it is the patch’s own.',
    'fx/9/sluice.sync': 'Locks the patch’s times to the song’s tempo.', 'fx/9/sluice.dotted': 'Lets Sync use dotted lengths too.', 'fx/9/sluice.triplet': 'Lets Sync use triplet lengths too.',
    'fx/9/sluice.mixOverride': 'Makes Dry/wet the exact balance, instead of a move away from the patch’s own.', 'fx/9/io.inGain': IN, 'fx/9/io.outGain': OUT,

    // Scape
    'fx/2.on': FX('the reverb'), 'fx/2/verb.size': 'How big the space is. It doesn’t change how long it rings.', 'fx/2/verb.decay': 'How long the reverb takes to die away.', 'fx/2/verb.damp': 'How quickly the highs fade in the tail. Higher is darker.',
    'fx/2/verb.mix': 'Blends the clean sound with the reverb.', 'fx/2/verb.preDelay': 'The gap between the sound and its reverb.', 'fx/2/verb.erSend': 'The level of the first reflections, which place the sound in a room and widen it.',
    'fx/2/verb.erSize': 'How spread out in time the first reflections are.', 'fx/2/verb.erDecay': 'How strongly the first reflections carry on.', 'fx/2/verb.envelop': 'The level of the tail. At 0 the reverb is only its first reflections.',
    'fx/2/verb.tailDecorr': 'How different the tail is on the left and right. At 0 it is mono.', 'fx/2/verb.mixTimeMs': 'How soon separate echoes melt into a smooth tail. At 0 the reverb uses its own setting.',
    'fx/2/verb.diffuse': 'How smeared the sound is as it enters the tail. Low values let you hear separate echoes.', 'fx/2/verb.lowCut': 'Thins the lows of the tail below this.',
    'fx/2/verb.modDepth': 'How much the tail shimmers and moves.', 'fx/2/verb.modRate': 'How fast the tail moves.', 'fx/2/verb.width': 'How wide the reverb spreads, both the first reflections and the tail.',
    'fx/2/verb.bassMono': 'Keeps the reverb in the middle below this frequency, for a solid low end. At 0 it is off.', 'fx/2/verb.inHP': 'Keeps the lows below this out of the reverb. The clean sound isn’t touched.',
    'fx/2/verb.inLP': 'Keeps the highs above this out of the reverb. The clean sound isn’t touched.', 'fx/2/verb.spinDepth': 'How far the first reflections wander, which softens their metallic edge.', 'fx/2/verb.spinRate': 'How fast the first reflections wander.',
    'fx/2/verb.preGain': 'Level sent into the reverb.', 'fx/2/verb.postGain': 'Level of the reverb by itself, before Mix.', 'fx/2/io.outGain': OUT, 'fx/2/io.inGain': IN,
    'fx/2/verb.era': 'A clean reverb, or a grainy one like early digital units.', 'fx/2/verb.delayMotion': 'What you hear when Size moves: a fade to the new size, or a slide that bends the tail’s pitch.',
    'fx/2/verb.glideTime': 'How long that slide takes, when Delay motion is glide.', 'fx/2/verb.image': 'How much the reverb follows where the sound sits between left and right. At 0 it stays in the middle.',

    // Limiter
    'fx/3.on': 'Switches the limiter on. Off, peaks are no longer held down, but Input and Volume still work.', 'fx/3/lim.ceiling': 'The loudest level the output can reach.', 'fx/3/io.inGain': 'Pushes the sound into the limiter. More is louder and denser.', 'fx/3/lim.autoRel': 'Sets the release from the music: quick after short hits, slow after long loud parts.',
    'fx/3/lim.rel': 'How quickly it lets go after a peak. Auto Release takes this over when it is on.', 'fx/3/lim.relShort': 'The quick release that Auto Release uses after short hits.', 'fx/3/lim.relLong': 'The slow release that Auto Release uses after long loud parts.',
    'fx/3/io.outGain': 'The final volume. It only turns down, by up to 24 dB.'
  };
  /* A mapping reads the envelope before its velocity, so this knob can't change one: said here, and the behaviour is left alone. */
  var MAPPED = ' Where this envelope is mapped to a control, this knob doesn’t change the mapping.';
  var BAND = { lo: 'lows', mid: 'mids', hi: 'highs' };

  P.words = function (key) {
    var band = /\.mb\.(lo|mid|hi)\./.exec(key), k = key.replace(/^(osc|env|lfo|filter)\d/, '$1#').replace(/^mix\.osc\d/, 'mix.osc#').replace(/eq\.b\d/, 'eq.b#').replace(/\.mb\.(lo|mid|hi)\./, '.mb.~.');
    var t = Object.prototype.hasOwnProperty.call(WORDS, k) ? WORDS[k] : null;
    return t && (band ? t.replace('~', BAND[band[1]]) : t) + (/^env\d\.velocity$/.test(key) ? MAPPED : '');
  };

  /* The sections' headers. A section not named here is one of its page's controls under a heading that says it already. */
  var SECTIONS = {
    'main/voice': 'How many notes play at once, and how loud the instrument is.', 'main/env-1': 'The envelope the sources follow unless you pick another: how a note starts, holds and ends.',
    'sub/shape': 'The sub’s waveform.', 'sub/pitch': 'How far below the note the sub plays.', 'sub/voice': 'One sub for each note, or one for the whole chord.', 'sub/colour': 'Drive and tone for the sub.',
    'noise/source': 'The colour of the noise.', 'noise/resonator': 'A tuned ring on the noise.', 'noise/whisper': 'Whispered vowels from the noise.', 'noise/wind': 'A wandering band, like wind.', 'noise/stereo': 'Where the noise sits between left and right.',
    'morph/morph': 'Whether the pad is on, and how it moves between the corners.', 'morph/position': 'Where the pad is. Your host can automate both.', 'morph/quantum': 'How settings are shared out between the corners. In Blend and Stepped these act on switches and menus only.', 'morph/stepped': 'When the steps fall. These act in Stepped.',
    'settings/engine': 'How many notes can sound, and how much CPU the sound quality may use.', 'filters/order': 'How the two filters are joined.', 'glide/glide': 'How a note slides to the next.', 'glide/scale': 'Makes a slide move in steps, through a scale if you like.', 'glide/bend': 'How far the pitch wheel bends.',
    'mix/out': 'The instrument’s level, before the effects.',
    'fx/drive': 'Distortion, from warm to hard.', 'fx/mangle': 'Breaks the sound down like old or faulty digital gear.', 'fx/fxfilter': 'One filter over the whole sound.', 'fx/eq': 'Six bands to shape the tone.', 'fx/compressor': 'Evens out loud and quiet, over the whole sound or in three bands.',
    'fx/echo': 'Repeats the sound.', 'fx/sluice': 'Delays and filters feeding one another, with a pad for the patches that have different sounds in its corners.', 'fx/scape': 'A reverb, from a small room to a long tail.', 'fx/limiter': 'Stops the output from going over its ceiling. It is always last.'
  };
  var KINDS = [[/\/wavetable$/, 'The waveforms this oscillator reads, and how it bends them.'], [/^osc\d\/osc-\d$/, 'The stack of voices: how many, how far apart, and how they pull on one another.'], [/\/envelope$/, 'Which envelope shapes this source’s level.'],
    [/^mod\/env-/, 'An envelope you can map to most knobs, or pick as a source’s own.'], [/^mod\/lfo-/, 'A repeating or random movement you can map to most knobs.'], [/^filters\/filter-/, 'One of the two filters each note passes through. Each source picks its route on its own page.'],
    [/^(dashboard|mix)\//, 'The controls you reach for first. The rest are on its own page.'], [/^sub\/sub$/, 'One plain low note under the rest.'], [/^noise\/noise$/, 'Noise, from a rumble to a hiss.']];
  P.sectionWords = function (id) { var k = KINDS.find(function (q) { return q[0].test(id); }); return SECTIONS[id] || (k ? k[1] : null); };

  /* The shared components' own wording, swapped where this page shows it. The components are a vendored copy, so they aren't edited here. */
  var DRAWN = 'A drawing of the settings, not the sound itself', SWAP = {
    'Exempt by default': 'Left alone', 'So a random patch stays in the song’s key (ADR-321).': 'A draw never changes these, so the sound stays in the song’s key.',
    'Architecture and parameters at every unlocked level': 'Changes switches, menus and knobs in every part that isn’t locked', 'Numbers only: every unlocked level’s parameters': 'Changes only the knobs in every part that isn’t locked',
    'One step back: a draw is one undo step': 'Undoes your last change; a whole draw counts as one', 'Copies this level’s settings between two corners (ADR-322 r1)': 'Copies this part’s settings from one corner to another',
    'Chaos and Amount bound the next draw. Moving them never changes the sound.': 'Chaos is how far the next draw may go, and Amount is how many controls it moves. Moving them changes no sound.',
    'Nothing structural here': 'No switches or menus here', 'No continuous rows here': 'No knobs here', 'Architecture': 'Switches and menus', 'Parameters': 'Knobs', 'Level': 'Part', 'ARCH': 'MENUS', 'PARAMS': 'KNOBS', 'Randomize parameters': 'Randomize knobs',
    'SAMPLE, not the engine’s output': DRAWN, 'SAMPLE: a drawing of the settings, not the engine’s output': DRAWN, 'A drawing of the settings the layout names, never the engine’s output': DRAWN,
    'continuous: blends between corners, or flips and glides under QUANTUM': 'a knob: moves smoothly between corners, or flips and glides in Quantum', 'structural: snaps to one corner\'s value, whole': 'a switch or menu: jumps to one corner’s choice',
    ' Continuous rows interpolate between the corners; structural rows still snap. Their regions act in QUANTUM.': ' Knobs move smoothly between the corners; switches and menus still jump from one to the next.',
    ' Each row flips to one corner. On the pad you edit the ': ' Each setting flips to one corner. On the pad you edit the '
  };
  /* What a project asked for that this build plays differently, as the plug-in reports it: its own words where they read plainly, and ours
     where they name a key or a file's inner parts. The plug-in's session log keeps the exact lines. Said once each, however many rows. */
  var NOTICES = [[/^fx\[([^\]]+)\]: this build hosts no such module/, function (m) { return 'It uses an effect this build doesn’t have (' + m[1] + '), so it plays without it'; }],
    [/^fx\[([^\]]+)\]: .*budget/, function (m) { return 'One effect (' + m[1] + ') holds more than this build can load, so the sound plays without it'; }],
    [/values of rows this build no longer has/, function () { return 'Some of its settings are no longer part of the instrument and were left out'; }],
    [/^route .*more than the whole range/, function () { return 'One of its mappings was deeper than the whole range, so it was held to the range'; }],
    [/^route /, function () { return 'Some of its mappings don’t play in this build'; }],
    [/^mod\./, function () { return 'Some of its modulation settings didn’t fit this build and were adjusted'; }]];
  P.notices = function (said) {
    return said.map(function (t) {
      for (var i = 0; i < NOTICES.length; i++) { var m = NOTICES[i][0].exec(t); if (m) return NOTICES[i][1](m); }
      return /[\[\]{}`_]|\w\.\w|[A-Z]{2,}-\d/.test(t) ? 'Something in it doesn’t fit this build, so it may sound different' : t;
    }).filter(function (t, i, a) { return a.indexOf(t) === i; });
  };
  var COUNTS = [[/^(\d+) structural rows$/, 'switch or menu', 'switches and menus'], [/^(\d+) continuous rows$/, 'knob', 'knobs']];
  var plain = P.plain = function (t) {
    if (Object.prototype.hasOwnProperty.call(SWAP, t)) return SWAP[t];
    for (var i = 0; i < COUNTS.length; i++) { var m = COUNTS[i][0].exec(t); if (m) return 'Changes up to ' + m[1] + ' ' + (m[1] === '1' ? COUNTS[i][1] : COUNTS[i][2]) + ' here'; }
    return t;
  };
  P.plainly = function (el) {
    var w = document.createTreeWalker(el, NodeFilter.SHOW_TEXT), n, t;
    while ((n = w.nextNode())) if ((t = plain(n.data)) !== n.data) n.data = t;
    el.querySelectorAll('[title]').forEach(function (e) { if ((t = plain(e.title)) !== e.title) e.title = t; });
  };
})(typeof window !== 'undefined' ? window : globalThis);
