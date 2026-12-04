#pragma once
// Included within namespace mb4 after Band, Settings and the filter helpers.
// Quarter-octave centres; no FFT, lookahead, allocations, or GUI dependency.
constexpr int spectralCells=41;
using SpectralValues=std::array<float,spectralCells>;
inline double spectralHz(int i){return 20.*std::exp2(i*.25);}
inline bool spectralActive(const Band& b){return b.spectral&&b.source>=ExternalBand;}
// Magnitude of one applied peaking filter. Used by the UI prediction only.
inline double spectralResponse(double f,double center,double cut,double rate){
  if(cut==0.||center>=rate*.45||f<=0.||f>=rate*.5)return 0.;
  const double w=2.*pi*f/rate,w0=2.*pi*center/rate;
  const double u=(std::cos(w)-std::cos(w0))/(std::sin(w0)/(2.*6.5)*std::sin(w));
  const double a=std::pow(10.,cut/20.);
  return 10.*std::log10((u*u+a)/(u*u+1./a));
}
struct SpectralCell {
  double hz=0, sine=0,cosine=0, alpha=0, peak=0,power=0,level=0, reduction=0, applied=0, peakDecay=0;
  Coeff detectorCoeff{},eq{};
  std::array<std::array<Biquad,2>,2> detector{};
  std::array<Biquad,2> audio{};
  int owner=0;
  void configure(double f,double sr){
    hz=f;const double w=2.*pi*f/sr;sine=std::sin(w);cosine=std::cos(w);
    const double a=sine/(2.*5.5),n=1./(1.+a);
    detectorCoeff={a*n,0.,-a*n,-2.*cosine*n,(1.-a)*n};
    alpha=sine/(2.*6.5);peakDecay=pole(std::clamp(1000./f,5.,60.),sr);
  }
  void updateEQ(double dbGain){
    if(std::abs(dbGain-applied)<.0005)return;
    applied=dbGain;const double a=std::pow(10.,dbGain/40.),n=1./(1.+alpha/a);
    eq={(1.+alpha*a)*n,-2.*cosine*n,(1.-alpha*a)*n,-2.*cosine*n,(1.-alpha/a)*n};
  }
};
class SpectralBank {
  std::array<SpectralCell,spectralCells> cells{};
  double rate=48000, powerPole=0;int phase=0,valid=0;bool running=false;
  std::array<double,3> lastCross{};int lastCount=0;std::array<bool,4> active{};
  static constexpr int hop=16;
  static double smoothstep(double v){v=std::clamp(v,0.,1.);return v*v*(3.-2.*v);}
public:
  void reset(double sr){rate=sr;phase=0;running=false;valid=0;lastCount=0;active={};powerPole=pole(10.,sr);cells={};for(int i=0;i<spectralCells;++i){const double f=spectralHz(i);if(f>=sr*.45)break;cells[i].configure(f,sr);++valid;}}
  void clearSide(){for(int i=0;i<valid;++i){auto& c=cells[i];c.detector={};c.peak=c.power=c.level=0.;}}
  // Process each owning band before wet/dry mixing. The dry path stays exact.
  // Each cell uses its owner's ordinary threshold, ratio, knee and time constants.
  // A relative floor rejects off-frequency detector leakage without normalising
  // away the actual sidechain amplitude. Multiple simultaneous peaks are allowed.
  bool tick(std::array<std::array<double,2>,4>& wet,const Settings& p,const std::array<double,3>& cross,
            const std::array<BandState,4>& state,double sl,double sr,bool sc,double master,Quad& effective){
    bool enabled=false;for(int b=0;b<4;++b){active[b]=b<p.count&&spectralActive(p.band[b]);enabled|=active[b];}
    if(!enabled&&!running)return false;
    if(!running){phase=0;running=true;lastCount=0;}
    // Crossovers are already smoothed by EngineCore. Map at control rate,
    // not on every sample. Clear old owners to prevent stale filter histories.
    if(!phase&&(lastCount!=p.count||lastCross!=cross)){
      lastCount=p.count;lastCross=cross;
      for(int i=0;i<valid;++i){auto& c=cells[i];const int owner=bandAt(c.hz,cross,p.count);
        if(owner!=c.owner){c.audio={};c.reduction=c.applied=0.;c.eq={};c.owner=owner;}}
    }
    for(int i=0;i<valid;++i){auto& c=cells[i];
      if(!enabled){c.peak=c.power=c.level=0.;continue;}
      double v[2]={sc?sl:0.,sc?sr:0.};
      for(int ch=0;ch<2;++ch)for(auto& f:c.detector[ch])v[ch]=f.tick(v[ch],c.detectorCoeff);
      const double power=std::max(v[0]*v[0],v[1]*v[1]);
      c.power=power+powerPole*(c.power-power);c.peak=std::max(c.peak*c.peakDecay,std::sqrt(power));
    }
    if(++phase>=hop){phase=0;
      for(int i=0;i<valid;++i){auto& c=cells[i];c.level=p.band[c.owner].rms?std::sqrt(std::max(0.,c.power)):c.peak;}
      bool tail=false;
      for(int i=0;i<valid;++i){auto& c=cells[i];const auto& b=p.band[c.owner];const auto& s=state[c.owner];
        double target=0.;if(sc&&active[c.owner]&&c.level>1e-10){
          // Reject sidelobes against nearby cells even across band boundaries.
          double strongest=c.level;
          for(int j=std::max(0,i-5);j<=std::min(valid-1,i+5);++j)strongest=std::max(strongest,cells[j].level);
          const double relative=db(c.level/strongest);
          const double weight=smoothstep((relative+19.)/11.);
          target=curve(db(c.level),b.threshold,std::max(1.,b.ratio),b.knee,b.range)*weight;
        }
        const double time=target<c.reduction?s.attack:s.release;
        c.reduction=target+std::pow(time,hop)*(c.reduction-target);
        if(std::abs(c.reduction)<.0001)c.reduction=0.;
        // Per-band wet/dry mix and solo/bypass are applied by EngineCore.
        const double gain=c.reduction;
        c.updateEQ(gain);tail|=std::abs(c.applied)>.0005;
      }
      if(!enabled&&!tail){for(int i=0;i<valid;++i){auto& c=cells[i];c.audio={};c.detector={};c.reduction=c.applied=c.peak=c.power=c.level=0.;c.eq={};}running=false;return false;}
    }
    Quad deepest{};
    for(int i=0;i<valid;++i){auto& c=cells[i];if(std::abs(c.applied)>.0005){for(int ch=0;ch<2;++ch)wet[c.owner][ch]=c.audio[ch].tick(wet[c.owner][ch],c.eq);deepest[c.owner]=std::min(deepest[c.owner],c.applied);}else c.audio={};}
    for(int b=0;b<p.count;++b)if(deepest[b]<0.)effective[b]=std::min(effective[b],db(1.+master*state[b].blend*state[b].solo*(amp(deepest[b])-1.)));
    return true;
  }
  SpectralValues gains()const{SpectralValues g{};for(int i=0;i<valid;++i)g[i]=float(cells[i].applied);return g;}
};
