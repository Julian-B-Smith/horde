"""wt_voice.py: the job demo's voicing (poly, mono, legato) and its glide, patched into the wavetable lab's voice worklet
at build time, after wt_sources.py (GUI-92).

WHY. The human, 2026-12-15: "add in mono functionality soon, with the glide modes (including inertia spring, and
quantization modes)". The lab's engine plays every note as its own voice at a fixed 12-TET pitch. horde's pitch system
(B504, RC-3, ADR-232) is not specced yet, so this is the DEMO's stand-in, built from the legacy instrument's own glide
core (src/glide_core.h, itself a verbatim transcription of docs/design/bend-lab.html's Inertia class) rather than a new
design. The lab stays the one source of the engine (build.py cuts it whole); like wt_sources.py, every edit here replaces
an anchor that must occur exactly once, so a change to the lab fails the build loudly.

WHAT IT ADDS (inside the worklet string, a JS template literal: no backtick and no dollar-brace below).
  - a "glide" message carrying NG values (GLIDE_KEYS' order; demo-host.js builds it, wt-api.js posts it) and a 12-entry
    scale mask;
  - VOICING (voice.mode, SPEC-ENGINE VO-6's row): poly is the lab's own allocator, untouched. Mono and legato play voice 0
    only, from a held-note stack (last-note priority; releasing the sounding key returns to the newest key still held).
    Mono restarts both envelopes on every note, from where they are (no reset to 0, so no click); legato restarts them
    only when no other key is held. A change of voicing releases every held voice and empties the stack.
  - GLIDE, per voice, at the legacy control rate (16 samples), stepped 8 times per 128-sample block; the pitch the voice
    plays (vNote, which the oscillators, the sub, the noise and the filter's keytrack all read once per block) is the
    law's emitted pitch. With the law off the voice plays its note exactly, as the unpatched engine does.
      laws      off, constant time, constant rate, lag, spring: glide_core.h's step(), transcribed (constant rate's
                default 24 st/s, the spring's 4 Hz / 0.6 damping / distance curve 1 are its defaults).
      from      held (glide only while another key is down), ringing (while another note still sounds, release
                included), always (from the last note, silence included): ADR-103's three sources.
      where     poly glide (ADR-076): a new voice starts at the nearest pitch of the PREVIOUS note group (notes whose
                note-ons fall within 30 ms of each other are one group), so a single line glides from the last note and
                a chord's voices each glide from their nearest predecessor (RC-3's chord case). Mono continues from where
                the voice is, momentum included, so a spring mid-overshoot carries into the next note.
      quantize  off, chromatic, scale: glide_core.h's quantise(), a modifier on the EMITTED pitch while the law runs
                underneath, with its hysteresis (cents), its step time (ms between commits; 0 = continuous) and its
                tie-break toward the previous step. In scale mode the note being glided TO is always admitted (the
                legacy's anchored variant, ADR-111), so a played note out of the scale is never retuned at rest.
NOT BUILT: the bend lane (no pitch wheel in the demo), movable-do (ADR-112: the legacy offers it on the bend lane only),
  tempo-synced step time, and SN-7's mono sub (the sub stays one per voice; in mono and legato that is one sub).

DETERMINISM. No Math.random, no wall clock: the note-group window reads the audio clock (the samples processed), and the laws are
pure arithmetic on the voice's state.
The group window counts the samples gBlock has stepped (gFrame), not the global currentFrame, so the worklet also runs in
voice_check.mjs's shim.
"""

# the host's order: demo-host.js glideValues() builds the array in this order
GLIDE_KEYS = ["voice.mode", "glide.law", "glide.time", "glide.rate", "glide.lag", "glide.spring", "glide.damping",
              "glide.distance", "glide.from", "glide.quantize", "glide.hysteresis", "glide.stepTime", "glide.root"]
NG = len(GLIDE_KEYS)

CTOR = r"""this.gP=new Float64Array(NG_);this.gMask=new Uint8Array([1,0,1,0,1,1,0,1,0,1,0,1]);this.gMode=0;
  this.gx=new Float64Array(MAXV);this.gv=new Float64Array(MAXV);this.gD=new Float64Array(MAXV);this.gTgt=new Float64Array(MAXV);
  this.gqS=new Float64Array(MAXV);this.gqA=new Uint8Array(MAXV);this.gqT=new Float64Array(MAXV).fill(1e9);
  this.hId=new Float64Array(64);this.hNote=new Float64Array(64);this.hVel=new Float64Array(64);this.hN=0;this.mId=-1;
  this.gPrev=new Float64Array(16);this.gPrevN=0;this.gCur=new Float64Array(16);this.gCurN=0;this.gOnAt=-1e12;this.gHas=0;this.gLast=60;this.gFrame=0;
""".replace("NG_", str(NG))

MSG = r"""else if(d.type==="glide"){const m=d.v[0]|0;for(let i=0;i<NG_;i++)this.gP[i]=d.v[i];for(let i=0;i<12;i++)this.gMask[i]=d.mask[i]?1:0;
     if(m!==this.gMode){this.gMode=m;for(let v=0;v<MAXV;v++){if(this.vAct[v]&&this.vGate[v])this.release(v);this.pId[v]=-1;}this.hN=0;this.mId=-1;}}
   """.replace("NG_", str(NG))

METHODS = r""" // GUI-92 (wt_voice.py): voicing and glide. gP: 0 mode, 1 law, 2 time ms, 3 rate st/s, 4 lag ms, 5 spring Hz, 6 damping,
 // 7 distance curve, 8 from (0 held, 1 ringing, 2 always), 9 quantize (0 off, 1 chromatic, 2 scale), 10 hysteresis c,
 // 11 step time ms, 12 root
 gWhere(v,note,fresh){
   // the note group (30 ms on the audio clock, counted in processed samples): a new group makes the last one the glide's predecessors
   if(this.gFrame-this.gOnAt>0.03*sampleRate&&this.gCurN>0){this.gPrev.set(this.gCur);this.gPrevN=this.gCurN;this.gCurN=0;}
   this.gOnAt=this.gFrame;if(this.gCurN<16)this.gCur[this.gCurN++]=note;
   const P=this.gP,mono=this.gMode>0;this.gTgt[v]=note;
   let other=false,ring=false;
   if(mono){other=this.hN>1;ring=!!this.vAct[v];}
   else for(let u=0;u<MAXV;u++){if(u===v||!this.vAct[u])continue;ring=true;if(this.vGate[u])other=true;}
   const from=P[8]|0,glide=(P[1]|0)>0&&this.gHas&&(from===0?other:from===1?ring:true);
   if(!glide){this.gx[v]=note;this.gv[v]=0;this.gD[v]=0;this.gqA[v]=0;this.gqT[v]=1e9;}
   else if(mono&&!fresh){}   // mono continues from where the voice is, momentum included
   else{let src=this.gLast;if(!mono&&this.gPrevN>0){let bd=1e9;for(let i=0;i<this.gPrevN;i++){const d=Math.abs(this.gPrev[i]-note);if(d<bd){bd=d;src=this.gPrev[i];}}}
     this.gx[v]=src;this.gv[v]=0;this.gD[v]=0;this.gqA[v]=0;this.gqT[v]=1e9;}
   this.gHas=1;this.gLast=note;}
 monoOn(id,note,vel){
   let k=-1;for(let i=0;i<this.hN;i++)if(this.hId[i]===id)k=i;
   if(k>=0){for(let i=k;i<this.hN-1;i++){this.hId[i]=this.hId[i+1];this.hNote[i]=this.hNote[i+1];this.hVel[i]=this.hVel[i+1];}this.hN--;}
   if(this.hN<64){this.hId[this.hN]=id;this.hNote[this.hN]=note;this.hVel[this.hN]=vel;this.hN++;}
   this.monoPlay(id,note,vel,this.hN>1);}
 monoPlay(id,note,vel,held){
   this.mId=id;
   if(this.vAct[0]&&this.gMode===2&&held&&this.vGate[0]){this.gWhere(0,note,false);this.vId[0]=id;this.vNote[0]=this.gx[0];return;}   // legato: the pitch moves, the envelopes run on
   this.start(0,id,note,vel,!this.vAct[0]);}
 monoOff(id){
   let k=-1;for(let i=0;i<this.hN;i++)if(this.hId[i]===id)k=i;
   if(k<0)return;
   for(let i=k;i<this.hN-1;i++){this.hId[i]=this.hId[i+1];this.hNote[i]=this.hNote[i+1];this.hVel[i]=this.hVel[i+1];}this.hN--;
   if(id!==this.mId)return;
   if(this.hN===0){if(this.vAct[0]&&this.vGate[0])this.release(0);this.mId=-1;return;}
   const t=this.hN-1;this.monoPlay(this.hId[t],this.hNote[t],this.hVel[t],true);}   // back to the newest key still held
 gOsFromZeta(z){return z>=1?0:Math.exp(-Math.PI*z/Math.sqrt(1-z*z));}
 gZetaFromOs(os){const l=Math.log(Math.min(0.95,Math.max(1e-4,os)));return -l/Math.sqrt(Math.PI*Math.PI+l*l);}
 // glide_core.h's step() and quantise(), base 0 (absolute pitch), at dt = 16 samples
 gStep(v,dt){const P=this.gP,law=P[1]|0,target=this.gTgt[v];let x=this.gx[v],vel=this.gv[v],D=this.gD[v];
   const err=Math.abs(target-x);if(err>D)D=err;if(err<0.004&&Math.abs(vel)<0.02)D=0;const Dc=Math.max(D,0.01);
   if(law===1){const s=Dc/Math.max(1e-3,P[2]*1e-3)*dt,d=target-x;x+=Math.max(-s,Math.min(s,d));}
   else if(law===2){const s=P[3]*dt,d=target-x;x+=Math.max(-s,Math.min(s,d));}
   else if(law===3){const tau=Math.max(1e-4,P[4]*1e-3);x+=(target-x)*(1-Math.exp(-dt/tau));}
   else if(law===4){const w=6.283185307*P[5];let z=P[6];if(z<1&&P[7]!==1)z=this.gZetaFromOs(this.gOsFromZeta(z)*Math.pow(Dc/2,P[7]-1));
     vel+=(w*w*(target-x)-2*z*w*vel)*dt;x+=vel*dt;}
   else{x=target;vel=0;}
   this.gx[v]=x;this.gv[v]=vel;this.gD[v]=D;
   const qm=P[9]|0;if(!qm)return x;
   const root=P[12]|0,anchor=((Math.round(target)-root)%12+12)%12;let bestD=1e300,best=Math.round(x),tie=false,tied=0;
   for(let c=Math.floor(x)-12;c<=Math.ceil(x)+12;c++){
     if(qm===2){const idx=((c-root)%12+12)%12;if(!this.gMask[idx]&&idx!==anchor)continue;}
     const d=Math.abs(c-x);if(d<bestD){bestD=d;best=c;tie=false;}else if(d===bestD&&c!==best){tie=true;tied=c;}}
   const armed=this.gqA[v],step=this.gqS[v];
   if(tie){if(armed){if(Math.abs(tied-step)<Math.abs(best-step))best=tied;}else if(tied<best)best=tied;}
   const hyst=Math.max(0,P[10])/100;
   if(armed&&best!==step&&Math.abs(x-step)-Math.abs(x-best)<hyst)best=step;
   this.gqT[v]+=dt;const open=!(P[11]>0)||this.gqT[v]>=P[11]/1000;
   if(armed&&best!==step&&!open)best=step;
   if(!armed||best!==step){this.gqS[v]=best;this.gqA[v]=1;this.gqT[v]=0;}
   return best;}
 gBlock(n){const law=this.gP[1]|0,qm=this.gP[9]|0,K=Math.max(1,Math.round(n/16)),dt=n/K/sampleRate;
   for(let v=0;v<MAXV;v++){if(!this.vAct[v])continue;
     if(law===0&&qm===0){this.gx[v]=this.gTgt[v];this.gv[v]=0;this.vNote[v]=this.gTgt[v];continue;}
     let p=0;for(let k=0;k<K;k++)p=this.gStep(v,dt);this.vNote[v]=p;}
   this.gFrame+=n;}
"""

PATCHES = [
    ("this.dcx=[0,0];this.dcy=[0,0];this.clip=0;this.accMs=0;this.accN=0;this.outPk=0;", lambda a: a + "\n  " + CTOR),
    ('   else if(d.type==="on")this.noteOn(d.id,d.note,d.vel);\n', lambda a: "   " + MSG + a.lstrip()),
    ('else if(d.type==="alloff"){', lambda a: a + "this.hN=0;this.mId=-1;"),
    ("noteOn(id,note,vel){const poly=", lambda a: "noteOn(id,note,vel){if(this.gMode>0){this.monoOn(id,note,vel);return;}const poly="),
    ("noteOff(id){for(let v=0;v<MAXV;v++){", lambda a: "noteOff(id){if(this.gMode>0){this.monoOff(id);return;}for(let v=0;v<MAXV;v++){"),
    ("start(v,id,note,vel,fresh){", lambda a: a + "this.gWhere(v,note,fresh);"),
    (" process(inputs,outputs){\n", lambda a: METHODS + a),
    ("  for(let v=0;v<MAXV;v++){if(!this.vAct[v]){if(this.vTl[v])this.fTail(v,n,OS,oL,oR,fMode);continue;}",
     lambda a: "  this.gBlock(n);\n" + a),
]


def patch(text):
    for anchor, repl in PATCHES:
        n = text.count(anchor)
        if n != 1:
            raise SystemExit(f"wt_voice.py: the worklet changed shape: {anchor[:60]!r} occurs {n} times (wanted 1)")
        text = text.replace(anchor, repl(anchor))
    for bad in ("`", "${"):
        if bad in CTOR + MSG + METHODS:
            raise SystemExit("wt_voice.py: the worklet is a template literal; no backtick or dollar-brace may enter it")
    return text
