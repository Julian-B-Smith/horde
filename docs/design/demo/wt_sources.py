"""wt_sources.py: the job demo's Sub and Noise, patched into the wavetable lab's voice worklet at build time (GUI-78).

WHY. The lab's engine has two oscillators and nothing else; horde's Sub and Noise (specs/SPEC-ENGINE.md 5.5, 5.6, SN-1 to
SN-14) are sources that mix with the oscillators BEFORE the amp envelope and the filter. The lab stays the one source of
the engine (build.py cuts it whole), so this file edits the cut text: every edit replaces an anchor that must occur
exactly once, so a change to the lab fails the build loudly instead of silently dropping a source.

WHAT IT ADDS (all inside the worklet string, which is a JS template literal: no backtick and no dollar-brace below).
  - a "src" message carrying NSP values (the order SOURCE_KEYS names; demo-host.js tick() builds it, wt-api.js posts it);
  - per voice, after both oscillators have filled aL/aR: renderSrc() renders the sub and the noise at OS x the host rate
    into sL/sR WITH the governing envelope (ENV 1 = the amp envelope, ENV 2 = the lab's mod envelope) and velocity
    applied, and the three places the voice is mixed down add sL/sR after the oscillators' own amp multiply. So the
    filter sees oscillators + sub + noise, as horde's sources -> filter does. With both levels at 0 nothing runs and the
    output is bit-identical to the unpatched engine (sources_check.mjs holds that).

WHAT EACH ROW DOES (the rest of the sub's and noise's rows are not drawn on the demo's pages; see demo_data.py).
  sub.wave        sine, triangle (naive, not band-limited), square and pulse (polyBLEP; pulse DC removed), saw (polyBLEP),
                  bump (SN-2: harmonics A and B with the fade F(n) and the true peak, found on a 512-point grid), smooth
                  square (tanh(k sin)/tanh k, k = min(k_s, k_max) with k_max from the 68 dB rule, by quadrature).
  sub.octave      -3..0 octaves below the note; capped at 0.45 of the host rate (SN-1). Keytrack is always on.
  sub.pan, noise.pan   C.8's single-source law, the oscillators' own: L = cos a, R = sin a, a = (pan + 1) pi / 4.
  sub.env, noise.env   the envelope the source's level follows. ENV 2's release is its own, but the voice itself still ends
                  with ENV 1 (the demo has one voice lifetime), so a source under ENV 2 is cut when ENV 1 finishes.
  noise.type      Clean (uniform white), Crackle (pops: density, 1.5 ms decay), S&H (rate; holds the coloured white),
                  LFSR (Fibonacci register of length 7..32 767, clocked at the note's pitch x 2^(pitch/12) x M, +-1/sqrt 3).
  noise.colour    +1 white, 0 pink, -1 brown, continuous, level-matched to white (pink: Kellet's 3-pole filter, so its slope
                  is only approximately -3 dB/oct and tuned for ~44-48 kHz; brown: a 20 Hz one-pole low-pass).
  noise.pitch     the LFSR's clock only (SN-11); with nothing pitched in the chain it moves nothing, so the page shows it
                  for LFSR alone.
  noise.density, .rate, .length, .lfsrKeytrack   as SN-8.
  mix.sub, mix.noise   linear gain, 0 = exact silence (SN-4).
NOT BUILT (and so not drawn): sub tone / drive / crunch / character / order / erode / semitones / Coarse / Fine / start phase
  / keytrack / mono voice mode; the noise's Resonator, Whisper, Wind, filter and stereo spread.

DETERMINISM. No Math.random, no clock. Each voice's noise stream is a mulberry32 state seeded from a counter of fresh
voice starts, so two identical renders are bit-identical (noise state is per voice, set at a fresh start).
"""

# The order of the values the host posts (demo-host.js tick builds this same list: change both together).
SOURCE_KEYS = [
    "mix.sub", "sub.wave", "sub.octave", "sub.pulseWidth", "sub.softness",
    "sub.bumpHarmonic", "sub.bumpAmount", "sub.bumpPhase", "sub.bump2Harmonic", "sub.bump2Amount", "sub.bump2Phase",
    "sub.pan", "sub.env",
    "mix.noise", "noise.type", "noise.density", "noise.rate", "noise.length", "noise.lfsrKeytrack", "noise.colour",
    "noise.pitch", "noise.pan", "noise.env",
]
# the values that step (copied, never glided): wave, octave, the two harmonics, env, type, length, lfsrKeytrack, noise env
STEPPED = [1, 2, 5, 8, 12, 14, 17, 18, 22]

CONSTS = r"""// ---- demo sources: the Sub and the Noise (docs/design/demo/wt_sources.py) ----
const NSP=%(nsp)d,SPSTEP=%(stepped)s,LFB=[3,4,5,6,7,9,11,15],LFT=[2,3,3,5,6,5,9,14],K68=Math.pow(10,-68/20),PKG=0.33476,LFA=0.5773502691896258;
function blepR(t,dt){if(t<dt){const x=t/dt;return x+x-x*x-1;}if(t>1-dt){const x=(t-1)/dt;return x*x+x+x+1;}return 0;}
// SN-2's k_max: the largest k whose odd harmonic n (first odd >= m = 0.45 fs / f) stays 68 dB under the fundamental, by
// midpoint quadrature over a quarter cycle (the odd harmonics of tanh(k sin x) are 4/pi times its quarter-cycle integrals);
// from m <= 1 the shape is a sine, from m >= 1000 (the quadrature's reach) k is not limited
function smoothKmax(f,ks,sr){const m=0.45*sr/f;if(m>=1000)return ks;if(m<=1)return 0.001;let n=Math.ceil(m);if(n%%2===0)n++;
  const NQ=1024,ratio=k=>{let s1=0,sn=0;for(let j=0;j<NQ;j++){const x=(j+0.5)*Math.PI/2/NQ,y=Math.tanh(k*Math.sin(x));s1+=y*Math.sin(x);sn+=y*Math.sin(n*x);}return Math.abs(sn/s1);};
  if(ratio(ks)<=K68)return ks;let lo=0.001,hi=ks;for(let i=0;i<18;i++){const mid=0.5*(lo+hi);if(ratio(mid)<=K68)lo=mid;else hi=mid;}return lo;}
""" % {"nsp": len(SOURCE_KEYS), "stepped": str(STEPPED).replace(" ", "")}

CTOR = r"""this.SPT=new Float64Array(NSP);this.SPS=new Float64Array(NSP);this.sInit=false;this.sA=0;this.sL=new Float32Array(2*BS);this.sR=new Float32Array(2*BS);
  this.nCnt=0;this.nS=new Int32Array(MAXV);this.nReg=new Int32Array(MAXV);this.nLen=new Int32Array(MAXV).fill(-1);this.nPh=new Float64Array(MAXV);this.nHold=new Float64Array(MAXV);
  this.nLfPh=new Float64Array(MAXV);this.nPop=new Float64Array(MAXV);this.nC=new Float64Array(MAXV*4);this.sPh=new Float64Array(MAXV);
  this.bkc=new Float64Array(MAXV*7).fill(NaN);this.bkP=new Float64Array(MAXV).fill(1);this.skc=new Float64Array(MAXV*2).fill(NaN);this.skK=new Float64Array(MAXV).fill(1);
  """

METHODS = r""" // ---- demo sources (wt_sources.py) ----
 nU(v){let a=(this.nS[v]+0x6D2B79F5)|0;this.nS[v]=a;let t=Math.imul(a^(a>>>15),1|a);t=(t+Math.imul(t^(t>>>7),61|t))^t;return ((t^(t>>>14))>>>0)/4294967296;}
 // a fresh voice: the sub at phase 0 (startPhase is not a row here), the noise's own stream seeded from the count of fresh starts
 srcStart(v){const c=++this.nCnt;this.nS[v]=Math.imul(c,0x9E3779B1)^0x5EED5EED;this.sPh[v]=0;this.nPh[v]=1;this.nHold[v]=0;this.nLfPh[v]=0;this.nPop[v]=0;
  for(let i=0;i<4;i++)this.nC[v*4+i]=0;this.bkc[v*7]=NaN;this.skc[v*2]=NaN;
  const idx=this.SPS[17]|0,b=LFB[idx],mask=(1<<b)-1;let r=(1+Math.floor(this.nU(v)*32767))&mask;if(r===0)r=1;this.nReg[v]=r;this.nLen[v]=idx;}
 // the block's glide: continuous values follow their targets as the oscillators' do, stepped ones copy; a level at 0 is exactly 0
 srcBlock(al){const T=this.SPT,S=this.SPS;for(let i=0;i<NSP;i++){if(SPSTEP.indexOf(i)>=0)S[i]=T[i];else{const t=T[i],d=t-S[i];
   S[i]=(Math.abs(d)<=1e-12*Math.max(1,Math.abs(t))||((i===0||i===13)&&t===0&&S[i]<1e-5))?t:S[i]+d*al;}}}
 // pink (Kellet's 3-pole) and brown (20 Hz one-pole), level-matched to white, blended by colour; c >= 1 is the white itself
 nCol(v,x,c,bp,bkg){if(c>=1)return x;const C=this.nC,o=v*4;
  C[o]=0.99765*C[o]+x*0.0990460;C[o+1]=0.963*C[o+1]+x*0.2965164;C[o+2]=0.57*C[o+2]+x*1.0526913;C[o+3]=bp*C[o+3]+(1-bp)*x;
  const pk=(C[o]+C[o+1]+C[o+2]+x*0.1848)*PKG;
  return c>=0?c*x+(1-c)*pk:(1+c)*pk-c*C[o+3]*bkg;}
 // the sub and noise of voice v, mixed into sL/sR at OS x the host rate, envelope and velocity applied (sA says whether it ran)
 renderSrc(v,n,OS,vel,e2b,eb){const S=this.SPS,gs=S[0],gn=S[13];this.sA=0;if(!(gs>0||gn>0))return;
  const N=n*OS,b=OS-1,fsO=sampleRate*OS,f0=440*Math.pow(2,(this.vNote[v]-69)/12);this.sA=1;this.sL.fill(0,0,N);this.sR.fill(0,0,N);
  if(gs>0)this.subRender(v,N,b,fsO,f0,vel,S[12]===1?e2b:eb,gs);
  if(gn>0)this.noiseRender(v,N,b,fsO,f0,vel,S[22]===1?e2b:eb,gn);}
 subRender(v,N,b,fsO,f0,vel,e,gs){const S=this.SPS,sL=this.sL,sR=this.sR,wave=S[1]|0,sr=sampleRate;
  let f=f0*Math.pow(2,S[2]-3);if(f>0.45*sr)f=0.45*sr;const dt=f/fsO,w=Math.min(0.95,Math.max(0.05,S[3]));
  const ang=(S[11]+1)*Math.PI/4,cL=Math.cos(ang)*gs*vel,cR=Math.sin(ang)*gs*vel;let ph=this.sPh[v];
  let hA=0,hB=0,aA=0,aB=0,pA=0,pB=0,nrm=1,k=1;
  if(wave===5){hA=(S[5]|0)+2;hB=(S[8]|0)+2;pA=S[7];pB=S[10];   // SN-2: each extra harmonic fades out toward 0.48 of the host rate
    aA=S[6]*Math.min(1,Math.max(0,(0.48-hA*f/sr)/0.08));aB=S[9]*Math.min(1,Math.max(0,(0.48-hB*f/sr)/0.08));
    const c=this.bkc,o=v*7;if(c[o]!==f||c[o+1]!==hA||c[o+2]!==aA||c[o+3]!==pA||c[o+4]!==hB||c[o+5]!==aB||c[o+6]!==pB){
      c[o]=f;c[o+1]=hA;c[o+2]=aA;c[o+3]=pA;c[o+4]=hB;c[o+5]=aB;c[o+6]=pB;let pk=0;
      for(let j=0;j<512;j++){const x=TAU*j/512,y=Math.abs(Math.sin(x)+aA*Math.sin(hA*x+pA)+aB*Math.sin(hB*x+pB));if(y>pk)pk=y;}
      this.bkP[v]=pk>1e-9?pk:1;}
    nrm=1/this.bkP[v];}
  else if(wave===6){const ks=0.2+119.8*(1-S[4])*(1-S[4]),c=this.skc,o=v*2;
    if(c[o]!==f||c[o+1]!==ks){c[o]=f;c[o+1]=ks;this.skK[v]=smoothKmax(f,ks,sr);}k=this.skK[v];nrm=1/Math.tanh(k);}
  const dc=wave===4?2*w-1:0;   // a pulse's mean, taken out (SN-6)
  for(let s=0;s<N;s++){const t=ph;let y;
   switch(wave){
    case 0:y=Math.sin(TAU*t);break;
    case 1:y=t<0.25?4*t:(t<0.75?2-4*t:4*t-4);break;
    case 2:case 4:{const ww=wave===2?0.5:w;let u=t-ww;if(u<0)u+=1;y=(t<ww?1:-1)+blepR(t,dt)-blepR(u,dt)-dc;break;}
    case 3:y=2*t-1-blepR(t,dt);break;
    case 5:{const x=TAU*t;y=(Math.sin(x)+aA*Math.sin(hA*x+pA)+aB*Math.sin(hB*x+pB))*nrm;break;}
    default:y=Math.tanh(k*Math.sin(TAU*t))*nrm;}
   ph+=dt;if(ph>=1)ph-=1;const g=e[s>>b]*y;sL[s]+=g*cL;sR[s]+=g*cR;}
  this.sPh[v]=ph;}
 noiseRender(v,N,b,fsO,f0,vel,e,gn){const S=this.SPS,sL=this.sL,sR=this.sR,type=S[14]|0,col=S[19];
  const ang=(S[21]+1)*Math.PI/4,cL=Math.cos(ang)*gn*vel,cR=Math.sin(ang)*gn*vel;
  const bp=Math.exp(-TAU*20/fsO),bkg=Math.sqrt((1+bp)/(1-bp));   // brown's gain that holds white's variance
  let ph=this.nPh[v],hold=this.nHold[v],lph=this.nLfPh[v],pop=this.nPop[v],reg=this.nReg[v];
  const dens=S[15]/fsO,decay=Math.exp(-1/(0.0015*fsO)),rinc=Math.min(1,S[16]/fsO);
  const idx=S[17]|0,lb=LFB[idx],lt=LFT[idx],mask=(1<<lb)-1;
  if(idx!==this.nLen[v]){this.nLen[v]=idx;reg&=mask;if(reg===0)reg=1;}   // a length change masks the running register
  const fn=S[18]===1?130.8128:f0,linc=Math.min(1,fn*Math.pow(2,S[20]/12)*Math.min(mask,64)/fsO);
  for(let s=0;s<N;s++){let y;
   if(type===0)y=this.nCol(v,2*this.nU(v)-1,col,bp,bkg);
   else if(type===1){if(this.nU(v)<dens)pop=0.4+0.6*this.nU(v);else pop*=decay;y=this.nCol(v,(2*this.nU(v)-1)*pop*2.5,col,bp,bkg);}
   else if(type===2){const c=this.nCol(v,2*this.nU(v)-1,col,bp,bkg);ph+=rinc;if(ph>=1){ph-=1;hold=c;}y=hold;}
   else{lph+=linc;if(lph>=1){lph-=1;reg=((reg<<1)|(((reg>>(lb-1))^(reg>>(lt-1)))&1))&mask;}y=this.nCol(v,(reg&1)?LFA:-LFA,col,bp,bkg);}
   const g=e[s>>b]*y;sL[s]+=g*cL;sR[s]+=g*cR;}
  this.nPh[v]=ph;this.nHold[v]=hold;this.nLfPh[v]=lph;this.nPop[v]=pop;this.nReg[v]=reg;}
"""

MSG = r"""else if(d.type==="src"){for(let i=0;i<NSP;i++)this.SPT[i]=d.v[i];if(!this.sInit){this.SPS.set(this.SPT);this.sInit=true;}}
   """

TQ_N = 512
TQ_CTOR = f"this.tqAt=new Float64Array({TQ_N});this.tqId=new Int32Array({TQ_N});this.tqNote=new Float32Array({TQ_N});this.tqVel=new Float32Array({TQ_N});this.tqOn=new Uint8Array({TQ_N});this.tqH=0;this.tqT=0;"
TQ_MSG = r"""else if(d.type==="ton"||d.type==="toff"){const N=TQ_N_;if(((this.tqT+1)%N)===this.tqH){if(d.type==="ton")this.noteOn(d.id,d.note,d.vel);else this.noteOff(d.id);}
     else{const i=this.tqT;this.tqAt[i]=d.at;this.tqId[i]=d.id;this.tqNote[i]=d.note||0;this.tqVel[i]=d.vel||0;this.tqOn[i]=d.type==="ton"?1:0;this.tqT=(i+1)%N;}}
   else if(d.type==="tclear")this.tqH=this.tqT;
   """.replace("TQ_N_", str(TQ_N))
TQ_METHODS = r""" tqRun(){const N=this.tqOn.length,due=currentTime+128/sampleRate;
  while(this.tqH!==this.tqT&&this.tqAt[this.tqH]<due){const i=this.tqH;if(this.tqOn[i])this.noteOn(this.tqId[i],this.tqNote[i],this.tqVel[i]);else this.noteOff(this.tqId[i]);this.tqH=(i+1)%N;}}
"""

# (anchor, replacement builder): the anchor is replaced by the builder's text. Each must occur exactly once.
EDITS = [
    ("class WT extends AudioWorkletProcessor{", lambda a: CONSTS + a),
    ("this.dcx=[0,0];this.dcy=[0,0];this.clip=0;this.accMs=0;this.accN=0;this.outPk=0;", lambda a: a + "\n  " + CTOR),
    ('else if(d.type==="clearclip")this.clip=0;', lambda a: MSG + a),
    ("start(v,id,note,vel,fresh){this.vAct[v]=1;", lambda a: a + "if(fresh)this.srcStart(v);"),
    (" process(inputs,outputs){\n", lambda a: METHODS + a),
    ("const OS=this.os;\n  // the FM scope follows the newest held voice", lambda a: "const OS=this.os;this.srcBlock(al);\n  // the FM scope follows the newest held voice"),
    ("   const vel=this.vVel[v];\n", lambda a: a + "   this.renderSrc(v,n,OS,vel,e2b,eb);\n"),
    # the three places a voice is mixed down: the filter's input, and the unfiltered sum at 1x and at 2x
    ("Lb[s]=aL[s]*g;Rb[s]=aR[s]*g;}", lambda a: "Lb[s]=aL[s]*g;Rb[s]=aR[s]*g;if(this.sA){Lb[s]+=this.sL[s];Rb[s]+=this.sR[s];}}"),
    ("oL[s]+=this.aL[s]*g;oR[s]+=this.aR[s]*g;}", lambda a: "oL[s]+=this.aL[s]*g;oR[s]+=this.aR[s]*g;if(this.sA){oL[s]+=this.sL[s];oR[s]+=this.sR[s];}}"),
    ("a[s]+=this.aL[s]*g;b2[s]+=this.aR[s]*g;}", lambda a: "a[s]+=this.aL[s]*g;b2[s]+=this.aR[s]*g;if(this.sA){a[s]+=this.sL[s];b2[s]+=this.sR[s];}}"),
    # GUI-78 A14: timed notes for the Arp. The Arp's events used to fire from main-thread timers, which a busy page (a morph
    # drag redrawing everything) delays, so the rhythm smeared. Now the page posts each event ahead with its audio-clock
    # time and the worklet starts it in the 128-sample block it falls in. A fixed ring, so process() allocates nothing.
    ("this.dcx=[0,0];this.dcy=[0,0];this.clip=0;this.accMs=0;this.accN=0;this.outPk=0;", lambda a: a + "\n  " + TQ_CTOR),
    ('else if(d.type==="clearclip")this.clip=0;', lambda a: TQ_MSG + a),
    (" process(inputs,outputs){\n", lambda a: TQ_METHODS + a + "  this.tqRun();\n"),
]


def patch(text):
    """The wavetable engine's text (build.py's wt-engine.js) with the sub and the noise added to its worklet."""
    for anchor, build in EDITS:
        n = text.count(anchor)
        if n != 1:
            raise SystemExit(f"wt_sources.py: the wavetable lab changed shape: {anchor[:60]!r} occurs {n} times, not once; update the patch")
        text = text.replace(anchor, build(anchor))
    ALL = METHODS + CONSTS + CTOR + MSG + TQ_CTOR + TQ_MSG + TQ_METHODS
    if "`" in ALL or "${" in ALL:
        raise SystemExit("wt_sources.py: the worklet is a template literal; no backtick or dollar-brace may enter it")
    return text
