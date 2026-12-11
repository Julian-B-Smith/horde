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

WHAT EACH ROW DOES (specs/SPEC-ENGINE.md 5.5, 5.6, SN-1 to SN-14; the sub and the noise run at OS x the host rate here, so their
filters and time constants are set at that rate).
  sub.wave        sine, triangle (naive, not band-limited), square and pulse (polyBLEP; pulse DC removed), saw (polyBLEP),
                  bump (SN-2: harmonics A and B with the fade F(n) and the true peak, found on a 512-point grid), smooth
                  square (tanh(k sin)/tanh k, k = min(k_s, k_max) with k_max from the 68 dB rule, by quadrature).
  sub.octave, .semitones, .pitch (Coarse), .fine   the sub's frequency (SN-1): note x 2^(octave + semitones/12 + coarse/12 + fine/1200),
                  capped at 0.45 of the host rate. sub.keytrack off pins it to C2 (65.41 Hz). sub.startPhase is the phase of a
                  fresh start.
  sub.tone        a one-pole low-pass, bilinear-prewarped (SN-3). At the top of its range (20 000) it is bypassed, a choice here:
                  a one-pole at 20 kHz is not the identity, and the demo's defaults must leave every preset's sound as it was.
  sub.drive, .crunch, .character, .order   SN-5 (the saturator at twice the rate through C.15's 4th-order Butterworth, Crunch's
                  fizz path, the three characters), SN-6 (the cycle mean M, exact by a 256-point quadrature, ramped across each
                  block, then a 2 Hz DC blocker) and SN-3's two orders. Drive 0 and Crunch 0 bypass the stage exactly; it engages
                  and releases through a 5 ms crossfade. A change of order steps (no crossfade) here.
  sub.erode       SN-14: the shape is read at theta - f x a x 4 ms x n, n the voice's noise (left channel, after source, stages and
                  filter, before level, envelope and pan) x 0.25 sqrt 3. The noise runs, silent, for it. Edges: polyBLEP's width
                  follows the eroded phase's own step. The 5 ms crossfade of n is not built (the demo's voice does not change
                  the noise it reads, and erode itself glides).
  sub.pan, noise.pan   C.8's single-source law, the oscillators' own: L = cos a, R = sin a, a = (pan + 1) pi / 4.
  sub.env, noise.env   the envelope the source's level follows. ENV 2's release is its own, but the voice itself still ends
                  with ENV 1 (the demo has one voice lifetime), so a source under ENV 2 is cut when ENV 1 finishes.
  noise.type      Clean (uniform white), Crackle (pops: density, 1.5 ms decay), S&H (rate; holds the coloured white),
                  LFSR (Fibonacci register of length 7..32 767, clocked at the note's pitch x 2^(pitch/12) x M, +-1/sqrt 3).
  noise.colour    +1 white, 0 pink, -1 brown, continuous, level-matched to white (pink: Kellet's 3-pole filter, so its slope
                  is only approximately -3 dB/oct and tuned for ~44-48 kHz; brown: a 20 Hz one-pole low-pass).
  noise.resonator, .feedback   SN-9: a feedback comb tuned to the note x 2^(pitch/12), the half-sample two-tap loop, level-matched.
  noise.whisper, .vowel        SN-9: three band-passes (the five vowels, log-interpolated), normalised to white's RMS, level-matched.
  noise.wind, .gust            SN-9: a band-pass whose centre wanders (smoothstep between targets from its own stream); its
                  coefficients are refreshed every 16 samples, not every sample.
  noise.filter, .cutoff, .resonance, .keytrack   SN-10: a TPT state-variable LP / BP / HP, cutoff x (note x r / C4) ^ keytrack.
                  Its coefficients are fixed per 128-sample block (the lab's glide steps), not ramped across it.
  noise.pitch     the LFSR's clock, the Resonator's tuning and the filter's keytracking (SN-11).
  noise.spread    SN-12: a second chain for the right channel, fed by a mix of the left's and a second stream's draw
                  ((1 - s) uL + sqrt(1 - (1 - s)^2) uR), both scaled by sqrt(2 / (2 - s)). The LFSR's right register is drawn
                  independently at a fresh start (copying it from the left would never part the channels).
  noise.density, .rate, .length, .lfsrKeytrack   as SN-8.
  mix.sub, mix.noise   linear gain, 0 = exact silence (SN-4).
NOT BUILT: sub.voiceMode and sub.priority (SN-7's mono sub is ONE sub for the instrument, outside the voices, with its own instance
  of its envelope, summed after the voices' filters; this engine's sources live inside each voice before the filter, and it has no
  held-note list to follow lowest/highest/newest, so a mono sub would be a different engine part, not a row). Also not built, because
  SPEC-ENGINE 5.1 / RC-9.4 make them one-option reserved rows (v = 0 only, not host parameters): sub.pitchMode, sub.stream,
  noise.pitchMode, noise.stream, noise.mode, noise.sampleLoop, noise.sampleKeytrack, noise.sampleStart, noise.sampleRandom (SN-13: the
  sampler ships after 1.0; with no sample there is nothing to play).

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
    "sub.order", "sub.semitones", "sub.pitch", "sub.fine", "sub.startPhase", "sub.keytrack", "sub.erode", "sub.drive",
    "sub.crunch", "sub.character", "sub.tone",
    "noise.resonator", "noise.feedback", "noise.whisper", "noise.vowel", "noise.wind", "noise.gust", "noise.filter",
    "noise.cutoff", "noise.resonance", "noise.keytrack", "noise.spread",
]
# the values that step (copied, never glided): wave, octave, the two harmonics, env, type, length, lfsrKeytrack, noise env,
# then order, semitones, keytrack, character, resonator, whisper, wind, filter
STEPPED = [1, 2, 5, 8, 12, 14, 17, 18, 22, 23, 24, 28, 32, 34, 36, 38, 40]

CONSTS = r"""// ---- demo sources: the Sub and the Noise (docs/design/demo/wt_sources.py) ----
const NSP=%(nsp)d,SPSTEP=%(stepped)s,LFB=[3,4,5,6,7,9,11,15],LFT=[2,3,3,5,6,5,9,14],K68=Math.pow(10,-68/20),PKG=0.33476,LFA=0.5773502691896258;
function blepR(t,dt){if(t<dt){const x=t/dt;return x+x-x*x-1;}if(t>1-dt){const x=(t-1)/dt;return x*x+x+x+1;}return 0;}
// SN-2's k_max: the largest k whose odd harmonic n (first odd >= m = 0.45 fs / f) stays 68 dB under the fundamental, by
// midpoint quadrature over a quarter cycle (the odd harmonics of tanh(k sin x) are 4/pi times its quarter-cycle integrals);
// from m <= 1 the shape is a sine, from m >= 1000 (the quadrature's reach) k is not limited
function smoothKmax(f,ks,sr){const m=0.45*sr/f;if(m>=1000)return ks;if(m<=1)return 0.001;let n=Math.ceil(m);if(n%%2===0)n++;
  const NQ=1024,ratio=k=>{let s1=0,sn=0;for(let j=0;j<NQ;j++){const x=(j+0.5)*Math.PI/2/NQ,y=Math.tanh(k*Math.sin(x));s1+=y*Math.sin(x);sn+=y*Math.sin(n*x);}return Math.abs(sn/s1);};
  if(ratio(ks)<=K68)return ks;let lo=0.001,hi=ks;for(let i=0;i<18;i++){const mid=0.5*(lo+hi);if(ratio(mid)<=K68)lo=mid;else hi=mid;}return lo;}
const SXS=24,NZS=48,RL=Math.ceil(sampleRate*2/20)+8,VF=[[800,1150,2900],[400,1600,2700],[270,2140,2950],[450,800,2830],[325,700,2700]],VG=[1,0.7,0.4],VK=[0.18,0.12,0.10],T03=Math.tanh(0.3);
// SN-5 / C.15: the 4th-order Butterworth at 0.45 of the rate as two RBJ low-pass biquads (Q 0.5412, 1.3066) at twice the rate; the cutoff-to-rate ratio is fixed (0.45 / 2), so the table is
const BQC=new Float64Array(10);(function(){const w0=0.45*Math.PI,c=Math.cos(w0),sn=Math.sin(w0);[0.5412,1.3066].forEach((Q,i)=>{const al=sn/(2*Q),a0=1+al;BQC[5*i]=(1-c)/2/a0;BQC[5*i+1]=(1-c)/a0;BQC[5*i+2]=(1-c)/2/a0;BQC[5*i+3]=-2*c/a0;BQC[5*i+4]=(1-al)/a0;});})();
""" % {"nsp": len(SOURCE_KEYS), "stepped": str(STEPPED).replace(" ", "")}

CTOR = r"""this.SPT=new Float64Array(NSP);this.SPS=new Float64Array(NSP);this.sInit=false;this.sA=0;this.sL=new Float32Array(2*BS);this.sR=new Float32Array(2*BS);
  this.nCnt=0;this.nS=new Int32Array(MAXV);this.nS2=new Int32Array(MAXV);this.nSw=new Int32Array(MAXV);this.nReg=new Int32Array(MAXV);this.nRegR=new Int32Array(MAXV);this.nLen=new Int32Array(MAXV).fill(-1);this.nPh=new Float64Array(MAXV);this.nHold=new Float64Array(MAXV*2);
  this.nLfPh=new Float64Array(MAXV);this.nPop=new Float64Array(MAXV);this.nC=new Float64Array(MAXV*8);this.sPh=new Float64Array(MAXV);
  this.bkc=new Float64Array(MAXV*7).fill(NaN);this.bkP=new Float64Array(MAXV).fill(1);this.skc=new Float64Array(MAXV*2).fill(NaN);this.skK=new Float64Array(MAXV).fill(1);
  this.sx=new Float64Array(MAXV*SXS);this.cyc=new Float64Array(MAXV*256);this.cSig=new Float64Array(MAXV*12).fill(NaN);this.shp=new Float64Array(10);this.dp=new Float64Array(12).fill(NaN);
  this.nbL=new Float64Array(2*BS);this.nbR=new Float64Array(2*BS);this.nz=new Float64Array(MAXV*NZS);this.nLine=new Float64Array(MAXV*2*RL);this.nWp=new Int32Array(MAXV*2);
  this.nSp=new Uint8Array(MAXV);this.nRun=new Uint8Array(MAXV);this.wh=new Float64Array(12);this.whT=new Float64Array(3);this.whKey=NaN;this.whF=0;
  """

METHODS = r""" // ---- demo sources (wt_sources.py) ----
 nU(v){let a=(this.nS[v]+0x6D2B79F5)|0;this.nS[v]=a;let t=Math.imul(a^(a>>>15),1|a);t=(t+Math.imul(t^(t>>>7),61|t))^t;return ((t^(t>>>14))>>>0)/4294967296;}
 nUx(A,v){let a=(A[v]+0x6D2B79F5)|0;A[v]=a;let t=Math.imul(a^(a>>>15),1|a);t=(t+Math.imul(t^(t>>>7),61|t))^t;return ((t^(t>>>14))>>>0)/4294967296;}
 // a fresh voice: the sub at startPhase, the noise's three streams (left, right, wind) seeded from the count of fresh starts; the noise's
 // own states are set by nZero when it first runs (so a noise started mid-note takes its fresh-start state, SN-4)
 srcStart(v){const c=++this.nCnt,ph0=this.SPS[27];this.nS[v]=Math.imul(c,0x9E3779B1)^0x5EED5EED;this.nS2[v]=Math.imul(c,0x85EBCA6B)^0x2545F491;this.nSw[v]=Math.imul(c,0xC2B2AE35)^0x1B873593;
  this.sPh[v]=ph0;this.sx.fill(0,v*SXS,(v+1)*SXS);this.sx[v*SXS+4]=NaN;this.sx[v*SXS+5]=ph0;this.cSig.fill(NaN,v*12,(v+1)*12);
  this.bkc[v*7]=NaN;this.skc[v*2]=NaN;this.nRun[v]=0;this.nSp[v]=0;this.nLen[v]=-1;}
 // the noise's fresh-start state: every filter, line, hold and the walk clear; the registers drawn (left first, then right, SN-8)
 nZero(v){const S=this.SPS,Z=this.nz,o=v*NZS;Z.fill(0,o,o+NZS);for(let i=8;i<14;i++)Z[o+i]=1/3;this.nC.fill(0,v*8,v*8+8);this.nLine.fill(0,v*2*RL,(v*2+2)*RL);this.nWp[2*v]=0;this.nWp[2*v+1]=0;
  this.nPh[v]=1;this.nHold[2*v]=0;this.nHold[2*v+1]=0;this.nLfPh[v]=0;this.nPop[v]=0;
  const idx=S[17]|0,mask=(1<<LFB[idx])-1;let r=(1+Math.floor(this.nU(v)*32767))&mask;if(r===0)r=1;this.nReg[v]=r;this.nLen[v]=idx;
  r=(1+Math.floor(this.nUx(this.nS2,v)*32767))&mask;if(r===0)r=1;this.nRegR[v]=r;
  Z[o+36]=2*this.nUx(this.nSw,v)-1;Z[o+37]=2*this.nUx(this.nSw,v)-1;this.nSp[v]=0;}
 // the block's glide: continuous values follow their targets as the oscillators' do, stepped ones copy; a level at 0 is exactly 0
 srcBlock(al){const T=this.SPT,S=this.SPS;for(let i=0;i<NSP;i++){if(SPSTEP.indexOf(i)>=0)S[i]=T[i];else{const t=T[i],d=t-S[i];
   S[i]=(Math.abs(d)<=1e-12*Math.max(1,Math.abs(t))||((i===0||i===13)&&t===0&&S[i]<1e-5))?t:S[i]+d*al;}}}
 // pink (Kellet's 3-pole) and brown (20 Hz one-pole), level-matched to white, blended by colour; c >= 1 is the white itself; ch is the channel's own state
 nCol(v,ch,x,c,bp,bkg){if(c>=1)return x;const C=this.nC,o=v*8+ch*4;
  C[o]=0.99765*C[o]+x*0.0990460;C[o+1]=0.963*C[o+1]+x*0.2965164;C[o+2]=0.57*C[o+2]+x*1.0526913;C[o+3]=bp*C[o+3]+(1-bp)*x;
  const pk=(C[o]+C[o+1]+C[o+2]+x*0.1848)*PKG;
  return c>=0?c*x+(1-c)*pk:(1+c)*pk-c*C[o+3]*bkg;}
 // SN-9: a stage's gain g = sqrt((Pin + 1e-12) / (Pout + 1e-12)) from 0.3 s averages of the left channel's squares, clipped to [0.02, 30]
 nLM(q,xin,xout,al){const Z=this.nz;Z[q]+=al*(xin*xin-Z[q]);Z[q+1]+=al*(xout*xout-Z[q+1]);const g=Math.sqrt((Z[q]+1e-12)/(Z[q+1]+1e-12));return g<0.02?0.02:(g>30?30:g);}
 // SN-9's Resonator: one channel's comb; the line holds y, d is y read D = f_h / f_r - 1/2 samples back (linear interpolation)
 comb(v,ch,x,Di,Df,beta,ing){const ln=this.nLine,wi=2*v+ch,base=wi*RL,wp=this.nWp[wi],Z=this.nz,di=v*NZS+34+ch;
  let i0=wp-Di;if(i0<0)i0+=RL;let i1=i0-1;if(i1<0)i1+=RL;
  const d=(1-Df)*ln[base+i0]+Df*ln[base+i1];const y=ing*x+beta*0.5*(d+Z[di]);Z[di]=d;ln[base+wp]=y;this.nWp[wi]=wp+1>=RL?0:wp+1;return y;}
 // SN-9's Whisper: the three formant band-passes (TPT state-variable) of one channel, summed with weights N G k
 whis(q,x){const W=this.wh,Z=this.nz;let sum=0;for(let j=0;j<3;j++){const p=q+2*j,i1=Z[p],i2=Z[p+1],v3=x-i2,v1=W[4*j]*i1+W[4*j+1]*v3,v2=i2+W[4*j+1]*i1+W[4*j+2]*v3;Z[p]=2*v1-i1;Z[p+1]=2*v2-i2;sum+=W[4*j+3]*v1;}return sum;}
 // the formants for a vowel v in [0, 1] (4v sweeps a-e-i-o-u, log-interpolated, capped at 0.45 of the rate) and N, which makes white noise in give the same RMS out
 whCoef(vw,fs){if(this.whKey===vw&&this.whF===fs)return;this.whKey=vw;this.whF=fs;const W=this.wh,T=this.whT,x=Math.min(4,Math.max(0,vw*4)),i0=Math.min(3,Math.floor(x)),fr=x-i0;
  for(let j=0;j<3;j++){const fa=VF[i0][j],fb=VF[i0+1][j],f=Math.min(Math.exp(Math.log(fa)*(1-fr)+Math.log(fb)*fr),0.45*fs),g=Math.tan(Math.PI*f/fs),k=VK[j],a1=1/(1+g*(g+k));T[j]=g;W[4*j]=a1;W[4*j+1]=g*a1;W[4*j+2]=g*g*a1;}
  let acc=0;for(let i=0;i<256;i++){const tn=Math.tan(Math.PI*(i+0.5)/512);let re=0,im=0;
   for(let j=0;j<3;j++){const xx=tn/T[j],a=1-xx*xx,bb=VK[j]*xx,den=a*a+bb*bb,wg=VG[j]*VK[j];re+=wg*xx*bb/den;im+=wg*xx*a/den;}acc+=re*re+im*im;}
  const N=1/Math.sqrt(acc/256);for(let j=0;j<3;j++)W[4*j+3]=N*VG[j]*VK[j];}
 // the sub's saturator (SN-5): S the character's curve; m, g and the make-up k = min(4, 0.7071 / sigma), sigma the RMS about its mean of S(g sin 2 pi theta), set when drive or character moves
 satS(u,ch){if(ch===0)return Math.tanh(u+0.3)-T03;if(ch===1){if(u>=0)return u/Math.sqrt(Math.sqrt(1+u*u*u*u));const q=u/0.6;return 0.6*q/Math.sqrt(Math.sqrt(1+q*q*q*q));}return Math.sin(u);}
 drvSetup(d,ch){const P=this.dp;if(P[9]===d&&P[10]===ch)return;P[9]=d;P[10]=ch;P[0]=Math.min(1,20*d);P[3]=ch;const g=Math.pow(10,d*(ch===2?14:30)/20);P[1]=g;
  let s1=0,s2=0;for(let j=0;j<256;j++){const y=this.satS(g*Math.sin(TAU*j/256),ch);s1+=y;s2+=y*y;}
  const mn=s1/256,sd=Math.sqrt(Math.max(0,s2/256-mn*mn));P[2]=sd>1e-9?Math.min(4,0.7071067811865476/sd):4;}
 dr(x){const P=this.dp;return x+P[0]*(P[2]*this.satS(P[1]*x,P[3])-x);}
 bq(zo,ci,x){const Z=this.sx,y=BQC[ci]*x+Z[zo];Z[zo]=BQC[ci+1]*x-BQC[ci+3]*y+Z[zo+1];Z[zo+1]=BQC[ci+2]*x-BQC[ci+4]*y;return y;}
 // SN-5 for one sample: up (zero-stuffed, gain 2) through the two biquads at twice the rate, the saturator, Crunch's parallel fizz, down through the same two, keeping the second of each pair
 drv(v,u){const Z=this.sx,o=v*SXS,P=this.dp,cu=P[8];let out=0;
  for(let k=0;k<2;k++){let x=k===0?2*u:0;x=this.bq(o+6,0,x);x=this.bq(o+8,5,x);
   const y=x+P[0]*(P[2]*this.satS(P[1]*x,P[3])-x);
   const p=Math.tanh(20*y);Z[o+14]+=P[4]*(p-Z[o+14]);let h=1.5*(p-Z[o+14]);h=h<-0.55?-0.55:(h>0.8?0.8:h);Z[o+15]+=P[5]*(h-Z[o+15]);
   const ay=Math.abs(y);Z[o+16]+=(ay>Z[o+16]?P[6]:P[7])*(ay-Z[o+16]);
   let z=(y+1.4*cu*Z[o+16]*Z[o+15])/(1+0.04*cu);z=this.bq(o+10,0,z);z=this.bq(o+12,5,z);if(k===1)out=z;}
  return out;}
 // the sub's shape (SN-2) at phase t, ideal (not band-limited): what SN-6's cycle mean is taken over; this.shp holds the block's shape settings
 shapeAt(t){const P=this.shp;switch(P[0]|0){case 0:return Math.sin(TAU*t);case 1:return t<0.25?4*t:(t<0.75?2-4*t:4*t-4);case 2:return t<0.5?1:-1;case 3:return 2*t-1;case 4:return t<P[1]?1:-1;
   case 5:{const x=TAU*t;return (Math.sin(x)+P[3]*Math.sin(P[2]*x+P[4])+P[6]*Math.sin(P[5]*x+P[7]))*P[8];}default:return Math.tanh(P[9]*Math.sin(TAU*t))*P[8];}}
 // SN-6: M = the mean over a steady cycle of Dr(a y_j); y_j is the shape through the tone's one-pole in closed form (default order, fc > 0) or the shape itself
 subM(v,f,fc,a){const N=256,C=this.cyc,sg=this.cSig,so=v*12,P=this.shp,w0=v*N;let same=sg[so]===f&&sg[so+1]===fc;sg[so]=f;sg[so+1]=fc;
  for(let i=0;i<10;i++){if(sg[so+2+i]!==P[i])same=false;sg[so+2+i]=P[i];}
  if(!same){for(let j=0;j<N;j++)C[w0+j]=this.shapeAt(j/N);
   if(fc>0){const p=Math.exp(-TAU*fc/f/N);let acc=0;for(let j=0;j<N;j++)acc=p*acc+C[w0+j];const pN=Math.pow(p,N);let y=pN<1-1e-12?(1-p)*acc/(1-pN):acc/N;
    for(let j=0;j<N;j++){const x=C[w0+j];C[w0+j]=y;y=p*y+(1-p)*x;}}}
  let sum=0;for(let j=0;j<N;j++)sum+=this.dr(a*C[w0+j]);return sum/N;}
 // the sub and noise of voice v, mixed into sL/sR at OS x the host rate, envelope and velocity applied (sA says whether it ran)
 renderSrc(v,n,OS,vel,e2b,eb){const S=this.SPS,gs=S[0],gn=S[13];this.sA=0;if(!(gs>0||gn>0)){this.nRun[v]=0;return;}
  const N=n*OS,b=OS-1,fsO=sampleRate*OS,f0=440*Math.pow(2,(this.vNote[v]-69)/12);this.sA=1;this.sL.fill(0,0,N);this.sR.fill(0,0,N);
  // the noise runs while it is on, and silent while the sub's Erode reads it (SN-4)
  if(gn>0||(gs>0&&S[29]>0)){if(!this.nRun[v])this.nZero(v);this.nRun[v]=1;this.noiseRun(v,N,fsO,f0);}else this.nRun[v]=0;
  if(gs>0)this.subRender(v,N,b,fsO,f0,vel,S[12]===1?e2b:eb,gs);
  if(gn>0)this.noiseMix(v,N,b,vel,S[22]===1?e2b:eb,gn);}
 subRender(v,N,b,fsO,f0,vel,e,gs){const S=this.SPS,sL=this.sL,sR=this.sR,wave=S[1]|0,sr=sampleRate,Z=this.sx,o=v*SXS,P=this.shp;
  let f=(S[28]===1?65.41:f0)*Math.pow(2,S[2]-3+(S[24]-12)/12+S[25]/12+S[26]/1200);if(f>0.45*sr)f=0.45*sr;const dt=f/fsO,w=Math.min(0.95,Math.max(0.05,S[3]));
  const ang=(S[11]+1)*Math.PI/4,cLn=Math.cos(ang)*gs,cRn=Math.sin(ang)*gs,cL=cLn*vel,cR=cRn*vel;let ph=this.sPh[v];
  let hA=0,hB=0,aA=0,aB=0,pA=0,pB=0,nrm=1,k=1;
  if(wave===5){hA=(S[5]|0)+2;hB=(S[8]|0)+2;pA=S[7];pB=S[10];   // SN-2: each extra harmonic fades out toward 0.48 of the host rate
    aA=S[6]*Math.min(1,Math.max(0,(0.48-hA*f/sr)/0.08));aB=S[9]*Math.min(1,Math.max(0,(0.48-hB*f/sr)/0.08));
    const c=this.bkc,q=v*7;if(c[q]!==f||c[q+1]!==hA||c[q+2]!==aA||c[q+3]!==pA||c[q+4]!==hB||c[q+5]!==aB||c[q+6]!==pB){
      c[q]=f;c[q+1]=hA;c[q+2]=aA;c[q+3]=pA;c[q+4]=hB;c[q+5]=aB;c[q+6]=pB;let pk=0;
      for(let j=0;j<512;j++){const x=TAU*j/512,y=Math.abs(Math.sin(x)+aA*Math.sin(hA*x+pA)+aB*Math.sin(hB*x+pB));if(y>pk)pk=y;}
      this.bkP[v]=pk>1e-9?pk:1;}
    nrm=1/this.bkP[v];}
  else if(wave===6){const ks=0.2+119.8*(1-S[4])*(1-S[4]),c=this.skc,q=v*2;
    if(c[q]!==f||c[q+1]!==ks){c[q]=f;c[q+1]=ks;this.skK[v]=smoothKmax(f,ks,sr);}k=this.skK[v];nrm=1/Math.tanh(k);}
  const dcv=wave===4?2*w-1:0;   // a pulse's mean, taken out (SN-6): in the shape when the drive is off, by M when it is on
  // the tone (SN-3), the drive stage (SN-5, SN-6) and Erode (SN-14); the tone's top of range is a bypass (see the header)
  const toneHz=S[33],toneOn=toneHz<19999.5,gT=Math.tan(Math.PI*Math.min(toneHz,0.45*sr)/fsO),aT=gT/(1+gT);
  const order=S[23]|0,dd=S[30],cc=S[31],tgt=(dd>0||cc>0)?1:0,ea=S[29],er=ea>0,nbL=this.nbL;
  const stage=tgt>0||Z[o+3]>0;let M=0,Mp=0;
  if(stage){P[0]=wave;P[1]=w;P[2]=hA;P[3]=aA;P[4]=pA;P[5]=hB;P[6]=aB;P[7]=pB;P[8]=nrm;P[9]=k;
    this.drvSetup(dd,S[32]|0);const D=this.dp,f2=2*fsO;D[4]=1-Math.exp(-TAU*700/f2);D[5]=1-Math.exp(-TAU*10000/f2);D[6]=1-Math.exp(-1/(0.001*f2));D[7]=1-Math.exp(-1/(0.05*f2));D[8]=cc;
    M=this.subM(v,f,order===0&&toneOn?Math.min(toneHz,0.45*sr):0,order===0?e[0]*vel:1);Mp=(Z[o+3]>0&&Z[o+4]===Z[o+4])?Z[o+4]:M;}
  else{Z.fill(0,o+6,o+17);Z[o+1]=0;Z[o+2]=0;}
  let wv=Z[o+3],dcX=Z[o+1],dcY=Z[o+2],tS=Z[o],tp=Z[o+5];const wstep=1/(0.005*fsO),R=Math.exp(-TAU*2/fsO),ivN=1/N;
  for(let s=0;s<N;s++){let t=ph,dtu=dt;
   if(er){let te=t-f*ea*0.004*(nbL[s]*0.4330127018922193);te-=Math.floor(te);let d2=te-tp;if(d2>0.5)d2-=1;else if(d2<-0.5)d2+=1;d2=Math.abs(d2);dtu=d2<1e-9?1e-9:(d2>0.5?0.5:d2);tp=te;t=te;}
   let y;
   switch(wave){
    case 0:y=Math.sin(TAU*t);break;
    case 1:y=t<0.25?4*t:(t<0.75?2-4*t:4*t-4);break;
    case 2:case 4:{const ww=wave===2?0.5:w;let u=t-ww;if(u<0)u+=1;y=(t<ww?1:-1)+blepR(t,dtu)-blepR(u,dtu);break;}
    case 3:y=2*t-1-blepR(t,dtu);break;
    case 5:{const x=TAU*t;y=(Math.sin(x)+aA*Math.sin(hA*x+pA)+aB*Math.sin(hB*x+pB))*nrm;break;}
    default:y=Math.tanh(k*Math.sin(TAU*t))*nrm;}
   ph+=dt;if(ph>=1)ph-=1;const ev=e[s>>b];
   if(!stage){let yy=y-dcv;if(toneOn){const vv=(yy-tS)*aT,ty=vv+tS;tS=ty+vv;yy=ty;}const g=ev*yy;sL[s]+=g*cL;sR[s]+=g*cR;}
   else{
    if(wv<tgt){wv+=wstep;if(wv>tgt)wv=tgt;}else if(wv>tgt){wv-=wstep;if(wv<tgt)wv=tgt;}
    const evv=ev*vel,Mc=Mp+(M-Mp)*(s+1)*ivN;let out;
    if(order===0){let xt=y;if(toneOn){const vv=(y-tS)*aT;xt=vv+tS;tS=xt+vv;}
     const u=xt*evv,dry=(xt-dcv)*evv;let wet=dry;
     if(wv>0){const x=this.drv(v,u)-Mc;wet=x-dcX+R*dcY;dcX=x;dcY=wet;}
     out=dry+wv*(wet-dry);}
    else{const dry=y-dcv;let mv=dry;
     if(wv>0){const x=this.drv(v,y)-Mc,wet=x-dcX+R*dcY;dcX=x;dcY=wet;mv=dry+wv*(wet-dry);}
     if(toneOn){const vv=(mv-tS)*aT,ty=vv+tS;tS=ty+vv;mv=ty;}out=mv*evv;}
    sL[s]+=out*cLn;sR[s]+=out*cRn;}}
  Z[o]=tS;Z[o+3]=stage?wv:0;Z[o+4]=stage?M:NaN;Z[o+5]=er?tp:ph;if(stage){Z[o+1]=dcX;Z[o+2]=dcY;}
  this.sPh[v]=ph;}
 // the noise of voice v, per sample up to the filter (SN-4 .. SN-12) into nbL / nbR (before level, pan and envelope: Erode reads nbL)
 noiseRun(v,N,fsO,f0){const S=this.SPS,Z=this.nz,o=v*NZS,type=S[14]|0,col=S[19],nbL=this.nbL,nbR=this.nbR;
  const sp=Math.min(1,Math.max(0,S[44])),spOn=sp>0,cs=1-sp,cr=Math.sqrt(Math.max(0,1-cs*cs));
  const resOn=S[34]===1,whiOn=S[36]===1,windOn=S[38]===1,filt=S[40]|0,r=Math.pow(2,S[20]/12),al=1-Math.exp(-1/(0.3*fsO));
  const bp=Math.exp(-TAU*20/fsO),bkg=Math.sqrt((1+bp)/(1-bp));   // brown's gain that holds white's variance
  let ph=this.nPh[v],holdL=this.nHold[2*v],holdR=this.nHold[2*v+1],lph=this.nLfPh[v],pop=this.nPop[v],reg=this.nReg[v],regR=this.nRegR[v];
  const dens=S[15]/fsO,decay=Math.exp(-1/(0.0015*fsO)),rinc=Math.min(1,S[16]/fsO);
  const idx=S[17]|0,lb=LFB[idx],lt=LFT[idx],mask=(1<<lb)-1;
  if(idx!==this.nLen[v]){this.nLen[v]=idx;reg&=mask;if(reg===0)reg=1;regR&=mask;if(regR===0)regR=1;}   // a length change masks the running register
  const fn=S[18]===1?130.8128:f0,linc=Math.min(1,fn*Math.pow(2,S[20]/12)*Math.min(mask,64)/fsO);
  // a spread that rises from 0 starts the right chain as a copy of the left's (SN-12)
  if(spOn&&!this.nSp[v]){this.nSp[v]=1;this.nC.copyWithin(v*8+4,v*8,v*8+4);for(let i=0;i<6;i++)Z[o+20+i]=Z[o+14+i];Z[o+28]=Z[o+26];Z[o+29]=Z[o+27];Z[o+32]=Z[o+30];Z[o+33]=Z[o+31];Z[o+35]=Z[o+34];
   const lo=v*2*RL;this.nLine.copyWithin(lo+RL,lo,lo+RL);this.nWp[2*v+1]=this.nWp[2*v];holdR=holdL;}
  else if(!spOn)this.nSp[v]=0;
  // a stage switched on starts clear and level-matched at 1/3 (a fresh start's state)
  if(resOn&&!Z[o+44]){this.nLine.fill(0,v*2*RL,(v*2+2)*RL);this.nWp[2*v]=0;this.nWp[2*v+1]=0;Z[o+34]=0;Z[o+35]=0;Z[o+8]=1/3;Z[o+9]=1/3;}
  if(whiOn&&!Z[o+45]){for(let i=14;i<26;i++)Z[o+i]=0;Z[o+10]=1/3;Z[o+11]=1/3;}
  if(windOn&&!Z[o+46]){for(let i=26;i<30;i++)Z[o+i]=0;Z[o+12]=1/3;Z[o+13]=1/3;Z[o+38]=0;}
  Z[o+44]=resOn?1:0;Z[o+45]=whiOn?1:0;Z[o+46]=windOn?1:0;
  // the stages' block settings
  const fr=Math.min(Math.max(f0*r,20),fsO/2.5),Dd=fsO/fr-0.5,Di=Math.floor(Dd),Df=Dd-Di,beta=S[35],ing=Math.pow(1-beta*beta,0.25);
  if(whiOn)this.whCoef(S[37],fsO);
  const Dw=0.4+1.4*S[39],uinc=0.1*Math.pow(20,S[39])/fsO;let wa1=0,wa2=0,wa3=0,wg=0,cnt=0;
  let fa1=0,fa2=0,fa3=0,fk=0;
  if(filt>0){const fc=Math.min(Math.max(S[41]*Math.pow(f0*r/261.6256,S[43]),20),0.45*fsO),g=Math.tan(Math.PI*fc/fsO);fk=2-2*S[42];fa1=1/(1+g*(g+fk));fa2=g*fa1;fa3=g*fa2;}
  for(let s=0;s<N;s++){
   const wr2=2*this.nUx(this.nS2,v)-1;   // the right stream advances every sample (SN-8)
   let yl=0,yr=0;
   if(type===0){const wl=2*this.nU(v)-1;yl=this.nCol(v,0,wl,col,bp,bkg);if(spOn)yr=this.nCol(v,1,cs*wl+cr*wr2,col,bp,bkg);}
   else if(type===1){if(this.nU(v)<dens)pop=0.4+0.6*this.nU(v);else pop*=decay;const wl=2*this.nU(v)-1;yl=this.nCol(v,0,wl*pop*2.5,col,bp,bkg);if(spOn)yr=this.nCol(v,1,(cs*wl+cr*wr2)*pop*2.5,col,bp,bkg);}
   else if(type===2){const wl=2*this.nU(v)-1,c=this.nCol(v,0,wl,col,bp,bkg);let c2=0;if(spOn)c2=this.nCol(v,1,cs*wl+cr*wr2,col,bp,bkg);ph+=rinc;if(ph>=1){ph-=1;holdL=c;holdR=c2;}yl=holdL;yr=holdR;}
   else{lph+=linc;if(lph>=1){lph-=1;reg=((reg<<1)|(((reg>>(lb-1))^(reg>>(lt-1)))&1))&mask;regR=((regR<<1)|(((regR>>(lb-1))^(regR>>(lt-1)))&1))&mask;}
    const wl=(reg&1)?LFA:-LFA;yl=this.nCol(v,0,wl,col,bp,bkg);if(spOn)yr=this.nCol(v,1,cs*wl+cr*((regR&1)?LFA:-LFA),col,bp,bkg);}
   if(resOn){const a=this.comb(v,0,yl,Di,Df,beta,ing),b2=spOn?this.comb(v,1,yr,Di,Df,beta,ing):0,g=this.nLM(o+8,yl,a,al);yl=a*g;yr=b2*g;}
   if(whiOn){const a=this.whis(o+14,yl),b2=spOn?this.whis(o+20,yr):0,g=this.nLM(o+10,yl,a,al);yl=a*g;yr=b2*g;}
   if(windOn){let u=Z[o+38]+uinc;if(u>=1){u-=1;Z[o+36]=Z[o+37];Z[o+37]=2*this.nUx(this.nSw,v)-1;}Z[o+38]=u;
    if(--cnt<=0){cnt=16;const sm=u*u*(3-2*u),wv2=Z[o+36]+(Z[o+37]-Z[o+36])*sm,fc=Math.min(Math.max(800*Math.pow(2,Dw*wv2),60),0.45*fsO),g=Math.tan(Math.PI*fc/fsO);
     wa1=1/(1+g*(g+0.25));wa2=g*wa1;wa3=g*wa2;wg=Math.min(30,Math.pow(Math.PI*0.25*fc/fsO,-0.5))*0.25;}
    let i1=Z[o+26],i2=Z[o+27],v3=yl-i2,v1=wa1*i1+wa2*v3,v2=i2+wa2*i1+wa3*v3;Z[o+26]=2*v1-i1;Z[o+27]=2*v2-i2;const a=wg*v1;let b2=0;
    if(spOn){i1=Z[o+28];i2=Z[o+29];v3=yr-i2;v1=wa1*i1+wa2*v3;v2=i2+wa2*i1+wa3*v3;Z[o+28]=2*v1-i1;Z[o+29]=2*v2-i2;b2=wg*v1;}
    const g=this.nLM(o+12,yl,a,al);yl=a*g;yr=b2*g;}
   if(filt>0){let i1=Z[o+30],i2=Z[o+31],v3=yl-i2,v1=fa1*i1+fa2*v3,v2=i2+fa2*i1+fa3*v3;Z[o+30]=2*v1-i1;Z[o+31]=2*v2-i2;yl=filt===1?v2:(filt===2?fk*v1:yl-fk*v1-v2);
    if(spOn){i1=Z[o+32];i2=Z[o+33];v3=yr-i2;v1=fa1*i1+fa2*v3;v2=i2+fa2*i1+fa3*v3;Z[o+32]=2*v1-i1;Z[o+33]=2*v2-i2;yr=filt===1?v2:(filt===2?fk*v1:yr-fk*v1-v2);}}
   nbL[s]=yl;nbR[s]=spOn?yr:yl;}
  this.nPh[v]=ph;this.nHold[2*v]=holdL;this.nHold[2*v+1]=holdR;this.nLfPh[v]=lph;this.nPop[v]=pop;this.nReg[v]=reg;this.nRegR[v]=regR;}
 // the noise's level, pan (C.8), spread's level (SN-12) and its envelope
 noiseMix(v,N,b,vel,e,gn){const S=this.SPS,sL=this.sL,sR=this.sR,nbL=this.nbL,nbR=this.nbR,sp=Math.min(1,Math.max(0,S[44])),sc=Math.sqrt(2/(2-sp));
  const ang=(S[21]+1)*Math.PI/4,cL=Math.cos(ang)*gn*vel*sc,cR=Math.sin(ang)*gn*vel*sc;
  for(let s=0;s<N;s++){const ev=e[s>>b];sL[s]+=ev*nbL[s]*cL;sR[s]+=ev*nbR[s]*cR;}}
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
