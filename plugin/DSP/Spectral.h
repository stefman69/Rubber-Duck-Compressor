#pragma once
// Included within namespace mb4 after Band, Settings and the filter helpers.
// Eighth-octave internal centres; external retains R027 quarter-octave centres.
// Independent banks avoid mixed-mode cross-triggering.
constexpr int spectralCells=81;
using SpectralValues=std::array<float,spectralCells>;
inline double spectralHz(int i){return 20.*std::exp2(i*.125);}
inline bool spectralActive(const Band& b){return b.spectral&&b.source!=InternalFull;}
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
  int owner=0;bool detect=false;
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
template<bool Internal> class SpectralBankImpl {
  static constexpr int cellCount=Internal?spectralCells:(spectralCells+1)/2;
  std::array<SpectralCell,cellCount> cells{};
  double rate=48000, powerPole=0;int phase=0,valid=0;bool running=false;
  std::array<double,3> lastCross{};int lastCount=0;std::array<bool,4> active{};
  int hop=16;
  // For the internal bank, bound the combined static peaking-EQ loss, not
  // merely each individual cell. A cell's loss is monotone on either side
  // of its centre, so summing the larger endpoint loss on each subinterval
  // bounds the cascade everywhere in that interval. Centres are endpoints.
  std::array<double,Internal?2*cellCount-1:1> gridSin{},gridCos{};
  double capBand(int band,double range)const{
    std::array<int,cellCount> indices{};int n=0;double sum=0.;
    for(int i=0;i<valid;++i)if(cells[i].owner==band&&cells[i].reduction<0.){indices[n++]=i;sum-=cells[i].reduction;}
    if(sum<=range||!n)return 1.;if(range<=0.)return 0.;
    std::array<double,cellCount> a{},num{},previous{},previousUpper{};
    for(int j=0;j<n;++j){a[j]=amp(cells[indices[j]].reduction);num[j]=1./a[j]-a[j];}
    double maximum=0.,maximumUpper=0.;
    for(int k=2*indices[0];k<=2*indices[n-1];++k){double total=0.,totalUpper=0.;
      for(int j=0;j<n;++j){const auto& c=cells[indices[j]];const double u=(gridCos[k]-c.cosine)/(c.alpha*gridSin[k]),u2=u*u;
        const double loss=4.342944819032518*std::log1p(num[j]/(u2+a[j]));
        // For any smaller gain the loss per dB is bounded by the larger
        // of the current and small-signal loss per dB. This lets one pass
        // find a conservative scale, without iterative audio-thread work.
        const double upper=std::max(loss,-c.reduction/(1.+u2));
        total+=k==2*indices[0]?loss:std::max(loss,previous[j]);previous[j]=loss;
        totalUpper+=k==2*indices[0]?upper:std::max(upper,previousUpper[j]);previousUpper[j]=upper;}
      maximum=std::max(maximum,total);maximumUpper=std::max(maximumUpper,totalUpper);
    }
    return maximum<=range?1.:std::clamp(range/maximumUpper,0.,1.);
  }
  static double smoothstep(double v){v=std::clamp(v,0.,1.);return v*v*(3.-2.*v);}
public:
  void reset(double sr){rate=sr;hop=Internal?std::max(16,int(sr*.001)):16;phase=0;running=false;valid=0;lastCount=0;active={};powerPole=pole(10.,sr);cells={};for(int i=0;i<cellCount;++i){const double f=spectralHz(i*(Internal?1:2));if(f>=sr*.45)break;cells[i].configure(f,sr);++valid;}if constexpr(Internal)for(int k=0;k<2*valid-1;++k){const double w=2.*pi*20.*std::exp2(k*.0625)/sr;gridSin[k]=std::sin(w);gridCos[k]=std::cos(w);}}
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
      const bool needed=active[c.owner]||active[cells[std::max(0,i-3)].owner]||active[cells[std::min(valid-1,i+3)].owner];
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
      for(int i=0;i<valid;++i){auto& c=cells[i];const auto& b=p.band[c.owner];const auto& s=state[c.owner];
        double target=0.;if(sc&&active[c.owner]&&c.level>1e-10){
          // Reject sidelobes against nearby cells even across band boundaries.
          double strongest=c.level;
          for(int j=std::max(0,i-(Internal?3:5));j<=std::min(valid-1,i+(Internal?3:5));++j)strongest=std::max(strongest,cells[j].level);
          const double relative=db(c.level/strongest);
          // Internal narrows leakage rejection; external is unchanged.
          const double weight=Internal?smoothstep((relative+11.)/9.):smoothstep((relative+19.)/11.);
          target=curve(db(c.level),b.threshold,std::max(1.,b.ratio),b.knee,b.range)*weight;
        }
        const double time=target<c.reduction?s.attack:s.release;
        c.reduction=target+std::pow(time,hop)*(c.reduction-target);
        if(std::abs(c.reduction)<.0001)c.reduction=0.;
      }
      Quad scales{1.,1.,1.,1.};
      if constexpr(Internal)for(int b=0;b<p.count;++b)scales[b]=capBand(b,std::max(0.,p.band[b].range));
      for(int i=0;i<valid;++i){auto& c=cells[i];
        // Per-band wet/dry mix and solo/bypass are applied by EngineCore.
        c.updateEQ(c.reduction*scales[c.owner]);tail|=std::abs(c.applied)>.0005;
      }
      if(!enabled&&!tail){for(int i=0;i<valid;++i){auto& c=cells[i];c.audio={};c.detector={};c.reduction=c.applied=c.peak=c.power=c.level=0.;c.eq={};}running=false;return false;}
    }
    Quad deepest{};
    for(int i=0;i<valid;++i){auto& c=cells[i];if(std::abs(c.applied)>.0005){for(int ch=0;ch<2;++ch)wet[c.owner][ch]=c.audio[ch].tick(wet[c.owner][ch],c.eq);deepest[c.owner]=std::min(deepest[c.owner],c.applied);}else c.audio={};}
    for(int b=0;b<p.count;++b)if(deepest[b]<0.)effective[b]=std::min(effective[b],db(1.+master*state[b].blend*state[b].solo*(amp(deepest[b])-1.)));
    return true;
  }
  SpectralValues gains()const{SpectralValues g{};for(int i=0;i<valid;++i)g[i*(Internal?1:2)]=float(cells[i].applied);return g;}
};
using SpectralBank=SpectralBankImpl<false>;
using InternalPeakBank=SpectralBankImpl<true>;
