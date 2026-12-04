#pragma once
// Included within namespace mb4 after Band, Settings and the filter helpers.
// Sixteenth-octave internal centres; external retains R027 quarter-octave centres.
// Independent banks avoid mixed-mode cross-triggering.
constexpr int spectralCells=161;
using SpectralValues=std::array<float,spectralCells>;
inline double spectralHz(int i){return 20.*std::exp2(i*.0625);}
inline bool spectralActive(const Band& b){return b.spectral&&b.source!=InternalFull;}
// Magnitude of one applied peaking filter. Used by the UI prediction only.
constexpr double internalPeakQ=18.;
inline double spectralResponse(double f,double center,double cut,double rate,bool internal=false){
  if(cut==0.||center<=0.||center>=rate*.45||f<=0.||f>=rate*.5)return 0.;
  const double w=2.*pi*f/rate,w0=2.*pi*center/rate;
  const double u=(std::cos(w)-std::cos(w0))/(std::sin(w0)/(2.*(internal?internalPeakQ:6.5))*std::sin(w));
  const double a=std::pow(10.,cut/20.);
  return internal?10.*std::log10((u*u+a*a)/(u*u+1.)):10.*std::log10((u*u+a)/(u*u+1./a));
}
struct SpectralCell {
  double hz=0, center=0, sine=0,cosine=0, alpha=0, peak=0,power=0,level=0, reduction=0, applied=0, peakDecay=0;
  Coeff detectorCoeff{},eq{};
  std::array<std::array<Biquad,2>,2> detector{};
  std::array<Biquad,2> audio{};
  int owner=0;bool detect=false;
  void configure(double f,double sr,bool internal){
    hz=center=f;const double w=2.*pi*f/sr;sine=std::sin(w);cosine=std::cos(w);
    const double a=sine/(2.*(internal?14.:5.5)),n=1./(1.+a);
    detectorCoeff={a*n,0.,-a*n,-2.*cosine*n,(1.-a)*n};
    alpha=sine/(2.*(internal?internalPeakQ:6.5));peakDecay=pole(std::clamp(1000./f,5.,60.),sr);
  }
  void updateEQ(double dbGain,bool internal=false,double nextCenter=0.,double sr=48000.){
    bool moved=false;
    if(internal&&nextCenter>0.&&nextCenter!=center){
      center=nextCenter;const double w=2.*pi*center/sr;cosine=std::cos(w);alpha=std::sin(w)/(2.*internalPeakQ);moved=true;
    }
    if(std::abs(dbGain-applied)<.0005&&!moved)return;
    if(internal){
      // Fixed pole bandwidth: deep cuts do not widen their shoulders.
      // The zeros move toward the unit circle as gain approaches zero.
      applied=dbGain;const double g=amp(dbGain),n=1./(1.+alpha);
      eq={(1.+alpha*g)*n,-2.*cosine*n,(1.-alpha*g)*n,-2.*cosine*n,(1.-alpha)*n};return;
    }
    applied=dbGain;const double a=std::pow(10.,dbGain/40.),n=1./(1.+alpha/a);
    eq={(1.+alpha*a)*n,-2.*cosine*n,(1.-alpha*a)*n,-2.*cosine*n,(1.-alpha/a)*n};
  }
};
template<bool Internal> class SpectralBankImpl {
  static constexpr int cellCount=Internal?spectralCells:(spectralCells+3)/4;
  std::array<SpectralCell,cellCount> cells{};
  double rate=48000, powerPole=0;int phase=0,valid=0;bool running=false;
  std::array<double,3> lastCross{};int lastCount=0;std::array<bool,4> active{};
  int hop=16;
  // Bound the cascade at every frequency using the monotonic skirts of
  // each fixed-bandwidth notch. Subintervals are defined by actual centres;
  // each filter's greatest loss lies at one endpoint (or its centre).
  double capBand(int band,double range,const std::array<double,cellCount>& centers)const{
    std::array<int,cellCount> ids{};int n=0;double sum=0.;
    for(int i=0;i<valid;++i)if(cells[i].owner==band&&cells[i].reduction<0.){ids[n++]=i;sum-=cells[i].reduction;}
    if(sum<=range||!n)return 1.;if(range<=0.)return 0.;
    // A fixed-Q notch's loss/dB is greatest as attenuation approaches zero.
    // Bound each filter's loss for any smaller gain using this derivative.
    std::array<double,cellCount> coss{},alpha{},prevUpper{};
    for(int j=0;j<n;++j){const double w=2.*pi*centers[ids[j]]/rate;coss[j]=std::cos(w);alpha[j]=std::sin(w)/(2.*internalPeakQ);}
    double maximumUpper=0.;
    for(int k=0;k<2*n-1;++k){const double f=k%2?std::sqrt(centers[ids[k/2]]*centers[ids[k/2+1]]):centers[ids[k/2]];
      const double w=2.*pi*f/rate,si=std::sin(w),co=std::cos(w);double upper=0.;
      for(int j=0;j<n;++j){const auto& c=cells[ids[j]];const double u=(co-coss[j])/(alpha[j]*si);
        const double bound=-c.reduction/(1.+u*u);
        upper+=k?std::max(prevUpper[j],bound):bound;prevUpper[j]=bound;}
      maximumUpper=std::max(maximumUpper,upper);
    }
    return maximumUpper<=range?1.:std::clamp(range/maximumUpper,0.,1.);
  }
  static double smoothstep(double v){v=std::clamp(v,0.,1.);return v*v*(3.-2.*v);}
public:
  void reset(double sr){rate=sr;hop=Internal?std::max(16,int(sr*.001)):16;phase=0;running=false;valid=0;lastCount=0;active={};powerPole=pole(10.,sr);cells={};for(int i=0;i<cellCount;++i){const double f=spectralHz(i*(Internal?1:4));if(f>=sr*.45)break;cells[i].configure(f,sr,Internal);++valid;}}
  void clearSide(){for(int i=0;i<valid;++i){auto& c=cells[i];c.detector={};c.peak=c.power=c.level=0.;}}
  // Process each owning band before wet/dry mixing. The dry path stays exact.
  // Each cell uses its owner's ordinary threshold, ratio, knee and time constants.
  // A relative floor rejects off-frequency detector leakage without normalising
  // away the actual sidechain amplitude. Multiple simultaneous peaks are allowed.
  bool tick(std::array<std::array<double,2>,4>& wet,const Settings& p,const std::array<double,3>& cross,
            const std::array<BandState,4>& state,double sl,double sr,bool sc,double master,Quad& effective){
    bool enabled=false;for(int b=0;b<4;++b){active[b]=b<p.count&&spectralActive(p.band[b])&&(Internal?p.band[b].source==InternalBand:p.band[b].source>=ExternalBand);if constexpr(Internal)active[b]=active[b]&&p.band[b].ratio>1.&&p.band[b].range>0.;enabled|=active[b];}
    if(!enabled&&!running)return false;
    if(!running){phase=0;running=true;lastCount=0;}
    // Crossovers are already smoothed by EngineCore. Map at control rate,
    // not on every sample. Clear old owners to prevent stale filter histories.
    if(!phase&&(lastCount!=p.count||lastCross!=cross)){
      lastCount=p.count;lastCross=cross;
      for(int i=0;i<valid;++i){auto& c=cells[i];const int owner=bandAt(c.hz,cross,p.count);
        if(owner!=c.owner){c.audio={};c.reduction=c.applied=0.;c.eq={};c.owner=owner;}}
    }
    if constexpr(Internal)if(!phase){for(int i=0;i<valid;++i){auto& c=cells[i];
      const bool needed=active[c.owner]||active[cells[std::max(0,i-6)].owner]||active[cells[std::min(valid-1,i+6)].owner];
      if(c.detect&&!needed){c.detector={};c.peak=c.power=c.level=0.;}c.detect=needed;}}
    for(int i=0;i<valid;++i){auto& c=cells[i];
      if constexpr(Internal)if(!c.detect)continue;
      if(!enabled){c.peak=c.power=c.level=0.;continue;}
      double v[2]={sc?sl:0.,sc?sr:0.};
      for(int ch=0;ch<2;++ch)for(auto& f:c.detector[ch])v[ch]=f.tick(v[ch],c.detectorCoeff);
      const double peak=std::max(std::abs(v[0]),std::abs(v[1])),power=peak*peak;
      c.power=power+powerPole*(c.power-power);c.peak=std::max(c.peak*c.peakDecay,peak);
    }
    if(++phase>=hop){phase=0;
      for(int i=0;i<valid;++i){auto& c=cells[i];c.level=p.band[c.owner].rms?std::sqrt(std::max(0.,c.power)):c.peak;}
      bool tail=false;
      std::array<double,cellCount> centers{};
      for(int i=0;i<valid;++i){auto& c=cells[i];const auto& b=p.band[c.owner];const auto& s=state[c.owner];
        centers[i]=c.center;double target=0.;if(sc&&active[c.owner]&&c.level>1e-10){
          // Reject sidelobes against nearby cells even across band boundaries.
          double strongest=c.level;
          for(int j=std::max(0,i-(Internal?6:5));j<=std::min(valid-1,i+(Internal?6:5));++j)strongest=std::max(strongest,cells[j].level);
          const double relative=db(c.level/strongest);
          // Internal narrows leakage rejection; external is unchanged.
          const double weight=Internal?smoothstep((relative+8.)/6.):smoothstep((relative+19.)/11.);
          target=curve(db(c.level),b.threshold,std::max(1.,b.ratio),b.knee,b.range)*weight;
          if constexpr(Internal){
            // Only local maxima get a cut; neighbouring detector bins are
            // evidence of the same peak, not extra compression targets.
            const double left=i?cells[i-1].level:0.,right=i+1<valid?cells[i+1].level:0.;
            if(c.level<left||c.level<=right)target=0.;
            else {
              // Quadratic fit of reciprocal detector amplitude in log-frequency gives a centre
              // between fixed detector bins without another FFT or buffer.
              const double a=c.level/std::max(left,1e-12),z=c.level/std::max(right,1e-12),den=a-2.+z;
              const double offset=i&&i+1<valid&&den>.0001?std::clamp(.5*(a-z)/den,-.499,.499):0.;
              const double desired=std::min(rate*.449999,c.hz*std::exp2(offset*.0625));
              const double t=std::exp(-double(hop)/(rate*.012));
              centers[i]=c.reduction==0.?desired:desired+t*(c.center-desired);
              const double level=db(c.level/std::max(.5,1.-.25*(a-z)*offset));
              target=curve(level,b.threshold,std::max(1.,b.ratio),b.knee,b.range)*weight;
            }
          }
        }
        const double time=target<c.reduction?s.attack:s.release;
        c.reduction=target+std::pow(time,hop)*(c.reduction-target);
        if(std::abs(c.reduction)<.0001)c.reduction=0.;
      }
      Quad scales{1.,1.,1.,1.};
      if constexpr(Internal)for(int b=0;b<p.count;++b)scales[b]=capBand(b,std::max(0.,p.band[b].range),centers);
      for(int i=0;i<valid;++i){auto& c=cells[i];
        // Per-band wet/dry mix and solo/bypass are applied by EngineCore.
        c.updateEQ(c.reduction*scales[c.owner],Internal,centers[i],rate);tail|=std::abs(c.applied)>.0005;
      }
      if(!enabled&&!tail){for(int i=0;i<valid;++i){auto& c=cells[i];c.audio={};c.detector={};c.reduction=c.applied=c.peak=c.power=c.level=0.;c.eq={};}running=false;return false;}
    }
    Quad deepest{};
    for(int i=0;i<valid;++i){auto& c=cells[i];if(std::abs(c.applied)>.0005){for(int ch=0;ch<2;++ch)wet[c.owner][ch]=c.audio[ch].tick(wet[c.owner][ch],c.eq);deepest[c.owner]=std::min(deepest[c.owner],c.applied);}else c.audio={};}
    for(int b=0;b<p.count;++b)if(deepest[b]<0.)effective[b]=std::min(effective[b],db(1.+master*state[b].blend*state[b].solo*(amp(deepest[b])-1.)));
    return true;
  }
  SpectralValues centers()const{SpectralValues g{};for(int i=0;i<valid;++i)g[i*(Internal?1:4)]=float(cells[i].center);return g;}
  SpectralValues gains()const{SpectralValues g{};for(int i=0;i<valid;++i)g[i*(Internal?1:4)]=float(cells[i].applied);return g;}
};
using SpectralBank=SpectralBankImpl<false>;
using InternalPeakBank=SpectralBankImpl<true>;
