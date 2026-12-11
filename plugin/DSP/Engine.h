#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <tuple>
#include <type_traits>
#if defined(__SSE__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 1)
#include <xmmintrin.h>
#define MB4_HAS_MXCSR 1
#endif
#if !defined(MB4_FORCE_SCALAR_DETECTORS) && (defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2))
#include <emmintrin.h>
#define MB4_DETECTOR_SSE2 1
#if !defined(MB4_DISABLE_AVX) && (defined(__GNUC__) || defined(__clang__) || defined(_MSC_VER))
#include <immintrin.h>
#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#define MB4_AVX_FUNCTION __declspec(noinline)
#define MB4_AVX_INLINE __forceinline
#else
#define MB4_AVX_FUNCTION __attribute__((target("avx,no-fma"),noinline))
#define MB4_AVX_INLINE __attribute__((target("avx,no-fma"),always_inline)) inline
#endif
#define MB4_DETECTOR_AVX 1
#endif
#elif !defined(MB4_FORCE_SCALAR_DETECTORS) && (defined(__aarch64__) || defined(__arm64__)) && defined(__ARM_NEON)
#include <arm_neon.h>
#define MB4_DETECTOR_NEON 1
#endif
namespace mb4 {
// Flush only floating-point results below the normal range while processing a
// block. Restore the host thread's incoming FTZ setting at the end of the block.
// Other MXCSR control and status bits are preserved. Non-x86 targets are unchanged.
class ScopedFlushToZero {
#if defined(MB4_HAS_MXCSR)
  static constexpr unsigned ftz=0x8000u;
  bool changed;
#endif
public:
  ScopedFlushToZero() noexcept
#if defined(MB4_HAS_MXCSR)
    : changed((_mm_getcsr()&ftz)==0)
#endif
  {
#if defined(MB4_HAS_MXCSR)
    if(changed)_mm_setcsr(_mm_getcsr()|ftz);
#endif
  }
  ~ScopedFlushToZero() noexcept {
#if defined(MB4_HAS_MXCSR)
    if(changed)_mm_setcsr(_mm_getcsr()&~ftz);
#endif
  }
  ScopedFlushToZero(const ScopedFlushToZero&)=delete;
  ScopedFlushToZero& operator=(const ScopedFlushToZero&)=delete;
};
#if defined(MB4_DETECTOR_AVX)
inline bool detectorAVXAvailable(){
#if defined(_MSC_VER) && !defined(__clang__)
  int cpu[4]{};__cpuid(cpu,0);if(cpu[0]<1)return false;__cpuid(cpu,1);
  // Both CPU AVX and OS saving of the YMM register state are required.
  return (cpu[2]&(1<<28))&&(cpu[2]&(1<<27))&&((_xgetbv(0)&6)==6);
#else
  return __builtin_cpu_supports("avx");
#endif
}
#endif
constexpr double maxFocusDepth=120., maxRange=120., minThreshold=-120.;
constexpr double defaultFocusThreshold=-48., defaultFocusRatio=8.;
constexpr double pi=3.14159265358979323846;
inline double amp(double db){return db==0.?1.:std::pow(10.,db/20.);}
inline double db(double a){return a==1.?0.:20.*std::log10(std::max(a,1e-12));}
inline double pole(double ms,double sr){return std::exp(-1./(0.001*ms*sr));}
inline double curve(double level,double threshold,double ratio,double knee,double range){
  const double x=level-threshold, slope=1./ratio-1.;
  double g=0.; if(knee>0. && std::abs(x)<knee*.5) g=slope*(x+knee*.5)*(x+knee*.5)/(2.*knee);
  else if(x>0.) g=slope*x;
  return std::max(-range,g);
}
// Append-only saved response IDs.
enum DynamicsResponse { StandardResponse, OpticalResponse, MuResponse, FetResponse, VcaResponse, TapeResponse, ParallelResponse, UpwardResponse };
// Smoothly increasing effective ratio above the knee. At low excess the
// compressor approaches a gentle 1.5:1 law; at high excess it approaches the
// chosen ratio. Integrate the slope to keep the transfer monotonic.
inline double muCurve(double level,double threshold,double ratio,double knee,double range){
  const double x=level-threshold;
  const double d=knee>0.&&x<knee*.5?std::max(0.,x+knee*.5)*std::max(0.,x+knee*.5)/(2.*knee):std::max(0.,x);
  const double slope=1.-1./std::max(1.,ratio), gentle=std::min(slope,1./3.);
  constexpr double transition=12.;
  const double cut=gentle*d+(slope-gentle)*(d-transition*(-std::expm1(-d/transition)));
  return -std::min(std::max(0.,range),std::max(0.,cut));
}
// Partial feedback gain computer. The detector sees the preceding gain cell,
// not makeup, the wet blend, or output trim. Its law is transformed so the
// public threshold/ratio/knee still describe the steady-state INPUT curve.
// Invert z = x - feedback * attenuation(x) analytically; the hard range
// limit is applied last. Partial feedback bounds loop gain at high ratios.
inline double fetFeedbackTarget(double level,double current,double threshold,double ratio,double knee,double range){
  constexpr double feedback=.42;
  const double slope=1.-1./std::max(1.,ratio);
  const double z=level-threshold+feedback*std::min(0.,current);
  const double k=std::max(0.,knee),limit=std::max(0.,range);
  if(slope<=0.||limit<=0.||z<=-k*.5)return 0.;
  double cut;
  if(k>0.&&z<k*.5*(1.-feedback*slope)){
    const double v=z+k*.5;
    const double a=feedback*slope/(2.*k);
    const double t=2.*v/(1.+std::sqrt(std::max(0.,1.-4.*a*v)));
    cut=slope*t*t/(2.*k);
  }else cut=slope*z/(1.-feedback*slope);
  return -std::clamp(cut,0.,limit);
}
// A fast charge/discharge path and a slower bias-memory component. Memory
// follows the actual control voltage, so a long held note recovers differently
// from a single peak at equal GR. Coefficients are prepared outside tick().
struct FetEnvelope {
  double memory=0.,fast=0.,slow=0.,charge=0.,discharge=0.;
  void prepare(double releaseMs,double rate){
    fast=pole(std::max(1.,releaseMs*.65),rate);
    slow=pole(std::max(1.,releaseMs*2.2),rate);
    charge=pole(90.,rate);discharge=pole(280.,rate);
  }
  double step(double target,double current,double attack){
    const double drive=std::clamp(-current/9.,0.,1.);
    const double m=drive>memory?charge:discharge;
    memory=drive+m*(memory-drive);
    const double coefficient=target<current?attack:fast+(slow-fast)*memory;
    return target+coefficient*(current-target);
  }
};
// Feed-forward VCA bus control: two parallel release paths represent the
// immediate rectifier discharge and the slower programme reservoir. Both
// share the public attack time and converge to the same static gain law.
// Weight the reservoir by sustained gain demand, not by the intensity preset.
// No delay, sample lookahead, feedback, allocation or per-sample pole math.
struct VcaEnvelope {
  double fast=0.,slow=0.,memory=0.,fastPole=0.,slowPole=0.,charge=0.,discharge=0.;
  bool active=false;
  void prepare(double releaseMs,double rate){
    fastPole=pole(std::max(1.,releaseMs*.55),rate);
    slowPole=pole(std::max(1.,releaseMs*2.8),rate);
    charge=pole(180.,rate);discharge=pole(480.,rate);
  }
  void clear(){active=false;memory=0.;}
  double step(double target,double current,double attack){
    if(!active){fast=slow=current;memory=0.;active=true;}
    const double demand=std::clamp(-target/4.,0.,1.);
    const double coefficient=demand>memory?charge:discharge;
    memory=demand+coefficient*(memory-demand);
    fast=target+(target<fast?attack:fastPole)*(fast-target);
    slow=target+(target<slow?attack:slowPole)*(slow-target);
    const double tail=.08+.52*memory;
    return fast+(slow-fast)*tail;
  }
};
// Photoconductive gain-cell approximation: illumination changes conductance,
// not dB directly. Two populations of charge carriers have different dark
// recovery times; the slow population accumulates with illumination dose.
// The reversible conductance law preserves the public static gain curve.
// This is an envelope model, not a measured T4 photocell circuit simulation.
struct OpticalEnvelope {
  double fast=0.,slow=0.,memory=0.,fastPole=0.,slowShort=0.,slowLong=0.;
  double charge=0.,discharge=0.,weakAttack=0.,strongAttack=0.;bool active=false;
  static double conductance(double reduction){const double d=std::clamp(-reduction,0.,maxRange);return d/(12.+d);}
  static double reduction(double g){return -12.*g/std::max(1e-9,1.-g);}
  void prepare(double attackMs,double releaseMs,double rate){
    fastPole=pole(std::clamp(releaseMs*.18,30.,100.),rate);
    slowShort=pole(std::max(180.,releaseMs*1.8),rate);
    slowLong=pole(std::max(1800.,releaseMs*15.),rate);
    charge=pole(500.,rate);discharge=pole(4500.,rate);
    weakAttack=pole(std::max(.05,attackMs*1.65),rate);
    strongAttack=pole(std::max(.05,attackMs*.43),rate);
  }
  void clear(){active=false;memory=0.;}
  double step(double target,double current){
    if(!active){fast=slow=conductance(current);memory=0.;active=true;}
    const double light=conductance(target);
    // Bright illumination produces a faster response and more trapped charge.
    const double dose=std::clamp(light*2.,0.,1.);
    const double m=dose>memory?charge:discharge;
    memory=dose+m*(memory-dose);
    const double attack=weakAttack+(strongAttack-weakAttack)*dose;
    fast=light+(light>fast?attack:fastPole)*(fast-light);
    slow=light+(light>slow?attack:slowShort+(slowLong-slowShort)*memory)*(slow-light);
    // Long holds shift more weight to the slow carrier population. On a dark
    // interval this weight only decreases, ensuring monotone recovery.
    const double tail=.40+.16*memory;
    return reduction(fast)*(1.-tail)+reduction(slow)*tail;
  }
};
// Variable-mu gain cell: control bias maps nonlinearly into attenuation.
// The existing progressive static curve is retained, but the control voltage
// has depth- and dose-dependent RC recovery. Unlike the optical model this
// is one continuous bias state (no trapped-carrier/parallel gain paths).
struct MuEnvelope {
  double bias=0.,memory=0.,fast=0.,slow=0.,charge=0.,discharge=0.,gentleAttack=0.,deepAttack=0.;
  bool active=false;
  static double voltage(double gr){return std::sqrt(1.+std::clamp(-gr,0.,maxRange)/6.)-1.;}
  static double reduction(double v){return -6.*v*(2.+v);}
  void prepare(double attackMs,double releaseMs,double rate){
    fast=pole(std::max(1.,releaseMs*.48),rate);
    slow=pole(std::max(1.,releaseMs*2.5),rate);
    gentleAttack=pole(std::max(.05,attackMs*1.30),rate);
    deepAttack=pole(std::max(.05,attackMs*.72),rate);
    charge=pole(220.,rate);discharge=pole(650.,rate);
  }
  void clear(){active=false;memory=0.;}
  double step(double target,double current){
    if(!active){bias=voltage(current);memory=0.;active=true;}
    const double desired=voltage(target);
    const double dose=std::clamp(-target/12.,0.,1.);
    const double c=dose>memory?charge:discharge;
    memory=dose+c*(memory-dose);
    const double held=std::clamp(-reduction(bias)/12.,0.,1.);
    const double tail=std::clamp(.15*held+.85*memory,0.,1.);
    const double pole=desired>bias?gentleAttack+(deepAttack-gentleAttack)*dose:fast+(slow-fast)*tail;
    bias=desired+pole*(bias-desired);
    return reduction(bias);
  }
};
// Tape-inspired control: a fast level-dependent flux loading path and a
// slowly accumulating programme reservoir. Smooth linear gain rather than
// dB; preserve the public static curve and keep the color stage optional.
struct TapeEnvelope {
  double gain=1.,memory=0.,attackSoft=0.,attackHot=0.,fast=0.,slow=0.,charge=0.,discharge=0.;
  bool active=false;
  void prepare(double attackMs,double releaseMs,double rate){
    attackSoft=pole(std::max(.05,attackMs*1.2),rate);
    attackHot=pole(std::max(.05,attackMs*.35),rate);
    fast=pole(std::max(1.,releaseMs*.52),rate);
    slow=pole(std::max(1.,releaseMs*2.35),rate);
    charge=pole(160.,rate);discharge=pole(520.,rate);
  }
  void clear(){active=false;memory=0.;}
  double step(double target,double current){
    if(!active){gain=amp(current);memory=0.;active=true;}
    const double desired=amp(target),dose=std::clamp((1.-desired)*1.7,0.,1.);
    const double m=dose>memory?charge:discharge;memory=dose+m*(memory-dose);
    const double c=desired<gain?attackSoft+(attackHot-attackSoft)*dose:fast+(slow-fast)*memory;
    gain=desired+c*(gain-desired);
    return db(gain);
  }
};
struct Coeff { double b0=1,b1=0,b2=0,a1=0,a2=0; };
struct Biquad { double z1=0,z2=0; double tick(double x,const Coeff& c){
  double y=c.b0*x+z1; z1=c.b1*x-c.a1*y+z2; z2=c.b2*x-c.a2*y;
  if(std::abs(z1)<1e-25) z1=0;
  if(std::abs(z2)<1e-25) z2=0;
  return y;
}};
struct LR {
  Coeff lo,hi,ap;
  void set(double f,double sr){const double k=std::tan(pi*f/sr), q=std::sqrt(2.), n=1./(1.+q*k+k*k);
    const double a1=2.*(k*k-1.)*n,a2=(1.-q*k+k*k)*n;
    lo={k*k*n,2.*k*k*n,k*k*n,a1,a2}; hi={n,-2.*n,n,a1,a2}; ap={a2,a1,1.,a1,a2};
  }
};
struct Split { Biquad l1,l2,h1,h2; std::array<double,2> tick(double x,const LR& c){return {l2.tick(l1.tick(x,c.lo),c.lo),h2.tick(h1.tick(x,c.hi),c.hi)};} };
using Quad=std::array<double,4>;
inline std::array<int,3> boundaryIndices(int n){return n==2?std::array<int,3>{1,-1,-1}:n==3?std::array<int,3>{0,2,-1}:n==4?std::array<int,3>{0,1,2}:std::array<int,3>{-1,-1,-1};}
inline int bandAt(double hz,const std::array<double,3>& cross,int n){int b=0;for(int i:boundaryIndices(n))if(i>=0&&hz>=cross[i])++b;return b;}
inline std::array<double,3> safeCross(std::array<double,3> x){x[0]=std::clamp(x[0],40.,300.);x[1]=std::clamp(x[1],330.,2000.);x[2]=std::clamp(x[2],2200.,16000.);return x;}

// Raw pre-gain crossover data; optional, only requested during learning.
struct AnalysisSample { Quad mainPower{},sidePower{},sidePeak{},focusPeak{}; double mainPeak=0,fullSidePeak=0; Quad narrowPeak{},mainBandPeak{}; bool narrowMeasured=false,mainPeakMeasured=false; Quad mainLinkedPower{}; bool linkedPowerMeasured=false; Quad narrowLower{}; };
struct Tree {
  Split mid,low,high; std::array<Biquad,4> phase;
  Quad tick(double x,const std::array<LR,3>& c,int count=4){
    if(count==1)return {x,0,0,0};
    if(count==2){auto m=mid.tick(x,c[1]);return {m[0],m[1],0,0};}
    if(count==3){auto l=low.tick(x,c[0]);auto h=high.tick(l[1],c[2]);return {phase[0].tick(l[0],c[2].ap),h[0],h[1],0};}
    auto m=mid.tick(x,c[1]); auto l=low.tick(m[0],c[0]); auto h=high.tick(m[1],c[2]);
    return {phase[0].tick(l[0],c[2].ap),phase[1].tick(l[1],c[2].ap),phase[2].tick(h[0],c[0].ap),phase[3].tick(h[1],c[0].ap)};
  }
};
// Sources deliberately stable: IDs form part of the saved preset contract.
enum Source { InternalBand, InternalFull, ExternalBand, ExternalFull };
// Frequency-focused sidechain cut: unity-normalized TPT bandpass.
// x + (g-1)*BP(x) is a bell with center gain g, unity at DC/Nyquist.
struct FocusFilter {
  double s1=0,s2=0;
  double tick(double x,double a1,double a2,double a3,double k){
    const double v3=x-s2,v1=a1*s1+a2*v3,v2=s2+a2*s1+a3*v3;
    s1=2*v1-s1;s2=2*v2-s2;
    if(std::abs(s1)<1e-25)s1=0;if(std::abs(s2)<1e-25)s2=0;
    return k*v1;
  }
};
inline double focusCenter(double hz,const std::array<double,3>& cross,int count,int b,double rate){
  const auto ids=boundaryIndices(count);
  const double top=std::min(20000.,rate*.45);
  const double lo=b==0?20.:std::min(top,cross[ids[b-1]]);
  const double hi=b==count-1?top:std::min(top,cross[ids[b]]);
  return std::clamp(hz,std::min(lo,hi),hi);
}
inline double focusResponse(double hz,double center,double q,double gainDb,double rate){
  const double r=std::tan(pi*std::clamp(hz,1.,rate*.499)/rate)/std::tan(pi*std::clamp(center,1.,rate*.45)/rate);
  const double u=std::clamp(q,.35,12.)*(r-1./r),g=amp(gainDb);
  return 10.*std::log10(std::max(1e-12,(u*u+g*g)/(1.+u*u)));
}
// Optional flat-bottom focus. A sixth-order Butterworth shelf prototype is
// transformed to a band-stop shelf, using prewarped frequencies. Its zeros
// have bandwidth Bz and poles Bp; Bz/Bp = g^(1/6), giving exactly g at center.
// The requested floor is approximately within 3 dB of the center cut at
// its edges. Q provides the minimum shoulder width; no lookahead/buffering.
constexpr double maxFocusWidth=2.; // octaves of near-bottom coverage
constexpr int flatOrder=6;
struct FlatSpec {double w=0,bp=0,bz=0;};
inline FlatSpec flatSpec(double center,double q,double width,double gain,double rate){
  const auto warp=[&](double f){return std::tan(pi*std::clamp(f,1.,rate*.475)/rate);};
  const double w=warp(center),factor=std::pow(std::clamp(gain,1e-6,1.),1./flatOrder);
  const double lo=warp(center*std::exp2(-width*.5)),hi=warp(center*std::exp2(width*.5));
  const double bz=std::hypot(hi-lo,factor*w/std::clamp(q,.35,12.));
  return {w,bz/factor,bz};
}
// Rounded mode: six identical, moderate-depth band-stop shelves. Each is
// second order; together they create a continuously rounded valley. Span
// specifies a minimum width at 80% of the requested dB depth, not a plateau.
inline FlatSpec roundedSpec(double center,double q,double width,double gain,double rate){
  const auto warp=[&](double f){return std::tan(pi*std::clamp(f,1.,rate*.475)/rate);};
  const double w=warp(center),r=std::pow(std::clamp(gain,1e-6,1.),1./flatOrder);
  const double lo=warp(center*std::exp2(-width*.5)),hi=warp(center*std::exp2(width*.5));
  const double u=std::max(std::abs(lo-w*w/lo),std::abs(hi-w*w/hi));
  const double t=std::pow(r,1.6);
  const double scale=r>.999999?2.:std::sqrt(std::max(0.,(1.-t)/std::max(1e-15,t-r*r)));
  const double bp=std::hypot(w/std::clamp(q,.35,12.),u*scale);
  return {w,bp,bp*r};
}
inline double shapedFocusResponse(double hz,double center,double q,double width,double gainDb,double rate,bool flat=false){
  if(width<=0)return focusResponse(hz,center,q,gainDb,rate);
  const auto a=flat?flatSpec(center,q,width,amp(gainDb),rate):roundedSpec(center,q,width,amp(gainDb),rate);
  const double f=std::tan(pi*std::clamp(hz,1.,rate*.499)/rate),u=std::abs(f-a.w*a.w/f);
  if(!flat){const double v=u/a.bp,r=a.bz/a.bp;return flatOrder*10.*std::log10((v*v+r*r)/(1.+v*v));}
  const double t=std::pow(u/a.bp,2*flatOrder),g=std::pow(a.bz/a.bp,flatOrder);
  return 10.*std::log10(std::max(1e-24,(t+g*g)/(1.+t)));
}
struct FlatFocus {
  std::array<Coeff,flatOrder> c{};std::array<std::array<Biquad,flatOrder>,2> states{};
  double hz=0,q=0,width=0,gain=-1;int countdown=0;bool isFlat=true;
  void update(double center,double quality,double span,double amplitude,double rate,bool flat=true){
    // At control rate, and only when parameters or envelope actually move.
    if(--countdown>0)return;countdown=32;
    if(std::abs(center-hz)<.002&&std::abs(quality-q)<.0001&&std::abs(span-width)<.0001&&std::abs(amplitude-gain)<1e-9&&isFlat==flat)return;
    hz=center;q=quality;width=span;gain=amplitude;isFlat=flat;
    const auto a=flat?flatSpec(hz,q,width,gain,rate):roundedSpec(hz,q,width,gain,rate);
    if(!flat){const double w2=a.w*a.w,n=1./(1.+w2+a.bp);
      const Coeff stage{(1.+w2+a.bz)*n,2.*(w2-1.)*n,(1.+w2-a.bz)*n,2.*(w2-1.)*n,(1.+w2-a.bp)*n};c.fill(stage);return;}
    using C=std::complex<double>;
    auto roots=[&](C p,double b){const C t=b*p;const C d=std::sqrt(t*t-4.*a.w*a.w);const C r=(t+d)*.5;const C s=(t-d)*.5;return std::array<C,2>{(1.+r)/(1.-r),(1.+s)/(1.-s)};};
    for(int i=0;i<flatOrder/2;++i){const C p=std::polar(1.,pi*(.5+(2.*i+1)/(2.*flatOrder)));const auto pp=roots(p,a.bp),zz=roots(p,a.bz);
      for(int j=0;j<2;++j){const double norm=std::norm(1.-pp[j])/std::max(1e-30,std::norm(1.-zz[j]));c[2*i+j]={norm,-2.*zz[j].real()*norm,std::norm(zz[j])*norm,-2.*pp[j].real(),std::norm(pp[j])};}}
  }
  double tick(int ch,double x){for(int i=0;i<flatOrder;++i)x=states[ch][i].tick(x,c[i]);return x;}
};
struct Band { double threshold=-18,ratio=1,attack=10,release=100,knee=6,makeup=0,range=24,mix=1; int source=InternalBand; bool rms=false,bypass=false,solo=false; bool spectral=false; double glue=0., autoMakeup=0., warmth=0., detail=0.; bool focus=false,focusFlat=false,manualFocus=false,fixedFocus=false; double focusHz=1000,focusQ=2,focusDepth=12,focusWidth=0,focusThreshold=defaultFocusThreshold,focusRatio=defaultFocusRatio; };
// Preserve the existing host parameter; use a gentle 0–4 dB glue budget.
inline double glueLimit(double x){x=std::clamp(x,0.,3.);return x<=2.?x:2.+2.*(x-2.);}
inline double glueBudget(const Band& b){return b.spectral&&b.source==InternalBand&&b.ratio>1.?std::min(glueLimit(b.glue),std::max(0.,b.range)*.5):0.;}
enum SaturationCharacter { OriginalColor, TubeColor, TapeColor, TransformerColor, SaturationCharacterCount };
inline constexpr const char* saturationCharacterNames[]={"Original","Tube-inspired","Tape-inspired","Transformer-inspired"};
struct Settings { std::array<double,3> cross{120,800,4000}; std::array<Band,4> band{}; double output=0, masterMix=1, glueLink=0., detectorHP=0., detectorLP=0.; int audition=-1,count=4, saturationCharacter=OriginalColor, saturationOversampling=0, peakProtection=0, dynamicsResponse=StandardResponse, peakAlgorithm=0, sideDynamicsResponse=StandardResponse; };
// Exact field comparison (never memcmp padding): repeated host block settings
// need not re-prepare poles or other coefficients. Every saved/active field is included.
inline bool sameBandSettings(const Band& a,const Band& b){return std::tie(a.threshold, a.ratio, a.attack, a.release, a.knee, a.makeup, a.range, a.mix, a.source, a.rms, a.bypass, a.solo, a.spectral, a.glue, a.autoMakeup, a.warmth, a.detail, a.focus, a.focusFlat, a.manualFocus, a.fixedFocus, a.focusHz, a.focusQ, a.focusDepth, a.focusWidth, a.focusThreshold, a.focusRatio)==std::tie(b.threshold, b.ratio, b.attack, b.release, b.knee, b.makeup, b.range, b.mix, b.source, b.rms, b.bypass, b.solo, b.spectral, b.glue, b.autoMakeup, b.warmth, b.detail, b.focus, b.focusFlat, b.manualFocus, b.fixedFocus, b.focusHz, b.focusQ, b.focusDepth, b.focusWidth, b.focusThreshold, b.focusRatio);}
inline bool sameEngineSettings(const Settings& a,const Settings& b){if(!(std::tie(a.cross, a.output, a.masterMix, a.glueLink, a.detectorHP, a.detectorLP, a.audition, a.count, a.saturationCharacter, a.saturationOversampling, a.peakProtection, a.dynamicsResponse, a.peakAlgorithm, a.sideDynamicsResponse)==std::tie(b.cross, b.output, b.masterMix, b.glueLink, b.detectorHP, b.detectorLP, b.audition, b.count, b.saturationCharacter, b.saturationOversampling, b.peakProtection, b.dynamicsResponse, b.peakAlgorithm, b.sideDynamicsResponse)))return false;for(int i=0;i<4;++i)if(!sameBandSettings(a.band[i],b.band[i]))return false;return true;}
// Internal compression uses a short recovery after isolated hits and a
// slower recovery after sustained gain reduction. All coefficients are
// prepared at block rate. The user's release remains the nominal time.
struct RecoveryTiming {
  double fast=0,slow=0,engage=0,forget=0;
  void prepare(double ms,double rate,int stride=1){
    const double r=rate/stride;
    fast=pole(std::max(1.,ms*.55),r);slow=pole(std::max(1.,ms*1.35),r);
    engage=pole(100.,r);forget=pole(180.,r);
  }
  double step(double target,double current,double attack,double& history)const{
    const double activity=std::clamp(-target,0.,1.);
    const double memory=activity>history?engage:forget;
    history=activity+memory*(history-activity);
    const double t=target<current?attack:fast+(slow-fast)*history;
    return target+t*(current-target);
  }
};
// External detector timing: the attack knob defines initial engagement.
// Sustained/repeated activity slightly softens further attack and lengthens
// release; isolated hits recover sooner. All poles are prepared off the
// sample loop, including the external spectral bank's 16-sample stride.
struct ExternalTiming {
  double attack=0.,softAttack=0.,fast=0.,slow=0.,engage=0.,forget=0.;
  int response=StandardResponse;
  void prepare(double attackMs,double releaseMs,double rate,int stride=1,int model=StandardResponse){
    response=model;
    const double r=rate/stride;
    attack=pole(std::max(.05,attackMs),r);
    softAttack=pole(std::max(.05,attackMs*1.25),r);
    fast=pole(std::max(1.,releaseMs*.65),r);
    slow=pole(std::max(1.,releaseMs*1.45),r);
    engage=pole(100.,r);forget=pole(220.,r);
    // External timing is a separate gain-control law. It follows the trigger,
    // never the attenuated main signal. Keep a bounded memory in order to
    // recover space between events; do not import multi-second optical tails.
    double a=1.,soft=1.25,shortRel=.65,longRel=1.45,on=100.,off=220.;
    switch(response){
      case FetResponse: a=.65;soft=.95;shortRel=.36;longRel=1.65;on=75.;off=190.;break;
      case VcaResponse: a=1.;soft=1.15;shortRel=.50;longRel=1.55;on=150.;off=260.;break;
      case OpticalResponse: a=1.10;soft=.65;shortRel=.66;longRel=2.55;on=190.;off=380.;break;
      case MuResponse: a=1.18;soft=.82;shortRel=.53;longRel=1.85;on=180.;off=320.;break;
      case TapeResponse: a=1.05;soft=.48;shortRel=.52;longRel=1.45;on=130.;off=250.;break;
      case ParallelResponse: a=1.42;soft=.85;shortRel=.45;longRel=1.30;on=90.;off=180.;break;
      default:return;
    }
    attack=pole(std::max(.05,attackMs*a),r);softAttack=pole(std::max(.05,attackMs*soft),r);
    fast=pole(std::max(1.,releaseMs*shortRel),r);slow=pole(std::max(1.,releaseMs*longRel),r);
    engage=pole(on,r);forget=pole(off,r);
  }
  double step(double target,double current,double& history)const{
    const bool named=response>=OpticalResponse&&response<=ParallelResponse;
    const double activity=std::clamp(-target/(named?6.:1.),0.,1.);
    const double memory=activity>history?engage:forget;
    history=std::clamp(activity+memory*(history-activity),0.,1.);
    if(named&&target==current)return current;
    const double attackDrive=(response==OpticalResponse||response==MuResponse||response==TapeResponse)?activity:history;
    const double t=target<current?attack+(softAttack-attack)*attackDrive:fast+(slow-fast)*history;
    // Preserve the learned static attenuation (including spectral weights),
    // but evolve the state in the relevant gain-cell domain.
    if(response==OpticalResponse){const double x=OpticalEnvelope::conductance(current),y=OpticalEnvelope::conductance(target);return OpticalEnvelope::reduction(y+t*(x-y));}
    if(response==MuResponse){const double x=MuEnvelope::voltage(current),y=MuEnvelope::voltage(target);return MuEnvelope::reduction(y+t*(x-y));}
    if(response==TapeResponse){const double x=amp(current),y=amp(target);return db(y+t*(x-y));}
    return target+t*(current-target);
  }
};
// Slow, stereo-linked energy compensation. Estimate only active audio; no
// sample lookahead, no per-hit makeup, no feedback from the compensation.
// Amount is a fraction of measured dB loss; cap protects headroom.
struct AutoMakeupState {
  double input=0.,processed=0.,sumIn=0.,sumOut=0.,gain=1.,target=1.;
  double average=0.,rise=0.,fall=0.,manualRise=0.,manualFall=0.,gainDb=0.,targetDb=0.,maxStep=0.,offStep=0.;
  double cachedManual=0.,cachedTrim=1.; int samples=0,window=1,activeWindows=0;
  void prepare(double rate){window=std::max(1,int(rate*.020));average=pole(650.,rate/window);rise=pole(250.,rate);fall=pole(65.,rate);manualRise=pole(450.,rate);manualFall=pole(650.,rate);maxStep=12./rate;offStep=36./rate;}
  void clearMeasurement(){input=processed=sumIn=sumOut=0.;samples=activeWindows=0;target=1.;targetDb=0.;}
  void resetGain(){gain=1.;gainDb=0.;}
  double tick(double dryL,double dryR,double wetL,double wetR,double manual,double amount,bool enabled,double maxDb=6.){
    if(!enabled){if(samples||activeWindows||target!=1.)clearMeasurement();gainDb=std::max(0.,gainDb-std::min(offStep,gainDb*(1.-fall)));if(gainDb<.0001)gainDb=0.;gain=amp(gainDb);return gain;}
    if(manual!=cachedManual){cachedManual=manual;cachedTrim=amp(-manual);}
    wetL*=cachedTrim;wetR*=cachedTrim;
    sumIn+=.5*(dryL*dryL+dryR*dryR);sumOut+=.5*(wetL*wetL+wetR*wetR);
    const double upper=std::clamp((amount-.75)*4.,0.,1.);
    if(++samples>=window){
      const double a=sumIn/samples,b=sumOut/samples;samples=0;sumIn=sumOut=0.;
      // Estimate average energy, not an inverse per-hit compressor.
      if(a>(upper>0.?3.162277660168379e-9:3.162277660168379e-7)&&std::isfinite(a)&&std::isfinite(b)){
        if(activeWindows<5){const double n=activeWindows+1.;input+=(a-input)/n;processed+=(b-processed)/n;}else{input=a+average*(input-a);processed=b+average*(processed-b);}
        activeWindows=std::min(activeWindows+1,1000);
        if(activeWindows>=5){targetDb=std::clamp(10.*std::log10(input/std::max(processed,1e-24)),0.,maxDb)*std::clamp(amount,0.,1.);target=amp(targetDb);}
      }
    }
    // Window boundaries change the target, never the gain itself. Limit
    // the speed in dB/sec, independently of sample rate or knob position.
    const double time=rise+upper*((targetDb>gainDb?manualRise:manualFall)-rise);
    gainDb+=std::clamp((targetDb-gainDb)*(1.-time),-maxStep,maxStep);
    if(targetDb==0.&&gainDb<1e-6)gainDb=0.;
    gain=amp(gainDb);return gain;
  }
};
// Driven, stereo-symmetric soft limiting on the wet band. The clean
// signal stays phase-aligned; the filtered branch contributes only distortion.
// Separate mild and driven stages keep learned settings gentle while giving
// the top of the manual knob a genuinely stronger character.
struct WarmthState {
  std::array<double,2> low1{},low2{},low3{},low4{},power{},wetPower{},shapePower{},drivePower{};
  double amount=0.,alpha=0.,envelope=0.,dcPole=0.,colorPole=0.;
  struct Color {std::array<double,2> mean{},inPower{},outPower{},remanence{};double blend=0.;};
  std::array<Color,7> colors{}; // private modes 4=mu, 5=tape, 6=FET transformer, 7=optical tube
  double tapeLag=0.;
  // A single stereo-shared crossfade per sample, not per channel.
  void selectCharacter(int mode){for(int k=0;k<int(colors.size());++k){auto& c=colors[k];const double target=mode==k+1?1.:0.;if(target==0.&&c.blend==0.)continue;c.blend=target+colorPole*(c.blend-target);if(target==0.&&c.blend<1.e-7)c={};}}
  double alternate(int k,int ch,double t,double norm,double safety){
    auto& c=colors[k];
    // Learned/low amounts retain fixed analog headroom. Above 40%, the
    // manual control progressively drives a level-relative nonlinear stage.
    // Bound the drive on near-silence and do not boost the linear signal.
    const double upper=std::clamp((amount-.4)/.6,0.,1.);
    const double driveMix=upper*upper*(3.-2.*upper);
    auto drivenHeadroom=[&](double fixed){return fixed+(std::min(fixed,std::max(.006,norm*.62))-fixed)*driveMix;};
    auto namedResidual=[&](double shaped,double linear){
      auto& mean=c.mean[ch];const double residual=shaped-linear;
      mean=residual+dcPole*(mean-residual);
      const double ac=shaped-mean;
      auto& in=c.inPower[ch];auto& out=c.outPower[ch];
      in=linear*linear+envelope*(in-linear*linear);out=ac*ac+envelope*(out-ac*ac);
      const double match=1.+driveMix*(std::clamp(std::sqrt(in/std::max(out,1e-24)),.5,6.)-1.);
      return amount*(ac*match-linear)*safety;
    };
    if(k==5||k==6){
      // Named-model colors have fixed headroom, not a running RMS-normalized
      // transfer. Transformer-inspired rounding is predominantly odd; an
      // optical single-ended stage has more asymmetry. Subtract the linear
      // excitation and remove only residual DC, preserving small-signal gain.
      const double headroom=drivenHeadroom(k==5?.60:.56);
      const double z=std::clamp(t/headroom,-100.,100.),sq=z*z;
      const double shaped=k==5?headroom*(z/std::sqrt(1.+.65*sq)+.024*sq/(1.+sq)):
        headroom*(std::tanh(z+.22)-std::tanh(.22))/(1.-std::pow(std::tanh(.22),2));
      return namedResidual(shaped,t);
    }
    if(k==4){
      // Fixed calibrated digital headroom; never normalize quiet audio into
      // clipping. A small lagged component approximates short magnetic memory
      // (not a full hysteresis loop). Subtract the same linear excitation so
      // small-signal gain stays unity, including in the oversampled path.
      const double headroom=drivenHeadroom(.55);
      auto& rem=c.remanence[ch];rem=t+tapeLag*(rem-t);
      const double excitation=.86*t+.14*rem;
      const double z=std::clamp(excitation/headroom,-100.,100.);
      return namedResidual(headroom*std::tanh(z),excitation);
    }
    if(k==3){
      // Fixed headroom, push-pull-inspired soft transfer with small imbalance.
      // Unlike the generic tube color, quiet input is NOT normalized into the
      // nonlinear region. Remove DC from the residual only; preserve the dry path.
      const double headroom=drivenHeadroom(.48);
      const double z=std::clamp(t/headroom,-100.,100.), sq=z*z;
      const double shaped=headroom*(z/std::sqrt(1.+sq)+.075*sq/(1.+sq));
      return namedResidual(shaped,t);
    }
    const double z=std::clamp(t/norm,-12.,12.);double shaped=0.;
    if(k==0){ // Asymmetric soft transfer: even and odd harmonics.
      shaped=norm*(std::tanh(2.2*(z+.38))-std::tanh(2.2*.38));
    }else if(k==1){ // Symmetric, rounded soft clipping.
      shaped=norm*std::tanh(1.65*z);
    }else{ // Mild asymmetry with a rounded knee, not a circuit model.
      const double h=z/std::sqrt(1.+1.35*z*z);
      shaped=norm*(h+.16*h*h);
    }
    auto& mean=c.mean[ch];mean=shaped+dcPole*(mean-shaped);const double ac=shaped-mean;
    auto& a=c.inPower[ch];auto& b=c.outPower[ch];a=t*t+envelope*(a-t*t);b=ac*ac+envelope*(b-ac*ac);
    const double match=std::clamp(std::sqrt(a/std::max(b,1.e-24)),.25,12.);
    return amount*(ac*match-t)*safety;
  }
  void prepare(double rate){alpha=1.-std::exp(-2.*pi*std::min(10000.,rate*.13)/rate);envelope=pole(45.,rate);dcPole=std::exp(-2.*pi*3./rate);colorPole=pole(20.,rate);tapeLag=pole(.085,rate);}
  void clear(){low1={};low2={};low3={};low4={};power={};wetPower={};shapePower={};drivePower={};colors={};amount=0.;}
  double tick(int ch,double x){
    auto& u=low1[ch];auto& v=low2[ch];auto& w=low3[ch];auto& t=low4[ch];
    u+=alpha*(x-u);v+=alpha*(u-v);w+=alpha*(v-w);t+=alpha*(w-t);
    if(std::abs(u)<1e-25)u=0.;if(std::abs(v)<1e-25)v=0.;if(std::abs(w)<1e-25)w=0.;if(std::abs(t)<1e-25)t=0.;
    auto& rms=wetPower[ch];rms=x*x+envelope*(rms-x*x);
    const double drive=std::clamp(.20/std::sqrt(std::max(rms,1.e-10)),1.,64.);
    const double z=std::clamp(t*drive,-8.,8.),sq=36.*z*z;
    auto& e=power[ch];e=sq+envelope*(e-sq);if(e<1e-24)e=0.;
    const double mild= -.70*(z/drive)*(sq/(1.+sq)-(1.5*e)/(1.+1.5*e));
    // Strong manual endpoint: normalized soft clip, with a nonlinearity that
    // reaches the knee even on quiet bands. Do not amplify the dry path.
    const double norm=std::max(std::sqrt(rms),1.e-6);
    const double y=t/std::sqrt(1.+64.*(t/norm)*(t/norm));
    auto& a=drivePower[ch];auto& b=shapePower[ch];
    a=t*t+envelope*(a-t*t);b=y*y+envelope*(b-y*y);
    const double match=std::clamp(std::sqrt(a/std::max(b,1.e-24)),1.,16.);
    const double strong=y*match-t;
    const double upper=std::clamp((amount-.4)/.6,0.,1.);
    const double safe=std::clamp(8.*a/std::max(rms,1.e-24),0.,1.);
    const double original=amount*(mild+upper*(strong*safe-mild));
    double result=original;
    for(int k=0;k<int(colors.size());++k)if(colors[k].blend>0.)result+=colors[k].blend*(alternate(k,ch,t,norm,safe)-original);
    return result;
  }
};
// Optional causal 2x/4x oversampling of the nonlinear residual only.
// Zero insertion + 6th order Butterworth interpolation and anti-alias filters.
// No block delay, no allocation, and no filtering of the linear signal.
struct ColorOversample {
  WarmthState high;
  std::array<Coeff,3> coeff{};
  std::array<std::array<Biquad,3>,2> up{},down{};
  int factor=2;
  void prepare(double rate,int f){factor=f;high.prepare(rate*f);
    high.alpha=1.-std::exp(-2.*pi*std::min(10000.,rate*.13)/(rate*f));
    const double k=std::tan(pi*.42/f);
    for(int j=0;j<3;++j){const double q=1./(2.*std::cos((2*j+1)*pi/12.)),n=1./(1.+k/q+k*k);coeff[j]={k*k*n,2*k*k*n,k*k*n,2*(k*k-1)*n,(1-k/q+k*k)*n};}
  }
  void clear(){high.clear();up={};down={};}
  double tick(int ch,double x){double y=0.;for(int n=0;n<factor;++n){double v=n==0?x*factor:0.;for(int j=0;j<3;++j)v=up[ch][j].tick(v,coeff[j]);v=high.tick(ch,v);for(int j=0;j<3;++j)v=down[ch][j].tick(v,coeff[j]);if(n==0)y=v;}return y;}
};
struct WarmthProcessor {
  WarmthState base;
  std::array<ColorOversample,2> paths{};
  std::array<double,2> blend{};
  double amount=0.,switchPole=0.,headPole=0.,headAttack=0.,headRelease=0.,headPower=0.,headLoss=0.;
  std::array<double,2> headLow{};
  void prepare(double rate){base.prepare(rate);paths[0].prepare(rate,2);paths[1].prepare(rate,4);switchPole=pole(25.,rate);
    headPole=std::exp(-2.*pi*std::min(4800.,rate*.20)/rate);
    headAttack=pole(12.,rate);headRelease=pole(100.,rate);
  }
  // Shared level-dependent head loss. Advance once per stereo sample, not
  // once per channel; no dynamic L/R balance change. This linear filter is
  // native-rate and independent of the nonlinear oversampling option.
  void prepareTapeHead(double l,double r){
    const double mix=base.colors[4].blend;
    if(mix<=0.){headPower=headLoss=0.;headLow={};return;}
    const double power=std::max(l*l,r*r);
    const double c=power>headPower?headAttack:headRelease;
    headPower=power+c*(headPower-power);
    headLoss=.42*amount*mix*headPower/(headPower+.16);
  }
  void clear(){base.clear();for(auto& p:paths)p.clear();blend={};amount=headPower=headLoss=0.;headLow={};}
  void selectCharacter(int mode,int os){base.amount=amount;base.selectCharacter(mode);for(int j=0;j<2;++j){const double target=os==j+1?1.:0.;blend[j]=target+switchPole*(blend[j]-target);if(target==0.&&blend[j]<1e-7){if(blend[j]>0.)paths[j].clear();blend[j]=0.;}if(blend[j]>0.){auto& h=paths[j].high;h.amount=amount;for(int k=0;k<paths[j].factor;++k)h.selectCharacter(mode);}}}
  double tick(int ch,double x){const double original=base.tick(ch,x);double y=original;for(int j=0;j<2;++j)if(blend[j]>0.)y+=blend[j]*(paths[j].tick(ch,x)-original);if(base.colors[4].blend>0.){auto& low=headLow[ch];low=x+headPole*(low-x);y-=headLoss*(x-low);}return y;}
};
// Genuine upward compression: raise active audio below a moving threshold,
// not the average loss measured by automatic makeup. All gains are stereo linked.
// Parallel wet-path gain cell. A recent-demand reservoir distinguishes a
// new transient from sustained compression. The dry branch remains exact;
// the wet branch eases into new hits and recovers promptly between them.
struct ParallelEnvelope {
  double body=0., charge=0., discharge=0., fast=0., slow=0., softAttack=0.;
  void prepare(double attack,double release,double sr){
    charge=pole(45.,sr);discharge=pole(140.,sr);
    fast=pole(std::max(5.,release*.55),sr);slow=pole(std::max(5.,release*1.15),sr);
    softAttack=pole(std::max(.1,attack*2.5),sr);
  }
  void clear(){body=0.;}
  double step(double target,double current,double attack){
    const double demand=std::clamp(-target/9.,0.,1.);
    const double memory=demand>body?charge:discharge;
    body=demand+memory*(body-demand);
    const double onset=std::clamp((demand-body)*1.8,0.,1.);
    const double t=target<current?attack+(softAttack-attack)*onset:fast+(slow-fast)*body;
    return target+t*(current-target);
  }
};
struct DetailState {
  double power=0., reference=0., peak=0., gainDb=0.;
  double rmsPole=0., refRise=0., refFall=0., peakRelease=0., rise=0., fall=0., maxRise=0., maxFall=0.;
  void prepare(double sr){rmsPole=pole(30.,sr);refRise=pole(400.,sr);refFall=pole(4000.,sr);peakRelease=pole(65.,sr);rise=pole(120.,sr);fall=pole(18.,sr);maxRise=60./sr;maxFall=360./sr;}
  double liftRise=0.,liftFall=0.;
  void prepareUpward(double attack,double release,double sr){
    liftRise=pole(std::max(35.,release),sr);liftFall=pole(std::clamp(attack,1.,40.),sr);
  }
  // Named upward model: calibrated RMS threshold, bounded upward ratio,
  // activity skirt and peak protection. Legacy manual Detail is unchanged.
  static double upwardRequested(double level,double threshold,double amount){
    const double a=std::clamp(amount,0.,1.);
    const double x=std::max(0.,threshold-level),knee=x<6.?x*x/12.:x-3.;
    const double floor=std::max(-78.,threshold-44.);
    const double gate=std::clamp((level-floor)/16.,0.,1.);
    return std::min(12.,.78*a*knee)*gate*gate*(3.-2.*gate);
  }
  double tickUpward(double l,double r,double amount,bool permitted,double threshold){
    if(amount<=0.&&gainDb==0.){power=reference=peak=0.;return 1.;}
    const double instantaneous=std::max(std::abs(l),std::abs(r));
    const double p=.5*(l*l+r*r);power=p+rmsPole*(power-p);
    peak=std::max(instantaneous,peak*peakRelease);
    const double level=10.*std::log10(std::max(power,1e-24));
    threshold=std::clamp(threshold,-85.,0.);
    const double ceiling=std::max(0.,threshold+6.-db(peak));
    const double target=permitted?std::min(ceiling,upwardRequested(level,threshold,amount)):0.;
    gainDb+=std::clamp((target-gainDb)*(1.-(target>gainDb?liftRise:liftFall)),-maxFall,maxRise);
    // A new loud onset must not inherit gain from the preceding quiet phrase.
    // Bound the carried boost using the held peak; never attenuate the input.
    gainDb=std::min(gainDb,ceiling);
    if(target==0.&&gainDb<1e-6)gainDb=0.;
    return amp(gainDb);
  }
  static double requested(double level,double threshold,double amount){
    // Preserve the lower 65% response; expand only the manual upper range.
    const double x=std::max(0.,threshold-level),knee=x<6.?x*x/12.:x-3.;
    const double noise=std::clamp((level+78.)/18.,0.,1.);
    const double a=std::clamp(amount,0.,1.), upper=std::clamp((a-.65)/.35,0.,1.);
    const double expansion=1.+upper*upper*(3.-2.*upper);
    return std::min(24.,std::min(12.,.5*knee)*a*expansion)*noise*noise*(3.-2.*noise);
  }
  double tick(double l,double r,double amount,bool permitted,double attenuation){
    if(amount<=0.&&gainDb==0.){power=reference=peak=0.;return 1.;}
    const double p=.5*(l*l+r*r), instantaneous=std::max(std::abs(l),std::abs(r));
    power=p+rmsPole*(power-p);peak=std::max(instantaneous,peak*peakRelease);
    if(power>1e-8){if(reference==0.)reference=power;const double c=power>reference?refRise:refFall;reference=power+c*(reference-power);}
    // At higher amounts reach into ordinary quiet/medium passages, not just
    // extreme drops from the recent loudest passage. Keep the loud ceiling.
    const double a=std::clamp(amount,0.,1.);
    const double refDb=10.*std::log10(std::max(reference,1e-24));
    // Raise actual quiet phrases, including ones in relatively hot material.
    // At high manual amounts provide a useful quiet-track floor as well.
    const double threshold=std::clamp(std::max(refDb-5.+8.*a,-45.+33.*a),-65.,-6.);
    const double level=10.*std::log10(std::max(power,1e-24));
    // The high manual floor raises quiet tracks, but must not raise the
    // loud body of the current programme. Bound the output peak by the
    // long-term RMS reference plus modest headroom, with a quiet-track floor.
    const double liftCeiling=std::min({-1.,threshold+3.,std::max(-18.,refDb+1.)});
    const double ceiling=std::max(0.,liftCeiling-db(peak));
    const double target=permitted?std::min(ceiling,requested(level,threshold,amount))*std::clamp(1.+attenuation/3.,0.,1.):0.;
    gainDb+=std::clamp((target-gainDb)*(1.-(target>gainDb?rise:fall)),-maxFall,maxRise);
    if(target==0.&&gainDb<1e-6)gainDb=0.;
    // Do not carry quiet-phrase boost into a loud onset.
    gainDb=std::min(gainDb,ceiling);
    return amp(gainDb);
  }
};
struct BandState { double cachedWetDb=0.,cachedWetGain=1.; double localPeakGlue=0.,appliedGlue=0.;bool peakGlueActive=false;double reduction=0,rmsPower=0,extraGlue=0,gluePower=0,glueAverage=0,blend=1,solo=1,makeup=0,history=0; int source=-1; bool rms=false; double attack=0,release=0,peakAttack=0,glueAttack=0,glueRelease=0,releaseHopInternal=0,releaseHopExternal=0; RecoveryTiming recovery{},peakRecovery{}; OpticalEnvelope optical{}; FetEnvelope fet{}; VcaEnvelope vca{}; MuEnvelope mu{}; TapeEnvelope tape{}; ParallelEnvelope parallel{}; ExternalTiming external{},externalPeak{},internalPeakModel{}; };
#include "Spectral.h"
// Manual depth is a requested dynamic attenuation, not merely a ceiling.
// Use a fixed 12 dB engagement span: at sufficient trigger level the full
// selected depth is delivered. Ratio 1, below-threshold audio and missing
// sidechain remain neutral. This does not read ordinary band threshold/range.
inline double manualFocusTarget(double level,const Band& b){
  const double drive=-curve(level,b.focusThreshold,std::max(1.,b.focusRatio),0.,120.);
  return -std::clamp(b.focusDepth,0.,maxFocusDepth)*std::clamp(drive/12.,0.,1.);
}
struct FocusState {
  std::array<FocusFilter,2> main{},side{},recoveryProbe{},collisionProbe{};
  FlatFocus flat{},rounded{};double flatBlend=0,shapeBlend=0,span=0;
  double hz=1000,q=2,k=.5,a1=1,a2=0,a3=0,reduction=0,rms=0,manualPower=0,collisionPower=0,blend=0,detector=0,effective=0,sideHistory=0;
  int countdown=0;bool initialized=false,external=false;
  void coefficients(double rate){k=1./q;const double g=std::tan(pi*hz/rate);a1=1./(1.+g*(g+k));a2=g*a1;a3=g*a2;}
};
// Two cascaded one-pole sections per slope; filter only the selected
// conventional detector. Slew cutoff coefficients and crossfade bypass.
struct DetectorEQ {
  std::array<double,2> hp1{},hp2{},lp1{},lp2{};
  double hp=0.,lp=0.,hpTarget=0.,lpTarget=0.,hpMix=0.,lpMix=0.;
  bool hpOn=false,lpOn=false;
  void configure(double highPass,double lowPass,double rate){
    hpOn=highPass>0.;lpOn=lowPass>0.;
    if(hpOn)hpTarget=1.-std::exp(-2.*pi*std::clamp(highPass,20.,rate*.40)/rate);
    if(lpOn)lpTarget=1.-std::exp(-2.*pi*std::clamp(lowPass,200.,rate*.45)/rate);
    if(hp==0.)hp=hpTarget;if(lp==0.)lp=lpTarget;
  }
  void tick(double& l,double& r,double slew){
    if(!hpOn&&!lpOn&&hpMix==0.&&lpMix==0.)return;
    hp=hpTarget+slew*(hp-hpTarget);lp=lpTarget+slew*(lp-lpTarget);
    hpMix=(hpOn?1.:0.)+slew*(hpMix-(hpOn?1.:0.));
    lpMix=(lpOn?1.:0.)+slew*(lpMix-(lpOn?1.:0.));
    if(!hpOn&&hpMix<1e-8){hpMix=0.;hp1={};hp2={};}
    if(!lpOn&&lpMix<1e-8){lpMix=0.;lp1={};lp2={};}
    auto process=[&](int ch,double x){
      auto step=[](double& z,double v,double a){z+=a*(v-z);if(std::abs(z)<1e-25)z=0.;return z;};
      if(hpMix>0.){const double u=x-step(hp1[ch],x,hp);const double v=u-step(hp2[ch],u,hp);x+=hpMix*(v-x);}
      if(lpMix>0.){const double u=step(lp1[ch],x,lp);const double v=step(lp2[ch],u,lp);x+=lpMix*(v-x);}
      return x;
    };l=process(0,l);r=process(1,r);
  }
};
class EngineCore {
  double linkedDrive=0.,linkedMix=0.,linkedAttack=0.,linkedRelease=0.,linkedPower=0.,linkedReference=0.;
  double sr=48000,smooth=0,rmsPole=0,glueAveragePole=0,output=0,masterMix=1,cachedOutputDb=0,cachedOutputGain=1; int countdown=0;
  Settings p{}; std::array<double,3> current{}; std::array<LR,3> filters{};
  std::array<Tree,2> main{},side{}; std::array<BandState,4> state{}; std::array<DetectorEQ,4> detectorEQ{};
  std::array<FocusState,4> focus{}; std::array<AutoMakeupState,4> makeupMatch{}; std::array<WarmthProcessor,4> warmth{}; std::array<DetailState,4> detail{}; SpectralBank spectral; InternalPeakBank internalPeaks;
  bool initialized=false, sideWasConnected=false;
  std::array<double,5> listen{1,0,0,0,0};
  Quad effective{}, detector{};
  std::array<double,2> preTrim{};
  void updateFilters(){for(int i=0;i<3;++i)filters[i].set(current[i],sr);}
public:
  void reset(double sampleRate){sr=std::max(8000.,sampleRate); smooth=pole(10,sr); linkedDrive=linkedMix=linkedPower=linkedReference=0.;linkedAttack=pole(20.,sr);linkedRelease=pole(100.,sr);rmsPole=pole(10,sr); glueAveragePole=pole(400,sr); main={};side={};state={};detectorEQ={};focus={};makeupMatch={};for(auto& m:makeupMatch)m.prepare(sr);warmth={};for(auto& w:warmth)w.prepare(sr);detail={};for(auto& d:detail)d.prepare(sr);spectral.reset(sr);internalPeaks.reset(sr); initialized=false;sideWasConnected=false;countdown=0;listen={1,0,0,0,0};effective={};detector={};}
  void clearInternalMode(int band){auto& s=state[band];s.reduction=s.history=s.extraGlue=s.gluePower=s.glueAverage=s.localPeakGlue=s.appliedGlue=0.;s.peakGlueActive=false;s.optical.clear();s.fet.memory=0.;s.vca.clear();s.mu.clear();s.tape.clear();detectorEQ[band]={};internalPeaks.clearBandReduction(band);makeupMatch[band].clearMeasurement();makeupMatch[band].resetGain();}
  // New detector source must not inherit attenuation from a different signal.
  void clearSpectralMode(int band){clearInternalMode(band);spectral.clearBandReduction(band);}
  void clearDetectorMode(int band){clearSpectralMode(band);state[band].rmsPower=0.;detectorEQ[band]={};focus[band]={};warmth[band].clear();}
  void set(Settings v){
    // Disjoint ranges in the wrapper; still enforce ordering and Nyquist here.
    v.cross[2]=std::clamp(v.cross[2],60.,sr*.45);
    v.cross[1]=std::clamp(v.cross[1],40.,v.cross[2]/1.1);
    v.cross[0]=std::clamp(v.cross[0],20.,v.cross[1]/1.1);
    v.count=std::clamp(v.count,1,4);if(v.audition>=v.count)v.audition=-1;
    const bool responseChanged=p.dynamicsResponse!=v.dynamicsResponse;
    const bool sideResponseChanged=p.sideDynamicsResponse!=v.sideDynamicsResponse;
    p=v;
    spectral.configureActivity(p);internalPeaks.configureActivity(p);
    if(responseChanged)internalPeaks.clearResponseHistory();
    if(sideResponseChanged){spectral.clearResponseHistory();for(int i=0;i<4;++i){if(p.band[i].source>=ExternalBand)state[i].history=0.;focus[i].sideHistory=0.;}}
    for(int i=0;i<4;++i){auto& b=p.band[i]; auto& s=state[i]; s.attack=pole(std::max(.05,b.attack),sr);s.release=pole(std::max(1.,b.release),sr);
      if(responseChanged){s.optical.clear();s.fet.memory=0.;s.vca.clear();s.mu.clear();s.tape.clear();s.parallel.clear();}
      if(p.dynamicsResponse==FetResponse)s.fet.prepare(b.release,sr);
      if(p.dynamicsResponse==VcaResponse)s.vca.prepare(b.release,sr);
      if(p.dynamicsResponse==MuResponse)s.mu.prepare(b.attack,b.release,sr);
      if(p.dynamicsResponse==TapeResponse)s.tape.prepare(b.attack,b.release,sr);
      if(p.dynamicsResponse==ParallelResponse)s.parallel.prepare(b.attack,b.release,sr);
      if(p.dynamicsResponse==UpwardResponse)detail[i].prepareUpward(b.attack,b.release,sr);
      s.releaseHopInternal=std::pow(s.release,std::max(16,int(sr*.001)));s.releaseHopExternal=std::pow(s.release,16);s.glueAttack=pole(20.,sr);s.glueRelease=pole(150.,sr);if(b.source<ExternalBand){const int hop=std::max(16,int(sr*.001));s.recovery.prepare(b.release,sr);if(p.dynamicsResponse==OpticalResponse)s.optical.prepare(b.attack,b.release,sr);s.peakRecovery.prepare(b.release,sr,hop);s.internalPeakModel.prepare(b.attack,b.release,sr,hop,p.dynamicsResponse);s.peakAttack=std::pow(s.attack,hop);}else{s.external.prepare(b.attack,b.release,sr,1,p.sideDynamicsResponse);s.externalPeak.prepare(b.attack,b.release,sr,16,p.sideDynamicsResponse);}if(s.source!=b.source||s.rms!=b.rms){s.rmsPower=0;s.history=0;focus[i].sideHistory=0.;s.optical.clear();s.fet.memory=0.;s.vca.clear();s.mu.clear();s.tape.clear();s.parallel.clear();if(s.source!=b.source){makeupMatch[i].clearMeasurement();makeupMatch[i].resetGain();warmth[i].clear();}s.source=b.source;s.rms=b.rms;}detectorEQ[i].configure(p.detectorHP,p.detectorLP,sr);}
    if(!initialized){current=p.cross;updateFilters();output=p.output;masterMix=std::clamp(p.masterMix,0.,1.);bool any=false;for(int j=0;j<p.count;++j)any|=p.band[j].solo;for(int i=0;i<4;++i){state[i].blend=p.band[i].bypass?0:p.band[i].mix;state[i].solo=(!any||p.band[i].solo)?1:0;state[i].makeup=p.band[i].makeup;} listen={};listen[std::clamp(p.audition+1,0,4)]=1;initialized=true;}
  }
  std::array<double,2> tick(double l,double r,double sl,double srIn,bool sc,AnalysisSample* analysis=nullptr,bool visualMetrics=true){
    if(!initialized)set(p);
    bool needMetrics=visualMetrics;
    if(!needMetrics)for(int i=0;i<p.count;++i)if(p.band[i].source>=ExternalBand&&(p.band[i].detail>0.||detail[i].gainDb!=0.)){needMetrics=true;break;}
    if(sc!=sideWasConnected){side={};spectral.clearSide();for(int i=0;i<4;++i){if(p.band[i].source>=ExternalBand){state[i].rmsPower=0.;state[i].history=0.;detectorEQ[i]={};detectorEQ[i].configure(p.detectorHP,p.detectorLP,sr);}if(p.band[i].source>=ExternalBand){focus[i].side={};focus[i].rms=focus[i].manualPower=focus[i].sideHistory=0;}}sideWasConnected=sc;}
    bool moving=false;
    for(int i=0;i<3;++i){if(current[i]!=p.cross[i]){moving=true; current[i]=p.cross[i]+smooth*(current[i]-p.cross[i]); if(std::abs(current[i]-p.cross[i])<1e-5)current[i]=p.cross[i];}}
    if(moving){if(--countdown<=0 || current==p.cross){updateFilters();countdown=16;}}
    const auto a=main[0].tick(l,filters,p.count), b=main[1].tick(r,filters,p.count);
    Quad c{},d{};if(sc){c=side[0].tick(sl,filters,p.count);d=side[1].tick(srIn,filters,p.count);}
    if(analysis){analysis->mainPeakMeasured=true;analysis->linkedPowerMeasured=true;analysis->mainPeak=std::max(std::abs(l),std::abs(r));analysis->fullSidePeak=sc?std::max(std::abs(sl),std::abs(srIn)):0.;for(int i=0;i<4;++i){analysis->mainPower[i]=.5*(a[i]*a[i]+b[i]*b[i]);analysis->mainLinkedPower[i]=std::max(a[i]*a[i],b[i]*b[i]);analysis->mainBandPeak[i]=std::max(std::abs(a[i]),std::abs(b[i]));analysis->sidePower[i]=.5*(c[i]*c[i]+d[i]*d[i]);analysis->sidePeak[i]=std::max(std::abs(c[i]),std::abs(d[i]));}}
    bool any=false;for(int j=0;j<p.count;++j)any|=p.band[j].solo;
    // Link only the independent main-signal glue envelopes, never the
    // conventional/spectral detector or manual focus cuts. One detector
    // measures the summed participating main bands; smooth the shared gain.
    std::array<double,4> linkLimit{};int linkedBands=0;double demand=0.,busL=0.,busR=0.;
    const double requestedLink=std::clamp(p.glueLink,0.,1.);
    if(requestedLink>0.||linkedMix>0.){
      for(int i=0;i<p.count;++i){const auto& v=p.band[i];const auto& s=state[i];
        if(v.bypass||v.mix<=0.||(any&&!v.solo)||v.glue<=0.)continue;
        const double peak=glueBudget(v),limit=peak>0.?peak:glueLimit(v.glue);
        if(limit<=0.)continue;
        linkLimit[i]=limit;++linkedBands;
        busL+=a[i];busR+=b[i];
      }
      if(linkedBands>0||linkedMix>0.){
      // One stereo-linked RMS detector receives the sum before individual
      // compression. A kick in one participating band moves the other bands
      // together. Track the program level slowly; cap shared bus GR at 4 dB.
      const double power=std::max(busL*busL,busR*busR);
      linkedPower=power+rmsPole*(linkedPower-power);
      if(linkedPower>1e-10){if(linkedReference==0.)linkedReference=linkedPower;
        linkedReference=linkedPower+glueAveragePole*(linkedReference-linkedPower);}
      const double level=10.*std::log10(std::max(linkedPower,1e-24));
      const double ref=10.*std::log10(std::max(linkedReference,1e-24));
      const double threshold=std::clamp(ref-5.,-60.,-8.);
      demand=std::clamp(-curve(level,threshold,2.,6.,4.)/4.,0.,1.);
      const double pole=demand>linkedDrive?linkedAttack:linkedRelease;
      linkedDrive=demand+pole*(linkedDrive-demand);
      const double target=linkedBands>=2?requestedLink:0.;
      linkedMix=target+smooth*(linkedMix-target);
      if(linkedMix<1e-8)linkedMix=0.;
      }else linkedDrive=linkedPower=linkedReference=0.;
    }else linkedDrive=linkedPower=linkedReference=0.;
    auto linkedGain=[&](int i,double local){return linkedMix>0.&&linkLimit[i]>0.?local+linkedMix*(-std::min(4.,linkLimit[i])*linkedDrive-local):local;};
    std::array<double,2> dry{}, wetOut{}, audition{};
    std::array<std::array<double,2>,4> spectralWet{};
    Quad focusDelta{}, wetGains{};
    const int selected=std::clamp(p.audition+1,0,4);
    for(int j=0;j<5;++j){const double target=j==selected?1.:0.;listen[j]=target+smooth*(listen[j]-target);}
    const double wet=std::clamp(p.masterMix,0.,1.);
    masterMix=wet+smooth*(masterMix-wet);
    for(int i=0;i<p.count;++i){const auto& v=p.band[i];auto& s=state[i];double x=0,y=0;
      switch(v.source){case InternalFull:x=l;y=r;break;case ExternalBand:x=c[i];y=d[i];break;case ExternalFull:x=sc?sl:0;y=sc?srIn:0;break;default:x=a[i];y=b[i];break;}
      // Spectral banks and focus use their original unfiltered inputs.
      if(!spectralActive(v))detectorEQ[i].tick(x,y,smooth);
      audition[0]+=x*listen[i+1];audition[1]+=y*listen[i+1];
      double power=std::max(x*x,y*y);s.rmsPower=power+rmsPole*(s.rmsPower-power);
      double level=spectralActive(v)?0.:(v.rms?10.*std::log10(std::max(s.rmsPower,1e-24)):db(std::max(std::abs(x),std::abs(y))));
      if(visualMetrics)detector[i]=v.rms?std::sqrt(std::max(s.rmsPower,0.)):std::max(std::abs(x),std::abs(y));
      const bool conventionalInternal=v.source<ExternalBand&&!spectralActive(v);
      const bool optical=conventionalInternal&&p.dynamicsResponse==OpticalResponse;
      
      const bool fet=conventionalInternal&&p.dynamicsResponse==FetResponse;
      const bool vca=conventionalInternal&&p.dynamicsResponse==VcaResponse;
      const bool mu=conventionalInternal&&p.dynamicsResponse==MuResponse;
      const bool tape=conventionalInternal&&p.dynamicsResponse==TapeResponse;
      const bool parallel=conventionalInternal&&p.dynamicsResponse==ParallelResponse;
      double target=spectralActive(v)?0.:(conventionalInternal&&p.dynamicsResponse==MuResponse?muCurve(level,v.threshold,v.ratio,v.knee,v.range):curve(level,v.threshold,std::max(1.,v.ratio),std::max(0.,v.knee),std::max(0.,v.range)));
      const double glue=glueBudget(v);
      if(!optical||glue>0.)s.optical.clear();
      if(!fet||glue>0.)s.fet.memory=0.;
      if(!vca||glue>0.)s.vca.clear();
      if(!mu||glue>0.)s.mu.clear();
      if(!tape||glue>0.)s.tape.clear();
      if(!parallel||glue>0.)s.parallel.clear();
      if(v.glue>0.){const double mp=std::max(a[i]*a[i],b[i]*b[i]);if(s.glueAverage==0.&&mp>1e-10)s.glueAverage=mp;else s.glueAverage=mp+glueAveragePole*(s.glueAverage-mp);}
      else s.glueAverage=0.;
      if(glue>0.){
        // Keep the previously calibrated gentle response for learned amounts.
        // At the manual upper end, progressively give glue its own lower knee
        // so it remains useful even when the peak threshold is set high.
        const double threshold=std::clamp(10.*std::log10(std::max(s.glueAverage,1e-24))-5.,-60.,-8.);
        target=curve(10.*std::log10(std::max(s.rmsPower,1e-24)),threshold,2.,6.,glue);
      }
      if(glue>0.){
        // Keep local state separate from the linked gain so coupling cannot
        // feed back into the detector. The spectral budget sees applied GR.
        if(!s.peakGlueActive)s.localPeakGlue=s.reduction;
        s.localPeakGlue=s.recovery.step(target,s.localPeakGlue,s.glueAttack,s.history);
        s.reduction=linkedGain(i,s.localPeakGlue);s.peakGlueActive=true;
      }else{
        s.peakGlueActive=false;s.localPeakGlue=0.;
        if(optical)s.reduction=s.optical.step(target,s.reduction);
        else if(vca)s.reduction=s.vca.step(target,s.reduction,s.attack);
        else if(mu)s.reduction=s.mu.step(target,s.reduction);
        else if(fet){
          target=fetFeedbackTarget(level,s.reduction,v.threshold,v.ratio,v.knee,v.range);
          s.reduction=s.fet.step(target,s.reduction,s.attack);
        }else if(tape)s.reduction=s.tape.step(target,s.reduction);
        else if(parallel)s.reduction=s.parallel.step(target,s.reduction,s.attack);
        else if(v.source<ExternalBand)s.reduction=s.recovery.step(target,s.reduction,s.attack,s.history);
        else if(!sc&&p.sideDynamicsResponse!=StandardResponse){s.history=0.;s.reduction*=s.release;}
        else s.reduction=s.external.step(target,s.reduction,s.history);
      }
      const double blend=v.bypass?0.:std::clamp(v.mix,0.,1.);s.blend=blend+smooth*(s.blend-blend);
      const double sol=(!any||v.solo)?1.:0.;s.solo=sol+smooth*(s.solo-sol);
      s.makeup=v.makeup+smooth*(s.makeup-v.makeup);
      // Both master paths use the same phase-compensated bands. Solo
      // remains an audition mask even with master mix at zero.
      if(needMetrics)effective[i]=db(1.+masterMix*s.blend*(amp(s.reduction)-1.));
      const double wetDb=s.reduction+s.makeup;if(wetDb!=s.cachedWetDb){s.cachedWetDb=wetDb;s.cachedWetGain=amp(wetDb);}
      const double wetGain=wetGains[i]=s.cachedWetGain;
      const double gain=1.+s.blend*(wetGain-1.);
      auto& f=focus[i];
      // When disabled and fully released, the original R006 path is exact.
      if(v.focus||f.blend>1e-7){
        const double hz=focusCenter(v.focusHz,current,p.count,i,sr),q=std::clamp(v.focusQ,.35,12.);
        if(!f.initialized){f.hz=hz;f.q=q;f.coefficients(sr);f.initialized=true;}
        f.hz=hz+smooth*(f.hz-hz);f.q=q+smooth*(f.q-q);
        if(--f.countdown<=0){f.coefficients(sr);f.countdown=16;}
        const double width=std::clamp(v.focusWidth,0.,maxFocusWidth);
        f.span=width+smooth*(f.span-width);
        const double flatOn=width>0?1.:0.;f.flatBlend=flatOn+smooth*(f.flatBlend-flatOn);
        if(f.flatBlend<1e-7)f.flatBlend=0;
        f.shapeBlend=(v.focusFlat?1.:0.)+smooth*(f.shapeBlend-(v.focusFlat?1.:0.));
        if(f.shapeBlend<1e-7)f.shapeBlend=0;if(f.shapeBlend>1.-1e-7)f.shapeBlend=1;
        const bool external=v.source>=ExternalBand, available=!external||sc;
        if(f.external!=external){f.side={};f.collisionProbe={};f.rms=f.manualPower=f.collisionPower=f.sideHistory=0.;f.external=external;}
        const double fl=f.side[0].tick(external?(sc?sl:0.):l,f.a1,f.a2,f.a3,f.k),fr=f.side[1].tick(external?(sc?srIn:0.):r,f.a1,f.a2,f.a3,f.k);
        const double power=std::max(fl*fl,fr*fr);f.rms=power+rmsPole*(f.rms-power);
        f.detector=available?(v.rms?std::sqrt(std::max(0.,f.rms)):std::max(std::abs(fl),std::abs(fr))):0.;
        // In manually targeted mode the trigger is the full connected source,
        // not the energy near the notch. A kick can duck a cello's midrange.
        // RMS envelope prevents audio-cycle chopping at very deep settings.
        if(v.manualFocus&&!v.fixedFocus){const double dl=external?(sc?sl:0.):l,dr=external?(sc?srIn:0.):r;
          const double power=std::max(dl*dl,dr*dr);f.manualPower=power+rmsPole*(f.manualPower-power);
          f.detector=available?std::sqrt(std::max(0.,f.manualPower)):0.;}
        else f.manualPower=0.;
        // Fixed cut is independent of all detector and dynamics parameters.
        // It remains on the wet path and uses the same shaped focus filters.
        double target=v.fixedFocus?(v.focus?-std::clamp(v.focusDepth,0.,maxFocusDepth):0.):
          (v.focus&&available?(v.manualFocus?manualFocusTarget(db(f.detector),v):curve(db(f.detector),v.focusThreshold,std::max(1.,v.focusRatio),v.knee,std::clamp(v.focusDepth,0.,maxFocusDepth))):0.);
        // Hybrid focus supplements an active spectral sidechain compressor.
        // Standalone focus-only and explicitly fixed cuts retain their original contract.
        if(external&&sc&&v.focus&&!v.fixedFocus&&spectralActive(v)&&v.ratio>1.&&v.range>0.&&v.focusRatio>1.){
          const double ml=f.collisionProbe[0].tick(l,f.a1,f.a2,f.a3,f.k),mr=f.collisionProbe[1].tick(r,f.a1,f.a2,f.a3,f.k);
          const double mp=std::max(ml*ml,mr*mr);f.collisionPower=mp+rmsPole*(f.collisionPower-mp);
          const double main=std::sqrt(std::max(0.,f.collisionPower));
          const double sideLocal=std::sqrt(std::max(0.,f.rms));
          const double localDrive=-curve(db(sideLocal),v.focusThreshold,v.focusRatio,0.,120.);
          const double mainPresence=std::clamp((db(main)+75.)/20.,0.,1.);
          const double overlap=std::clamp(localDrive/9.,0.,1.)*mainPresence;
          const double depth=std::clamp(v.focusDepth,0.,maxFocusDepth);
          const double engage=depth>0.?std::clamp(-target/depth,0.,1.):0.;
          // No baseline: a silent or sub-threshold trigger must be neutral.
          // Full-source manual triggering provides a local sensitivity nudge
          // even off-frequency; real collisions unlock the full depth.
          const double dynamic=v.manualFocus?engage*(.40+.60*overlap):engage*mainPresence;
          target=-depth*dynamic;
        }else {f.collisionPower=0.;f.collisionProbe={};}
        const double t=target<f.reduction?s.attack:s.release;
        if(v.manualFocus||v.fixedFocus)f.sideHistory=0.;
        if(v.fixedFocus){ // Smooth edits independently of the compressor timing.
          f.reduction+=std::clamp((target-f.reduction)*(1.-smooth),-2400./sr,1200./sr);
        }else if(v.manualFocus){ // Bound large dB changes to avoid extreme modulation.
          f.reduction+=std::clamp((target-f.reduction)*(1.-t),-2400./sr,1200./sr);
        }else if(external&&available&&p.sideDynamicsResponse!=StandardResponse)
          f.reduction=s.external.step(target,f.reduction,f.sideHistory);
        else {f.sideHistory=0.;f.reduction=target+t*(f.reduction-target);}
        const double enable=v.focus?1.:0.;f.blend=enable+smooth*(f.blend-enable);
        // Focus acts on the reconstructed wet signal, so adjacent crossover
        // contributions cannot fill in a deep notch. Owner mix/solo/bypass gate it.
        focusDelta[i]=s.blend*s.solo*f.blend*(amp(f.reduction)-1.);
        if(needMetrics)f.effective=db(1.+masterMix*focusDelta[i]);
      }else if(f.initialized){f={};}
      dry[0]+=a[i]*s.solo;dry[1]+=b[i]*s.solo;
      spectralWet[i]={a[i]*wetGain,b[i]*wetGain};
      wetOut[0]+=a[i]*gain*s.solo;wetOut[1]+=b[i]*gain*s.solo;
    }
    if(analysis)for(int i=0;i<4;++i)analysis->focusPeak[i]=i<p.count?focus[i].detector:0.;
    for(int i=p.count;i<4;++i){effective[i]=detector[i]=0;if(focus[i].initialized)focus[i]={};}
    const bool externalRunning=spectral.tick(spectralWet,p,current,state,sl,srIn,sc,masterMix,effective,l,r,needMetrics);
    const bool internalRunning=internalPeaks.tick(spectralWet,p,current,state,l,r,true,masterMix,effective,0.,0.,needMetrics);
    const bool spectralRunning=externalRunning||internalRunning;
    // Add only the spectral delta from the wet branch. This preserves the
    // original scalar-compression path bit-for-bit with spectral mode off.
    if(spectralRunning)for(int i=0;i<p.count;++i){const auto& s=state[i];const double g=wetGains[i],blend=s.blend*s.solo;
      wetOut[0]+=(spectralWet[i][0]-a[i]*g)*blend;wetOut[1]+=(spectralWet[i][1]-b[i]*g)*blend;}
    // Estimate loss before independent glue. Upper manual recovery can also
    // estimate focus loss, without bypassing the final focus filter.
    for(int i=0;i<p.count;++i){const auto& v=p.band[i];const auto& s=state[i];auto& m=makeupMatch[i];
      auto& st=state[i];
      const auto beforeGlue=spectralWet[i];
      // Independent main-band glue in broad/full/external modes, including
      // neutral ordinary compression. Peak mode retains its shared GR budget.
      const double amount=glueBudget(v)>0.?0.:std::clamp(v.glue,0.,3.);
      if(amount>0.||st.extraGlue!=0.){
        const double power=std::max(a[i]*a[i],b[i]*b[i]);
        st.gluePower=power+rmsPole*(st.gluePower-power);
        const double level=10.*std::log10(std::max(st.gluePower,1e-24));
        const double ref=10.*std::log10(std::max(st.glueAverage,1e-24));
        const double threshold=std::clamp(ref-5.,-60.,-8.);
        const double target=curve(level,threshold,2.,6.,4.)*(glueLimit(amount)/4.);
        const double t=target<st.extraGlue?st.glueAttack:st.glueRelease;
        st.extraGlue=target+t*(st.extraGlue-target);
        if(std::abs(st.extraGlue)<1e-8)st.extraGlue=0.;
        // Only link this stage when glue belongs to it, not when the
        // internal Peak path already owns the same band's glue budget.
        st.appliedGlue=amount>0.?linkedGain(i,st.extraGlue):st.extraGlue;
        if(st.appliedGlue!=0.){
          const double g=amp(st.appliedGlue),blend=s.blend*s.solo;
          for(int ch=0;ch<2;++ch){wetOut[ch]+=spectralWet[i][ch]*(g-1.)*blend;spectralWet[i][ch]*=g;}
          // Report the combined effective attenuation without counting makeup.
          const double w=masterMix*s.blend;
          if(needMetrics&&w>0.){const double base=std::clamp((amp(effective[i])-1.+w)/w,0.,1.);effective[i]=db(1.+w*(base*g-1.));}
        }
      }else {st.gluePower=0.;st.appliedGlue=0.;}
      const bool enabled=v.autoMakeup>0.&&!v.bypass&&v.mix>0.&&p.masterMix>0.;
      // A focus-only band can lose energy even at 1:1 ordinary ratio. At the
      // upper manual setting estimate the owner's focus loss from a separate
      // bell probe; never inject unfiltered audio around the final focus cut.
      // Keep previously learned recovery amounts (<=75%) on ordinary loss.
      auto measured=beforeGlue;
      auto& f=focus[i];
      const double focusRecovery=enabled&&v.focus&&!v.manualFocus&&!v.fixedFocus&&f.initialized?std::clamp((v.autoMakeup-.75)*4.,0.,1.):0.;
      if(focusRecovery>0.)for(int ch=0;ch<2;++ch)measured[ch]+=f.recoveryProbe[ch].tick(measured[ch],f.a1,f.a2,f.a3,f.k)*focusDelta[i]*focusRecovery;
      else f.recoveryProbe={};
      if(enabled||m.gain!=1.||m.activeWindows||m.samples){
        const double g=m.tick(a[i],b[i],measured[0],measured[1],s.makeup,v.autoMakeup,enabled,6.+(v.source>=ExternalBand?6.:12.)*std::clamp((v.autoMakeup-.75)*4.,0.,1.));
        if(g!=1.){const double delta=(g-1.)*s.blend*s.solo;wetOut[0]+=spectralWet[i][0]*delta;wetOut[1]+=spectralWet[i][1]*delta;}}
      // Color before adaptive makeup so recovery cannot modulate saturation drive.
      // Scale the color residual with the same recovery gain as the linear wet signal.
      const bool external=v.source>=ExternalBand;
      double detailGain=1.;auto& lift=detail[i];
      // No detector/logarithms or gain calculation when Lift is off and its
      // release has completed. Preserve exactly the old reset and release.
      if(v.detail>0.||lift.gainDb!=0.){
      // Never lift a band during its intentional external ducking; manual focus
      // remains downstream. Use actual spectral/scalar reduction plus trigger.
      // Ordinary downward compression must not disable upward compression.
      // In external mode protect actual band/focus attenuation, not mere
      // presence of the auxiliary signal. Keep deliberate manual cuts intact.
      const double intentional=external?std::min(effective[i],focus[i].effective):0.;
      const bool detailAllowed=!v.bypass&&(!external||intentional>=-.05)&&!(v.focus&&(v.manualFocus||v.fixedFocus));
      // Combined learned upward/downward mode uses adaptive Lift independent
      // of the downward threshold; a pure upward setting retains its explicit
      // threshold law. No extra serialized parameter is needed.
      const bool upward=p.dynamicsResponse==UpwardResponse&&!external&&!spectralActive(v)&&(v.ratio<=1.00001||v.range<=.00001);
      detailGain=upward?lift.tickUpward(a[i],b[i],v.detail,detailAllowed,v.threshold):
        lift.tick(a[i],b[i],v.detail,detailAllowed,external?intentional:0.);
      if(detailGain!=1.){const double delta=(detailGain-1.)*m.gain*s.blend*s.solo;for(int ch=0;ch<2;++ch)wetOut[ch]+=spectralWet[i][ch]*delta;}
      }else if(lift.power!=0.||lift.reference!=0.||lift.peak!=0.)lift.power=lift.reference=lift.peak=0.;
      auto& w=warmth[i];const double target=std::clamp(v.warmth,0.,1.);
      if(target>0.||w.amount>0.){
        w.amount=target+smooth*(w.amount-target);
        if(w.amount<1e-7)w.clear();else{
          const double blend=s.blend*s.solo;
          // Private model color modes are not exposed or serialized. User
          // choice of other colors remains authoritative.
          const bool muTube=p.dynamicsResponse==MuResponse&&p.saturationCharacter==TubeColor&&!external;
          const bool tapeHead=p.dynamicsResponse==TapeResponse&&p.saturationCharacter==TapeColor&&!external;
          const bool fetTransformer=p.dynamicsResponse==FetResponse&&p.saturationCharacter==TransformerColor&&!external;
          const bool opticalTube=p.dynamicsResponse==OpticalResponse&&p.saturationCharacter==TubeColor&&!external;
          w.selectCharacter(muTube?4:tapeHead?5:fetTransformer?6:opticalTube?7:p.saturationCharacter,p.saturationOversampling);
          w.prepareTapeHead(spectralWet[i][0],spectralWet[i][1]);
          wetOut[0]+=w.tick(0,spectralWet[i][0])*m.gain*detailGain*blend;
          wetOut[1]+=w.tick(1,spectralWet[i][1])*m.gain*detailGain*blend;}}

    }
    for(int i=0;i<p.count;++i){auto& f=focus[i];if(!f.initialized)continue;
      if(f.flatBlend>0&&f.shapeBlend>0)f.flat.update(f.hz,f.q,std::max(.001,f.span),1.+focusDelta[i],sr);
      else if(f.flat.gain>=0)f.flat={};
      if(f.flatBlend>0&&f.shapeBlend<1)f.rounded.update(f.hz,f.q,std::max(.001,f.span),1.+focusDelta[i],sr,false);
      else if(f.rounded.gain>=0)f.rounded={};
      for(int ch=0;ch<2;++ch){const double x=wetOut[ch];const double bp=f.main[ch].tick(x,f.a1,f.a2,f.a3,f.k);const double bell=x+bp*focusDelta[i];
        const double flat=f.flatBlend>0&&f.shapeBlend>0?f.flat.tick(ch,x):bell;
        const double rounded=f.flatBlend>0&&f.shapeBlend<1?f.rounded.tick(ch,x):bell;
        const double shaped=rounded+f.shapeBlend*(flat-rounded);wetOut[ch]=bell+f.flatBlend*(shaped-bell);}}
    output=p.output+smooth*(output-p.output);if(output!=cachedOutputDb){cachedOutputDb=output;cachedOutputGain=amp(output);}const double g=cachedOutputGain;
    preTrim={((dry[0]+masterMix*(wetOut[0]-dry[0]))*listen[0]+audition[0]),((dry[1]+masterMix*(wetOut[1]-dry[1]))*listen[0]+audition[1])};
    return {preTrim[0]*g,preTrim[1]*g};
  }
  std::array<double,2> compressionSignal()const{return preTrim;}
  Quad makeupGains()const{Quad g{};for(int b=0;b<p.count;++b)g[b]=db(makeupMatch[b].gain);return g;}
  Quad glueGains()const{Quad g{};for(int b=0;b<p.count;++b)g[b]=state[b].appliedGlue+(p.band[b].source==InternalBand&&p.band[b].spectral?state[b].reduction:0.);return g;}
  SpectralValues internalCenters()const{return internalPeaks.centers();}
  SpectralValues spectralGains()const{auto g=spectral.gains(),i=internalPeaks.gains();for(int k=0;k<spectralCells;++k)g[k]+=i[k];return g;}
  double focusReduction(int band)const{return focus[band].effective;}
  double focusDetector(int band)const{return focus[band].detector;}
  double detectorAmplitude(int band)const{return detector[band];}
  double reduction(int band)const{return state[band].reduction;}
  double effectiveReduction(int band)const{return effective[band];}
};
// Crossfade complete old/new processing topologies for changes in band count
// or detector source / spectral mode. Fixed-size state; no audio-thread allocation.
class PeakGuard {
  double gain=1.,release=0.;
public:
  void reset(double rate){gain=1.;release=pole(100.,rate);}
  std::array<double,2> tick(std::array<double,2> y,int mode){
    if(mode<=0){gain=1.;return y;}
    constexpr double limits[]={1.,.7079457843841379,.8912509381337456,.9660508789898133};
    const double ceiling=limits[std::clamp(mode,1,3)],peak=std::max(std::abs(y[0]),std::abs(y[1]));
    const double target=peak>ceiling?ceiling/peak:1.;
    gain=std::min(target,1.+release*(gain-1.));
    return {y[0]*gain,y[1]*gain};
  }
  double reduction()const{return db(gain);}
};
// True-peak estimate from the post-trim waveform, not saturation oversampling.
// Eight-phase windowed-sinc reconstruction; 5 ms delayed base-rate output.
// A conservative 0.7 dB margin accounts for finite interpolation and gain motion.
// This is a finite-bandwidth estimate, not a certification of every possible DAC.
class TruePeakGuard {
  static constexpr int taps=128, phases=8, capacity=4096;
  std::array<std::array<double,taps>,phases-1> coefficients{};
  std::array<std::array<double,capacity>,2> delay{};
  std::array<std::array<double,2*taps>,2> history{};
  int pos=0,hpos=0,latency=240,hold=0;
  double gain=1.,held=1.,attack=0.,release=0.,applied=1.;
  bool active=false;
public:
  static int latencySamples(double rate){return std::clamp(int(std::ceil(rate*.005)),taps+16,capacity-1);}
  void reset(double rate){
    latency=latencySamples(rate);attack=pole(.30,rate);release=pole(100.,rate);clear();
    for(int phase=1;phase<phases;++phase){double sum=0.;auto& c=coefficients[phase-1];
      for(int k=0;k<taps;++k){const double x=k-(taps/2-1)-double(phase)/phases;
        const double w=.5+.5*std::cos(2*pi*x/taps);
        c[k]=(std::abs(x)<1.e-12?1.:std::sin(pi*x)/(pi*x))*w;sum+=c[k];}
      for(auto& v:c)v/=sum;
    }
  }
  void clear(){delay={};history={};pos=hpos=hold=0;gain=held=applied=1.;active=false;}
  std::array<double,2> tick(std::array<double,2> y,int mode){
    if(!active){clear();active=true;}
    std::array<double,2> z{};
    const int read=(pos+capacity-latency)%capacity;
    for(int ch=0;ch<2;++ch){z[ch]=delay[ch][read];delay[ch][pos]=y[ch];history[ch][hpos]=history[ch][hpos+taps]=y[ch];}
    pos=(pos+1)%capacity;hpos=(hpos+1)%taps;
    if(mode<=0){gain=held=applied=1.;hold=0;return z;} // retain delay for matched A/B and stable PDC
    constexpr double limits[]={1.,.7079457843841379,.8912509381337456,.9660508789898133};
    const double ceiling=limits[std::clamp(mode,1,3)]*.9225714271547631;
    double peak=std::max(std::abs(y[0]),std::abs(y[1]));
    for(int ch=0;ch<2;++ch){const auto* x=history[ch].data()+hpos;
      for(const auto& c:coefficients){double v=0.;for(int k=0;k<taps;++k)v+=x[k]*c[k];peak=std::max(peak,std::abs(v));}}
    const double target=peak>ceiling?ceiling/peak:1.;
    // Hold the lowest requested gain until all samples in its interpolation
    // neighbourhood have passed the delayed output. Smooth release thereafter.
    if(target<held){held=target;hold=latency+taps;}
    else if(target<=held*(1.+1.e-8)&&target<1.)hold=latency+taps;
    else if(hold>0)--hold;else held=target;
    gain=held+(held<gain?attack:release)*(gain-held);
    // Additional sample-domain safety (normally inactive).
    const double samplePeak=std::max(std::abs(z[0]),std::abs(z[1]));
    const double g=samplePeak*gain>ceiling?ceiling/samplePeak:gain;
    applied=g;return {z[0]*g,z[1]*g};
  }
  double reduction()const{return db(applied);}
  void deactivate(){active=false;}
};
class Engine {
  PeakGuard guard{};TruePeakGuard trueGuard{};
  EngineCore core{}, previous{}; double rate=48000;int count=0,remaining=0,total=1;
  Settings current{},pending{};bool queued=false;int outputPeakAlgorithm=0,outputPeakProtection=0;std::array<double,2> graphSignal{};
  unsigned changedModes(const Settings& p)const{unsigned mask=0;for(int b=0;b<count&&b<p.count;++b){const auto& a=current.band[b];const auto& z=p.band[b];if(a.source!=z.source||spectralActive(a)!=spectralActive(z))mask|=1u<<b;}return mask;}
public:
  void reset(double sr){rate=sr;guard.reset(sr);trueGuard.reset(sr);core.reset(sr);previous.reset(sr);count=remaining=0;queued=false;outputPeakAlgorithm=outputPeakProtection=0;}
  void set(Settings p){
    // The output limiter follows the host latency mode immediately, even
    // when a band-topology crossfade defers the other settings.
    if(outputPeakAlgorithm!=p.peakAlgorithm){guard.reset(rate);trueGuard.deactivate();}
    outputPeakAlgorithm=p.peakAlgorithm;outputPeakProtection=p.peakProtection;
    p.count=std::clamp(p.count,1,4);if(count&&!queued&&sameEngineSettings(current,p))return;const auto modes=changedModes(p);const bool layout=count&&count!=p.count;
    // A new topology during a fade is deferred, not allowed to interrupt it.
    // Latest settings win, including cancellation back to the current topology.
    if(remaining&&(layout||modes)){pending=p;queued=true;return;}
    queued=false;
    if(layout||modes){previous=core;if(layout)core.reset(rate);else for(int b=0;b<count;++b)if(modes&(1u<<b)){if(current.band[b].source!=p.band[b].source)core.clearDetectorMode(b);else if(p.band[b].source>=ExternalBand)core.clearSpectralMode(b);else core.clearInternalMode(b);}total=remaining=std::max(1,int(rate*.015));}
    current=p;count=p.count;core.set(p);}
  std::array<double,2> tick(double l,double r,double sl,double sr,bool sc,AnalysisSample* a=nullptr,bool visualMetrics=true){auto y=core.tick(l,r,sl,sr,sc,a,visualMetrics);graphSignal=core.compressionSignal();if(remaining){auto old=previous.tick(l,r,sl,sr,sc,nullptr,visualMetrics);auto oldGraph=previous.compressionSignal();const double t=1.-double(remaining--)/total;for(int i=0;i<2;++i){y[i]=old[i]+t*(y[i]-old[i]);graphSignal[i]=oldGraph[i]+t*(graphSignal[i]-oldGraph[i]);}if(!remaining&&queued){auto next=pending;set(next);}}if(outputPeakAlgorithm)return trueGuard.tick(y,outputPeakProtection);trueGuard.deactivate();return guard.tick(y,outputPeakProtection);}
  std::array<double,2> compressionSignal()const{return graphSignal;}
  int limiterAlgorithm()const{return outputPeakAlgorithm;}
  double peakReduction()const{return outputPeakAlgorithm?trueGuard.reduction():guard.reduction();}
  Quad makeupGains()const{return core.makeupGains();}
  Quad glueGains()const{return core.glueGains();}
  SpectralValues internalCenters()const{return core.internalCenters();}
  SpectralValues spectralGains()const{return core.spectralGains();}
  double focusReduction(int b)const{return core.focusReduction(b);}
  double focusDetector(int b)const{return core.focusDetector(b);}
  double detectorAmplitude(int b)const{return core.detectorAmplitude(b);}
  double reduction(int b)const{return core.reduction(b);}
  double effectiveReduction(int b)const{return core.effectiveReduction(b);}
};
// On-demand final-output comparison. Reference starts from a copy of the
// active engine and runs the same samples with ONLY the selected effect off.
// Normal rendering never runs a second engine. The reference settles before
// audition fades in; closing the UI/offline rendering returns to normal.
class EffectAudit {
  Engine reference{};int mode=0,remaining=0;double rate=48000.,blend=0.,pole10=0.,meterPole=0.,baseEnergy=0.,deltaEnergy=0.,refEnergy=0.,matchedGain=1.,refGain=1.,matchBlend=0.;
  std::array<double,2> lastMatch{1.,1.};
public:
  void reset(double sr){rate=sr;mode=remaining=0;blend=baseEnergy=deltaEnergy=refEnergy=0.;matchedGain=refGain=1.;matchBlend=0.;lastMatch={1.,1.};pole10=pole(10.,rate);meterPole=pole(250.,rate);}
  void begin(int requested,const Engine& actual,Settings s){
    requested=std::clamp(requested,0,6);
    const int family=requested>=5?5:requested;
    if(family&&family!=mode){reference=actual;mode=family;remaining=int(rate*.75);blend=baseEnergy=deltaEnergy=refEnergy=0.;matchedGain=refGain=1.;matchBlend=0.;lastMatch={1.,1.};}
    if(!requested&&blend==0.&&mode!=5){mode=remaining=0;return;}
    if(!mode)return;
    for(auto& b:s.band){if(mode==1)b.glue=0.;if(mode==2)b.autoMakeup=0.;if(mode==3)b.warmth=0.;if(mode==4)b.detail=0.;}if(mode==5){s.masterMix=0.;s.output=0.;s.peakProtection=0;}reference.set(s);
  }
  std::array<double,2> tick(int requested,const std::array<double,2>& y,double l,double r,double sl,double sr,bool sc){
    if(!mode)return y;
    const auto z=reference.tick(l,r,sl,sr,sc);const std::array<double,2> d{y[0]-z[0],y[1]-z[1]};
    if(remaining>0)--remaining;
    if(mode==5){
      const double a=.5*(y[0]*y[0]+y[1]*y[1]),b=.5*(z[0]*z[0]+z[1]*z[1]);
      baseEnergy=a+meterPole*(baseEnergy-a);refEnergy=b+meterPole*(refEnergy-b);
      // Attenuate only the louder path, never boost a quiet path or silence.
      // Freeze estimates at silence and cap attenuation at 24 dB.
      if(baseEnergy>1.e-10&&refEnergy>1.e-10){lastMatch={std::clamp(std::sqrt(refEnergy/baseEnergy),amp(-24.),1.),std::clamp(std::sqrt(baseEnergy/refEnergy),amp(-24.),1.)};}
      if(requested)matchedGain=lastMatch[0]+meterPole*(matchedGain-lastMatch[0]);refGain=lastMatch[1]+meterPole*(refGain-lastMatch[1]);
      // Blend smoothly between the reference and processed signal. On exit
      // restore the ordinary unattenuated output; never affect offline output.
      const double target=requested==6&&remaining==0?1.:0.;blend=target+pole10*(blend-target);
      const double mt=requested>=5&&remaining==0?1.:0.;matchBlend=mt+pole10*(matchBlend-mt);
      if(!requested&&blend<1.e-7&&matchBlend<1.e-7){mode=remaining=0;blend=0.;return y;}
      const double g=1.+matchBlend*(matchedGain-1.),rg=1.+matchBlend*(refGain-1.);
      return {(1.-blend)*g*y[0]+blend*rg*z[0],(1.-blend)*g*y[1]+blend*rg*z[1]};
    }
    const double target=requested==mode&&remaining==0?1.:0.;
    blend=target+pole10*(blend-target);
    if(remaining==0&&requested==mode){const double a=.5*(y[0]*y[0]+y[1]*y[1]),b=.5*(d[0]*d[0]+d[1]*d[1]);baseEnergy=a+meterPole*(baseEnergy-a);deltaEnergy=b+meterPole*(deltaEnergy-b);}
    if(!requested&&blend<1.e-7){mode=remaining=0;blend=0.;return y;}
    return {y[0]+blend*(d[0]-y[0]),y[1]+blend*(d[1]-y[1])};
  }
  int milliDb()const{if(mode==5)return remaining||baseEnergy<1.e-12||refEnergy<1.e-12?-120000:int(std::clamp(10000.*std::log10(baseEnergy/refEnergy),-120000.,120000.));return remaining||baseEnergy<1.e-12?-120000:int(std::clamp(10000.*std::log10(std::max(deltaEnergy/baseEnergy,1.e-12)),-120000.,12000.));}
};
// Instantaneous static gain target from the selected detector; actual gain
// reduction follows the attack/release envelope and is measured separately.
inline double previewReduction(double level,const Band& b,double master){return b.bypass?0.:db(1.+std::clamp(master,0.,1.)*std::clamp(b.mix,0.,1.)*(amp(curve(level,b.threshold,std::max(1.,b.ratio),b.knee,b.range))-1.));}
}
