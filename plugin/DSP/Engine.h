#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
namespace mb4 {
constexpr double maxFocusDepth=120., maxRange=120., minThreshold=-120.;
constexpr double defaultFocusThreshold=-48., defaultFocusRatio=8.;
constexpr double pi=3.14159265358979323846;
inline double amp(double db){return std::pow(10.,db/20.);}
inline double db(double a){return 20.*std::log10(std::max(a,1e-12));}
inline double pole(double ms,double sr){return std::exp(-1./(0.001*ms*sr));}
inline double curve(double level,double threshold,double ratio,double knee,double range){
  const double x=level-threshold, slope=1./ratio-1.;
  double g=0.; if(knee>0. && std::abs(x)<knee*.5) g=slope*(x+knee*.5)*(x+knee*.5)/(2.*knee);
  else if(x>0.) g=slope*x;
  return std::max(-range,g);
}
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
struct AnalysisSample { Quad mainPower{},sidePower{},sidePeak{},focusPeak{}; double mainPeak=0,fullSidePeak=0; Quad narrowPeak{},mainBandPeak{}; bool narrowMeasured=false,mainPeakMeasured=false; };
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
struct Band { double threshold=-18,ratio=1,attack=10,release=100,knee=6,makeup=0,range=24,mix=1; int source=InternalBand; bool rms=false,bypass=false,solo=false; bool spectral=false; double glue=0., autoMakeup=0., warmth=0.; bool focus=false,focusFlat=false; double focusHz=1000,focusQ=2,focusDepth=12,focusWidth=0,focusThreshold=defaultFocusThreshold,focusRatio=defaultFocusRatio; };
// Preserve the original 0..3 host parameter and gentle learned region.
// The top third opens a substantially stronger, adaptive manual compressor.
inline double glueUpper(double x){return std::clamp(x-2.,0.,1.);}
inline double glueLimit(double x){return std::clamp(x,0.,3.)+9.*glueUpper(x);}
inline double glueBudget(const Band& b){return b.spectral&&b.source==InternalBand&&b.ratio>1.?std::min(glueLimit(b.glue),std::max(0.,b.range)*.5):0.;}
inline double glueAdaptiveThreshold(double power){return std::clamp(10.*std::log10(std::max(power,1e-24))-10.,-85.,-20.);}
struct Settings { std::array<double,3> cross{120,800,4000}; std::array<Band,4> band{}; double output=0, masterMix=1; int audition=-1,count=4; };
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
// Slow, stereo-linked energy compensation. Estimate only active audio; no
// sample lookahead, no per-hit makeup, no feedback from the compensation.
// Amount is a fraction of measured dB loss; cap protects headroom.
struct AutoMakeupState {
  double input=0.,processed=0.,sumIn=0.,sumOut=0.,gain=1.,target=1.;
  double average=0.,rise=0.,fall=0.,manualRise=0.,manualFall=0.,manualLoss=0.; int samples=0,window=1,activeWindows=0;
  void prepare(double rate){window=std::max(1,int(rate*.020));average=pole(650.,rate/window);rise=pole(250.,rate);fall=pole(35.,rate);manualRise=pole(65.,rate);manualFall=pole(280.,rate);}
  void clearMeasurement(){input=processed=sumIn=sumOut=manualLoss=0.;samples=activeWindows=0;target=1.;}
  double tick(double dryL,double dryR,double wetL,double wetR,double manual,double amount,bool enabled,double maxDb=6.){
    if(!enabled){if(samples||activeWindows||target!=1.)clearMeasurement();gain=1.+fall*(gain-1.);if(gain<1.0000001)gain=1.;return gain;}
    const double trim=amp(-manual);wetL*=trim;wetR*=trim;
    sumIn+=.5*(dryL*dryL+dryR*dryR);sumOut+=.5*(wetL*wetL+wetR*wetR);
    if(++samples>=window){
      const double a=sumIn/samples,b=sumOut/samples;samples=0;sumIn=sumOut=0.;
      // Keep the estimate through rests. Ignore below -65 dBFS windows.
      const double upper=std::clamp((amount-.75)*4.,0.,1.);
      if(a>(upper>0.?3.162277660168379e-9:3.162277660168379e-7)&&std::isfinite(a)&&std::isfinite(b)){
        if(activeWindows<5){const double n=activeWindows+1.;input+=(a-input)/n;processed+=(b-processed)/n;}else{input=a+average*(input-a);processed=b+average*(processed-b);}
        activeWindows=std::min(activeWindows+1,1000);
        // A quieter/shorter heavily compressed passage should not vanish in
        // a long average of uncompressed transients. Track window loss in dB,
        // with a slow release to avoid chasing individual sidechain hits.
        const double instant=std::clamp(10.*std::log10(a/std::max(b,1e-24)),0.,maxDb);
        if(activeWindows==1)manualLoss=instant;
        else manualLoss+=(instant-manualLoss)*(instant>manualLoss?.18:.045);
        if(activeWindows>=5){const double loss=std::clamp(10.*std::log10(input/std::max(processed,1e-24)),0.,maxDb);const double recent=std::min({manualLoss,loss+.12,maxDb});target=amp((loss+upper*(recent-loss))*std::clamp(amount,0.,1.));}
      }
    }
    const double upper=std::clamp((amount-.75)*4.,0.,1.);const double time=rise+upper*((target>gain?manualRise:manualFall)-rise);gain=target+time*(gain-target);return gain;
  }
};
// Driven, stereo-symmetric soft limiting on the wet band. The clean
// signal stays phase-aligned; the filtered branch contributes only distortion.
// Separate mild and driven stages keep learned settings gentle while giving
// the top of the manual knob a genuinely stronger character.
struct WarmthState {
  std::array<double,2> low1{},low2{},low3{},low4{},power{},wetPower{},shapePower{},drivePower{};
  double amount=0.,alpha=0.,envelope=0.;
  void prepare(double rate){alpha=1.-std::exp(-2.*pi*std::min(10000.,rate*.13)/rate);envelope=pole(45.,rate);}
  void clear(){low1={};low2={};low3={};low4={};power={};wetPower={};shapePower={};drivePower={};amount=0.;}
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
    return amount*(mild+upper*(strong*safe-mild));
  }
};
struct BandState { double reduction=0,rmsPower=0,extraGlue=0,gluePower=0,glueAverage=0,blend=1,solo=1,makeup=0,history=0; int source=-1; bool rms=false; double attack=0,release=0,peakAttack=0,glueAttack=0,glueRelease=0; RecoveryTiming recovery{},peakRecovery{}; };
#include "Spectral.h"
struct FocusState {
  std::array<FocusFilter,2> main{},side{},recoveryProbe{};
  FlatFocus flat{},rounded{};double flatBlend=0,shapeBlend=0,span=0;
  double hz=1000,q=2,k=.5,a1=1,a2=0,a3=0,reduction=0,rms=0,blend=0,detector=0,effective=0;
  int countdown=0;bool initialized=false,external=false;
  void coefficients(double rate){k=1./q;const double g=std::tan(pi*hz/rate);a1=1./(1.+g*(g+k));a2=g*a1;a3=g*a2;}
};
class EngineCore {
  double sr=48000,smooth=0,rmsPole=0,glueAveragePole=0,output=0,masterMix=1; int countdown=0;
  Settings p{}; std::array<double,3> current{}; std::array<LR,3> filters{};
  std::array<Tree,2> main{},side{}; std::array<BandState,4> state{};
  std::array<FocusState,4> focus{}; std::array<AutoMakeupState,4> makeupMatch{}; std::array<WarmthState,4> warmth{}; SpectralBank spectral; InternalPeakBank internalPeaks;
  bool initialized=false, sideWasConnected=false;
  std::array<double,5> listen{1,0,0,0,0};
  Quad effective{}, detector{};
  void updateFilters(){for(int i=0;i<3;++i)filters[i].set(current[i],sr);}
public:
  void reset(double sampleRate){sr=std::max(8000.,sampleRate); smooth=pole(10,sr); rmsPole=pole(10,sr); glueAveragePole=pole(400,sr); main={};side={};state={};focus={};makeupMatch={};for(auto& m:makeupMatch)m.prepare(sr);warmth={};for(auto& w:warmth)w.prepare(sr);spectral.reset(sr);internalPeaks.reset(sr); initialized=false;sideWasConnected=false;countdown=0;listen={1,0,0,0,0};effective={};detector={};}
  void clearInternalMode(int band){auto& s=state[band];s.reduction=s.history=s.extraGlue=s.gluePower=s.glueAverage=0.;internalPeaks.clearBandReduction(band);makeupMatch[band].clearMeasurement();makeupMatch[band].gain=1.;}
  // New detector source must not inherit attenuation from a different signal.
  void clearSpectralMode(int band){clearInternalMode(band);spectral.clearBandReduction(band);}
  void clearDetectorMode(int band){clearSpectralMode(band);state[band].rmsPower=0.;focus[band]={};warmth[band].clear();}
  void set(Settings v){
    // Disjoint ranges in the wrapper; still enforce ordering and Nyquist here.
    v.cross[2]=std::clamp(v.cross[2],60.,sr*.45);
    v.cross[1]=std::clamp(v.cross[1],40.,v.cross[2]/1.1);
    v.cross[0]=std::clamp(v.cross[0],20.,v.cross[1]/1.1);
    v.count=std::clamp(v.count,1,4);if(v.audition>=v.count)v.audition=-1;
    p=v;
    for(int i=0;i<4;++i){auto& b=p.band[i]; auto& s=state[i]; s.attack=pole(std::max(.05,b.attack),sr);s.release=pole(std::max(1.,b.release),sr);s.glueAttack=pole(std::max(20.,b.attack),sr);s.glueRelease=pole(std::max(80.,b.release),sr);if(b.source<ExternalBand){const int hop=std::max(16,int(sr*.001));s.recovery.prepare(b.release,sr);s.peakRecovery.prepare(b.release,sr,hop);s.peakAttack=std::pow(s.attack,hop);}if(s.source!=b.source||s.rms!=b.rms){s.rmsPower=0;s.history=0;if(s.source!=b.source){makeupMatch[i].clearMeasurement();makeupMatch[i].gain=1.;warmth[i].clear();}s.source=b.source;s.rms=b.rms;}}
    if(!initialized){current=p.cross;updateFilters();output=p.output;masterMix=std::clamp(p.masterMix,0.,1.);bool any=false;for(int j=0;j<p.count;++j)any|=p.band[j].solo;for(int i=0;i<4;++i){state[i].blend=p.band[i].bypass?0:p.band[i].mix;state[i].solo=(!any||p.band[i].solo)?1:0;state[i].makeup=p.band[i].makeup;} listen={};listen[std::clamp(p.audition+1,0,4)]=1;initialized=true;}
  }
  std::array<double,2> tick(double l,double r,double sl,double srIn,bool sc,AnalysisSample* analysis=nullptr){
    if(!initialized)set(p);
    if(sc!=sideWasConnected){side={};spectral.clearSide();for(int i=0;i<4;++i){if(p.band[i].source>=ExternalBand)state[i].rmsPower=0;if(p.band[i].source>=ExternalBand){focus[i].side={};focus[i].rms=0;}}sideWasConnected=sc;}
    bool moving=false;
    for(int i=0;i<3;++i){if(current[i]!=p.cross[i]){moving=true; current[i]=p.cross[i]+smooth*(current[i]-p.cross[i]); if(std::abs(current[i]-p.cross[i])<1e-5)current[i]=p.cross[i];}}
    if(moving){if(--countdown<=0 || current==p.cross){updateFilters();countdown=16;}}
    const auto a=main[0].tick(l,filters,p.count), b=main[1].tick(r,filters,p.count);
    Quad c{},d{};if(sc){c=side[0].tick(sl,filters,p.count);d=side[1].tick(srIn,filters,p.count);}
    if(analysis){analysis->mainPeakMeasured=true;analysis->mainPeak=std::max(std::abs(l),std::abs(r));analysis->fullSidePeak=sc?std::max(std::abs(sl),std::abs(srIn)):0.;for(int i=0;i<4;++i){analysis->mainPower[i]=.5*(a[i]*a[i]+b[i]*b[i]);analysis->mainBandPeak[i]=std::max(std::abs(a[i]),std::abs(b[i]));analysis->sidePower[i]=.5*(c[i]*c[i]+d[i]*d[i]);analysis->sidePeak[i]=std::max(std::abs(c[i]),std::abs(d[i]));}}
    bool any=false;for(int j=0;j<p.count;++j)any|=p.band[j].solo;
    std::array<double,2> dry{}, wetOut{}, audition{};
    std::array<std::array<double,2>,4> spectralWet{};
    Quad focusDelta{};
    const int selected=std::clamp(p.audition+1,0,4);
    for(int j=0;j<5;++j){const double target=j==selected?1.:0.;listen[j]=target+smooth*(listen[j]-target);}
    const double wet=std::clamp(p.masterMix,0.,1.);
    masterMix=wet+smooth*(masterMix-wet);
    for(int i=0;i<p.count;++i){const auto& v=p.band[i];auto& s=state[i];double x=0,y=0;
      switch(v.source){case InternalFull:x=l;y=r;break;case ExternalBand:x=c[i];y=d[i];break;case ExternalFull:x=sc?sl:0;y=sc?srIn:0;break;default:x=a[i];y=b[i];break;}
      audition[0]+=x*listen[i+1];audition[1]+=y*listen[i+1];
      double power=std::max(x*x,y*y);s.rmsPower=power+rmsPole*(s.rmsPower-power);
      double level=v.rms?10.*std::log10(std::max(s.rmsPower,1e-24)):db(std::max(std::abs(x),std::abs(y)));
      detector[i]=v.rms?std::sqrt(std::max(s.rmsPower,0.)):std::max(std::abs(x),std::abs(y));
      double target=spectralActive(v)?0.:curve(level,v.threshold,std::max(1.,v.ratio),std::max(0.,v.knee),std::max(0.,v.range));
      const double glue=glueBudget(v),upperGlue=glueUpper(v.glue);
      if(upperGlue>0.){const double mp=std::max(a[i]*a[i],b[i]*b[i]);s.glueAverage=mp+glueAveragePole*(s.glueAverage-mp);}
      else s.glueAverage=0.;
      if(glue>0.){
        // Keep the previously calibrated gentle response for learned amounts.
        // At the manual upper end, progressively give glue its own lower knee
        // so it remains useful even when the peak threshold is set high.
        const double threshold=v.threshold+upperGlue*(glueAdaptiveThreshold(s.glueAverage)-v.threshold);
        const double ratio=std::min(1.6,std::max(1.,v.ratio));
        target=curve(10.*std::log10(std::max(s.rmsPower,1e-24)),threshold,ratio+upperGlue*(4.-ratio),std::max(8.,v.knee),glue);
      }
      if(v.source<ExternalBand)s.reduction=s.recovery.step(target,s.reduction,glue>0.?s.glueAttack:s.attack,s.history);
      else {const double t=target<s.reduction?s.attack:s.release;s.reduction=target+t*(s.reduction-target);}
      const double blend=v.bypass?0.:std::clamp(v.mix,0.,1.);s.blend=blend+smooth*(s.blend-blend);
      const double sol=(!any||v.solo)?1.:0.;s.solo=sol+smooth*(s.solo-sol);
      s.makeup=v.makeup+smooth*(s.makeup-v.makeup);
      // Both master paths use the same phase-compensated bands. Solo
      // remains an audition mask even with master mix at zero.
      effective[i]=db(1.+masterMix*s.blend*(amp(s.reduction)-1.));
      const double wetGain=amp(s.reduction+s.makeup);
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
        if(f.external!=external){f.side={};f.rms=0.;f.external=external;}
        const double fl=f.side[0].tick(external?(sc?sl:0.):l,f.a1,f.a2,f.a3,f.k),fr=f.side[1].tick(external?(sc?srIn:0.):r,f.a1,f.a2,f.a3,f.k);
        const double power=std::max(fl*fl,fr*fr);f.rms=power+rmsPole*(f.rms-power);
        f.detector=available?(v.rms?std::sqrt(std::max(0.,f.rms)):std::max(std::abs(fl),std::abs(fr))):0.;
        const double target=v.focus&&available?curve(db(f.detector),v.focusThreshold,std::max(1.,v.focusRatio),v.knee,std::clamp(v.focusDepth,0.,maxFocusDepth)):0.;
        const double t=target<f.reduction?s.attack:s.release;f.reduction=target+t*(f.reduction-target);
        const double enable=v.focus?1.:0.;f.blend=enable+smooth*(f.blend-enable);
        // Focus acts on the reconstructed wet signal, so adjacent crossover
        // contributions cannot fill in a deep notch. Owner mix/solo/bypass gate it.
        focusDelta[i]=s.blend*s.solo*f.blend*(amp(f.reduction)-1.);
        f.effective=db(1.+masterMix*focusDelta[i]);
      }else if(f.initialized){f={};}
      dry[0]+=a[i]*s.solo;dry[1]+=b[i]*s.solo;
      spectralWet[i]={a[i]*wetGain,b[i]*wetGain};
      wetOut[0]+=a[i]*gain*s.solo;wetOut[1]+=b[i]*gain*s.solo;
    }
    if(analysis)for(int i=0;i<4;++i)analysis->focusPeak[i]=i<p.count?focus[i].detector:0.;
    for(int i=p.count;i<4;++i){effective[i]=detector[i]=0;if(focus[i].initialized)focus[i]={};}
    const bool externalRunning=spectral.tick(spectralWet,p,current,state,sl,srIn,sc,masterMix,effective);
    const bool internalRunning=internalPeaks.tick(spectralWet,p,current,state,l,r,true,masterMix,effective);
    const bool spectralRunning=externalRunning||internalRunning;
    // Add only the spectral delta from the wet branch. This preserves the
    // original scalar-compression path bit-for-bit with spectral mode off.
    if(spectralRunning)for(int i=0;i<p.count;++i){const auto& s=state[i];const double g=amp(s.reduction+s.makeup),blend=s.blend*s.solo;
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
        const double upper=glueUpper(amount);
        const double mild=curve(level,-30.,1.6,12.,3.)*(amount/3.);
        const double strong=upper>0.?curve(level,glueAdaptiveThreshold(st.glueAverage),4.,10.,12.):mild;
        const double target=mild+upper*(strong-mild);
        const double t=target<st.extraGlue?st.glueAttack:st.glueRelease;
        st.extraGlue=target+t*(st.extraGlue-target);
        if(std::abs(st.extraGlue)<1e-8)st.extraGlue=0.;
        if(st.extraGlue!=0.){
          const double g=amp(st.extraGlue),blend=s.blend*s.solo;
          for(int ch=0;ch<2;++ch){wetOut[ch]+=spectralWet[i][ch]*(g-1.)*blend;spectralWet[i][ch]*=g;}
          // Report the combined effective attenuation without counting makeup.
          const double w=masterMix*s.blend;
          if(w>0.){const double base=std::clamp((amp(effective[i])-1.+w)/w,0.,1.);effective[i]=db(1.+w*(base*g-1.));}
        }
      }else st.gluePower=0.;
      const bool enabled=v.autoMakeup>0.&&!v.bypass&&v.mix>0.&&p.masterMix>0.;
      // A focus-only band can lose energy even at 1:1 ordinary ratio. At the
      // upper manual setting estimate the owner's focus loss from a separate
      // bell probe; never inject unfiltered audio around the final focus cut.
      // Keep previously learned recovery amounts (<=75%) on ordinary loss.
      auto measured=beforeGlue;
      auto& f=focus[i];
      const double focusRecovery=enabled&&v.focus&&f.initialized?std::clamp((v.autoMakeup-.75)*4.,0.,1.):0.;
      if(focusRecovery>0.)for(int ch=0;ch<2;++ch)measured[ch]+=f.recoveryProbe[ch].tick(measured[ch],f.a1,f.a2,f.a3,f.k)*focusDelta[i]*focusRecovery;
      else f.recoveryProbe={};
      if(enabled||m.gain!=1.||m.activeWindows||m.samples){
        const double g=m.tick(a[i],b[i],measured[0],measured[1],s.makeup,v.autoMakeup,enabled,6.+(v.source>=ExternalBand?6.:12.)*std::clamp((v.autoMakeup-.75)*4.,0.,1.));
        if(g!=1.){const double delta=(g-1.)*s.blend*s.solo;wetOut[0]+=spectralWet[i][0]*delta;wetOut[1]+=spectralWet[i][1]*delta;}}
      // Color only the wet signal, after makeup and before focus.
      // The dry signal, detector, makeup estimator and sidechain are untouched.
      auto& w=warmth[i];const double target=std::clamp(v.warmth,0.,1.);
      if(target>0.||w.amount>0.){
        w.amount=target+smooth*(w.amount-target);
        if(w.amount<1e-7)w.clear();else{
          const double blend=s.blend*s.solo;
          wetOut[0]+=w.tick(0,spectralWet[i][0]*m.gain)*blend;
          wetOut[1]+=w.tick(1,spectralWet[i][1]*m.gain)*blend;}}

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
    output=p.output+smooth*(output-p.output); const double g=amp(output);
    return {((dry[0]+masterMix*(wetOut[0]-dry[0]))*listen[0]+audition[0])*g,((dry[1]+masterMix*(wetOut[1]-dry[1]))*listen[0]+audition[1])*g};
  }
  Quad makeupGains()const{Quad g{};for(int b=0;b<p.count;++b)g[b]=db(makeupMatch[b].gain);return g;}
  Quad glueGains()const{Quad g{};for(int b=0;b<p.count;++b)g[b]=state[b].extraGlue+(p.band[b].source==InternalBand&&p.band[b].spectral?state[b].reduction:0.);return g;}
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
class Engine {
  EngineCore core{}, previous{}; double rate=48000;int count=0,remaining=0,total=1;
  Settings current{},pending{};bool queued=false;
  unsigned changedModes(const Settings& p)const{unsigned mask=0;for(int b=0;b<count&&b<p.count;++b){const auto& a=current.band[b];const auto& z=p.band[b];if(a.source!=z.source||spectralActive(a)!=spectralActive(z))mask|=1u<<b;}return mask;}
public:
  void reset(double sr){rate=sr;core.reset(sr);previous.reset(sr);count=remaining=0;queued=false;}
  void set(Settings p){p.count=std::clamp(p.count,1,4);const auto modes=changedModes(p);const bool layout=count&&count!=p.count;
    // A new topology during a fade is deferred, not allowed to interrupt it.
    // Latest settings win, including cancellation back to the current topology.
    if(remaining&&(layout||modes)){pending=p;queued=true;return;}
    queued=false;
    if(layout||modes){previous=core;if(layout)core.reset(rate);else for(int b=0;b<count;++b)if(modes&(1u<<b)){if(current.band[b].source!=p.band[b].source)core.clearDetectorMode(b);else if(p.band[b].source>=ExternalBand)core.clearSpectralMode(b);else core.clearInternalMode(b);}total=remaining=std::max(1,int(rate*.015));}
    current=p;count=p.count;core.set(p);}
  std::array<double,2> tick(double l,double r,double sl,double sr,bool sc,AnalysisSample* a=nullptr){auto y=core.tick(l,r,sl,sr,sc,a);if(remaining){auto old=previous.tick(l,r,sl,sr,sc);const double t=1.-double(remaining--)/total;for(int i=0;i<2;++i)y[i]=old[i]+t*(y[i]-old[i]);if(!remaining&&queued){auto next=pending;set(next);}}return y;}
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
  Engine reference{};int mode=0,remaining=0;double rate=48000.,blend=0.,pole10=0.,meterPole=0.,baseEnergy=0.,deltaEnergy=0.;
public:
  void reset(double sr){rate=sr;mode=remaining=0;blend=baseEnergy=deltaEnergy=0.;pole10=pole(10.,rate);meterPole=pole(250.,rate);}
  void begin(int requested,const Engine& actual,Settings s){
    requested=std::clamp(requested,0,3);
    if(requested&&requested!=mode){reference=actual;mode=requested;remaining=int(rate*.75);blend=baseEnergy=deltaEnergy=0.;}
    if(!requested&&blend==0.){mode=remaining=0;return;}
    if(!mode)return;
    for(auto& b:s.band){if(mode==1)b.glue=0.;if(mode==2)b.autoMakeup=0.;if(mode==3)b.warmth=0.;}reference.set(s);
  }
  std::array<double,2> tick(int requested,const std::array<double,2>& y,double l,double r,double sl,double sr,bool sc){
    if(!mode)return y;
    const auto z=reference.tick(l,r,sl,sr,sc);const std::array<double,2> d{y[0]-z[0],y[1]-z[1]};
    if(remaining>0)--remaining;
    const double target=requested==mode&&remaining==0?1.:0.;
    blend=target+pole10*(blend-target);
    if(remaining==0&&requested==mode){const double a=.5*(y[0]*y[0]+y[1]*y[1]),b=.5*(d[0]*d[0]+d[1]*d[1]);baseEnergy=a+meterPole*(baseEnergy-a);deltaEnergy=b+meterPole*(deltaEnergy-b);}
    if(!requested&&blend<1.e-7){mode=remaining=0;blend=0.;return y;}
    return {y[0]+blend*(d[0]-y[0]),y[1]+blend*(d[1]-y[1])};
  }
  int milliDb()const{return remaining||baseEnergy<1.e-12?-120000:int(std::clamp(10000.*std::log10(std::max(deltaEnergy/baseEnergy,1.e-12)),-120000.,12000.));}
};
// Instantaneous static gain target from the selected detector; actual gain
// reduction follows the attack/release envelope and is measured separately.
inline double previewReduction(double level,const Band& b,double master){return b.bypass?0.:db(1.+std::clamp(master,0.,1.)*std::clamp(b.mix,0.,1.)*(amp(curve(level,b.threshold,std::max(1.,b.ratio),b.knee,b.range))-1.));}
}
