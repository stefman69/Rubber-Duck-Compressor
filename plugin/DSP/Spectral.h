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
  double recoveryHistory=0.,audioGain=1.,targetGain=1.;
  std::array<std::array<Biquad,2>,2> detector{};
  std::array<Biquad,2> audio{};
  std::array<FocusFilter,2> externalAudio{};double externalG=0.;
  std::array<std::array<Biquad,2>,2> mainDetector{};double mainPeak=0.;
  int owner=0;bool detect=false;
  void configure(double f,double sr,bool internal){
    hz=center=f;const double w=2.*pi*f/sr;sine=std::sin(w);cosine=std::cos(w);externalG=std::tan(w*.5);
    const double a=sine/(2.*(internal?14.:5.5)),n=1./(1.+a);
    detectorCoeff={a*n,0.,-a*n,-2.*cosine*n,(1.-a)*n};
    alpha=sine/(2.*(internal?internalPeakQ:6.5));if(internal){const double n=1./(1.+alpha);eq={alpha*n,0.,-alpha*n,-2.*cosine*n,(1.-alpha)*n};}peakDecay=pole(std::clamp(1000./f,5.,60.),sr);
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
      applied=dbGain;targetGain=amp(dbGain);const double n=1./(1.+alpha);
      // Keep filter state independent of the changing gain. The transfer
      // function is identical to the fixed-pole notch at steady gain.
      eq={alpha*n,0.,-alpha*n,-2.*cosine*n,(1.-alpha)*n};return;
    }
    // Same steady-state peaking response as the original RBJ filter.
    // The audio path now uses a TPT integrator, with smoothly changing
    // damping and mix instead of replacing recursive coefficients at a hop.
    applied=dbGain;targetGain=amp(dbGain);
  }
};
// Shared local-maximum interpolation: the production detector and learning
// probe must use the same amplitude correction and boundary convention.
struct LocalPeak { double offset=0., amplitude=0.; };
inline LocalPeak internalLocalPeak(double level,double left,double right,bool interior){
  if(level<=1e-10||level<left||level<=right)return {};
  const double a=level/std::max(left,1e-12),z=level/std::max(right,1e-12),den=a-2.+z;
  const double offset=interior&&den>.0001?std::clamp(.5*(a-z)/den,-.499,.499):0.;
  return {offset,level/std::max(.5,1.-.25*(a-z)*offset)};
}
// Detector-only replica, used exclusively in the separate learning engine.
// Same coefficients, peak hold, hop and local-maximum interpolation. No EQ,
// gain calculation, allocation or locking. Only peak mode (auto selects Peak).
class InternalDetectorProbe {
  // Only the detector's hot state: no EQ, audio filter, recovery or gain data.
  struct Cell { Coeff coeff{}; std::array<std::array<Biquad,2>,2> detector{}; double hz=0.,peak=0.,decay=0.; int owner=0; };
  std::array<Cell,spectralCells> cells{};
  int valid=0,hop=48,phase=0,count=0;
  std::array<double,3> cross{}; Quad held{},lower{};
public:
  void reset(double sr){valid=phase=count=0;held={};lower={};hop=std::max(16,int(sr*.001));for(int i=0;i<spectralCells;++i){const double f=spectralHz(i);if(f>=sr*.45)break;SpectralCell reference;reference.configure(f,sr,true);auto& c=cells[i];c={};c.hz=f;c.coeff=reference.detectorCoeff;c.decay=reference.peakDecay;++valid;}}
  Quad tick(double l,double r,const std::array<double,3>& x,int n){
    if(count!=n||cross!=x){count=n;cross=x;phase=0;held={};lower={};for(int i=0;i<valid;++i){auto& c=cells[i];c.owner=bandAt(c.hz,x,n);c.detector={};c.peak=0.;}}
    for(int i=0;i<valid;++i){auto& c=cells[i];double v[2]={l,r};for(int ch=0;ch<2;++ch)for(auto& f:c.detector[ch])v[ch]=f.tick(v[ch],c.coeff);c.peak=std::max(c.peak*c.decay,std::max(std::abs(v[0]),std::abs(v[1])));}
    if(++phase>=hop){phase=0;held={};lower={};std::array<double,spectralCells> accepted{};const double fullWeight=amp(-2.);for(int i=0;i<valid;++i){const auto& c=cells[i];const auto p=internalLocalPeak(c.peak,i?cells[i-1].peak:0.,i+1<valid?cells[i+1].peak:0.,i&&i+1<valid);if(p.amplitude==0.)continue;double strongest=c.peak;for(int j=std::max(0,i-6);j<=std::min(valid-1,i+6);++j)strongest=std::max(strongest,cells[j].peak);
      if(c.peak>=strongest*fullWeight){held[c.owner]=std::max(held[c.owner],p.amplitude);accepted[i]=p.amplitude;}}
      // Weak but real local maxima, in the same detector domain as the live bank.
      // Reject leakage/silence below the band's strongest peak by 36 dB.
      for(int i=0;i<valid;++i){const auto& c=cells[i];const double v=accepted[i];
        if(v<std::max(amp(-75.),held[c.owner]*amp(-36.)))continue;
        if(lower[c.owner]==0.||v<lower[c.owner])lower[c.owner]=v;}}

    return held;
  }
  Quad lowerPeaks()const{return lower;}
};
template<bool Internal> class SpectralBankImpl {
  static constexpr int cellCount=Internal?spectralCells:(spectralCells+3)/4;
  std::array<SpectralCell,cellCount> cells{};
  double rate=48000, powerPole=0,gainSmooth=0;int phase=0,valid=0;bool running=false;
  std::array<double,3> lastCross{};int lastCount=0;std::array<bool,4> active{};
  int hop=16;
  // A very deep narrow moving notch can turn pitch vibrato into tremolo.
  // Detect continuous movement of the dominant local peak (not jumps
  // between distinct notes/partials), then stabilize only its local notch.
  struct Motion { double center=0.,average=0.,travel=0.,mix=0.,targetMix=0.,gainDb=0.,targetDb=0.,history=0.; double a1=1.,a2=0.,a3=0.,k=0.,flat=0.; std::array<std::array<FocusFilter,3>,2> filter{}; };
  static constexpr int motionTracks=8;
  std::array<std::array<Motion,motionTracks>,4> motion{}; double motionAverage=0.,motionTravel=0.,motionBlend=0.,motionDepth=0.;

  // Bound the cascade at every frequency using the monotonic skirts of
  // each fixed-bandwidth notch. Subintervals are defined by actual centres;
  // each filter's greatest loss lies at one endpoint (or its centre).
  double capBand(int band,double range,const std::array<double,cellCount>& centers)const{
    std::array<int,cellCount> ids{};int n=0;double sum=0.;
    for(int i=0;i<valid;++i)if(cells[i].owner==band&&cells[i].reduction<0.){ids[n++]=i;sum-=cells[i].reduction;}
    if(sum<=range||!n)return 1.;if(range<=0.)return 0.;
    // A fixed-Q notch's loss/dB is greatest as attenuation approaches zero.
    // Bound each filter's loss for any smaller gain using this derivative.
    std::array<double,cellCount> coss{},alpha{},prevUpper{},a{};
    for(int j=0;j<n;++j){const double w=2.*pi*centers[ids[j]]/rate;coss[j]=std::cos(w);alpha[j]=std::sin(w)/(2.*(Internal?internalPeakQ:6.5));if constexpr(!Internal)a[j]=amp(cells[ids[j]].reduction);}
    double maximumUpper=0.;
    for(int k=0;k<2*n-1;++k){const double f=k%2?std::sqrt(centers[ids[k/2]]*centers[ids[k/2+1]]):centers[ids[k/2]];
      const double w=2.*pi*f/rate,si=std::sin(w),co=std::cos(w);double upper=0.;
      for(int j=0;j<n;++j){const auto& c=cells[ids[j]];const double u=(co-coss[j])/(alpha[j]*si);
        const double u2=u*u;
        double slope=1./(1.+u2);
        if constexpr(!Internal){
          // Bound the external peaking EQ loss derivative at both endpoints
          // of the depth interval; it is monotonic for fixed frequency.
          slope=std::max(slope,.5*(a[j]/(u2+a[j])+1./(1.+a[j]*u2)));
        }
        const double bound=-c.reduction*slope;
        upper+=k?std::max(prevUpper[j],bound):bound;prevUpper[j]=bound;}
      maximumUpper=std::max(maximumUpper,upper);
    }
    return maximumUpper<=range?1.:std::clamp(range/maximumUpper,0.,1.);
  }
  static double smoothstep(double v){v=std::clamp(v,0.,1.);return v*v*(3.-2.*v);}
public:
  void reset(double sr){rate=sr;hop=Internal?std::max(16,int(sr*.001)):16;phase=0;running=false;valid=0;lastCount=0;active={};powerPole=pole(10.,sr);gainSmooth=pole(Internal?3.:20.,sr);motion={};motionAverage=pole(180.,sr/hop);motionTravel=pole(100.,sr/hop);motionBlend=pole(120.,sr);motionDepth=pole(100.,sr/hop);for(auto& cell:cells)cell={};for(int i=0;i<cellCount;++i){const double f=spectralHz(i*(Internal?1:4));if(f>=sr*.45)break;cells[i].configure(f,sr,Internal);++valid;}}
  // A mode transition gets its own new gain path. Keep valid detector
  // history for neighbouring bands, but never carry obsolete cuts into it.
  void clearBandReduction(int band){motion[band]={};for(int i=0;i<valid;++i){auto& c=cells[i];if(c.owner!=band)continue;c.audio={};c.externalAudio={};c.reduction=c.applied=c.recoveryHistory=0.;c.audioGain=c.targetGain=1.;if constexpr(!Internal)c.eq={};}}
  void clearResponseHistory(){for(int i=0;i<valid;++i)cells[i].recoveryHistory=0.;}
  void clearSide(){for(int i=0;i<valid;++i){auto& c=cells[i];c.detector={};c.peak=c.power=c.level=c.recoveryHistory=0.;}}
  // Process each owning band before wet/dry mixing. The dry path stays exact.
  // Each cell uses its owner's ordinary threshold, ratio, knee and time constants.
  // A relative floor rejects off-frequency detector leakage without normalising
  // away the actual sidechain amplitude. Multiple simultaneous peaks are allowed.
  bool tick(std::array<std::array<double,2>,4>& wet,const Settings& p,const std::array<double,3>& cross,
            const std::array<BandState,4>& state,double sl,double sr,bool sc,double master,Quad& effective,double mainL=0.,double mainR=0.){
    bool enabled=false;for(int b=0;b<4;++b){active[b]=b<p.count&&spectralActive(p.band[b])&&(Internal?p.band[b].source==InternalBand:p.band[b].source>=ExternalBand);if constexpr(Internal)active[b]=active[b]&&p.band[b].ratio>1.&&p.band[b].range>0.;enabled|=active[b];}
    if(!enabled&&!running)return false;
    if(!running){phase=0;running=true;lastCount=0;}
    // Crossovers are already smoothed by EngineCore. Map at control rate,
    // not on every sample. Clear old owners to prevent stale filter histories.
    if(!phase&&(lastCount!=p.count||lastCross!=cross)){
      if(lastCount!=p.count)motion={};lastCount=p.count;lastCross=cross;
      for(int i=0;i<valid;++i){auto& c=cells[i];const int owner=bandAt(c.hz,cross,p.count);
        if(owner!=c.owner){motion[c.owner]={};motion[owner]={};c.audio={};c.externalAudio={};c.reduction=c.applied=c.recoveryHistory=0.;c.audioGain=c.targetGain=1.;c.eq={};c.owner=owner;}}
    }
    if constexpr(Internal)if(!phase){for(int i=0;i<valid;++i){auto& c=cells[i];
      const bool needed=active[c.owner]||active[cells[std::max(0,i-6)].owner]||active[cells[std::min(valid-1,i+6)].owner];
      if(c.detect&&!needed){c.detector={};c.peak=c.power=c.level=0.;}c.detect=needed;}}
    for(int i=0;i<valid;++i){auto& c=cells[i];
      if constexpr(Internal)if(!c.detect)continue;
      if(!enabled){c.peak=c.power=c.level=c.mainPeak=0.;c.mainDetector={};continue;}
      if constexpr(!Internal){double m[2]={mainL,mainR};for(int ch=0;ch<2;++ch)for(auto& f:c.mainDetector[ch])m[ch]=f.tick(m[ch],c.detectorCoeff);c.mainPeak=std::max(c.mainPeak*c.peakDecay,std::max(std::abs(m[0]),std::abs(m[1])));}
      double v[2]={sc?sl:0.,sc?sr:0.};
      for(int ch=0;ch<2;++ch)for(auto& f:c.detector[ch])v[ch]=f.tick(v[ch],c.detectorCoeff);
      const double peak=std::max(std::abs(v[0]),std::abs(v[1])),power=peak*peak;
      c.power=power+powerPole*(c.power-power);c.peak=std::max(c.peak*c.peakDecay,peak);
    }
    if(++phase>=hop){phase=0;
      for(int i=0;i<valid;++i){auto& c=cells[i];c.level=p.band[c.owner].rms?std::sqrt(std::max(0.,c.power)):c.peak;}
      bool tail=false;
      Quad mainTop{};if constexpr(!Internal)for(int i=0;i<valid;++i)mainTop[cells[i].owner]=std::max(mainTop[cells[i].owner],cells[i].mainPeak);
      std::array<double,cellCount> centers{},peakHz{},peakTarget{},peakAmplitude{};
      for(int i=0;i<valid;++i){auto& c=cells[i];const auto& b=p.band[c.owner];const auto& s=state[c.owner];
        centers[i]=c.center;double target=0.;if(sc&&active[c.owner]&&c.level>1e-10){
          // Reject sidelobes against nearby cells even across band boundaries.
          double strongest=c.level;
          for(int j=std::max(0,i-(Internal?6:5));j<=std::min(valid-1,i+(Internal?6:5));++j)strongest=std::max(strongest,cells[j].level);
          const double relative=db(c.level/strongest);
          // Internal narrows leakage rejection; external is unchanged.
          const double weight=Internal?smoothstep((relative+8.)/6.):smoothstep((relative+19.)/11.);
          target=curve(db(c.level),b.threshold,std::max(1.,b.ratio),b.knee,b.range)*weight;
          if constexpr(!Internal){const double gate=std::max(amp(-85.),mainTop[c.owner]*.003);target*=smoothstep((c.mainPeak/gate-1.)/3.);}
          if constexpr(Internal){
            // Only local maxima get a cut; neighbouring detector bins are
            // evidence of the same peak, not extra compression targets.
            const double left=i?cells[i-1].level:0.,right=i+1<valid?cells[i+1].level:0.;
            const auto local=internalLocalPeak(c.level,left,right,i&&i+1<valid);
            if(local.amplitude==0.)target=0.;
            else {
              // Quadratic fit of reciprocal detector amplitude in log-frequency gives a centre
              // between fixed detector bins without another FFT or buffer.
              const double offset=local.offset;
              const double desired=std::min(rate*.449999,c.hz*std::exp2(offset*.0625));
              const double t=std::exp(-double(hop)/(rate*.012));
              centers[i]=c.reduction==0.?desired:desired+t*(c.center-desired);
              const double level=db(local.amplitude);
              target=(p.dynamicsResponse==MuResponse?muCurve(level,b.threshold,std::max(1.,b.ratio),b.knee,b.range):curve(level,b.threshold,std::max(1.,b.ratio),b.knee,b.range))*weight;
              if(weight>.75&&target<-.1){peakAmplitude[i]=local.amplitude;peakHz[i]=desired;peakTarget[i]=target;}
            }
          }
        }
        if constexpr(Internal){
          // Spend broadband reduction first; the local peak only adds the residual.
          if(active[c.owner]){if(glueBudget(b)>0.)target=std::min(0.,target-s.reduction);c.reduction=p.dynamicsResponse==StandardResponse?s.peakRecovery.step(target,c.reduction,s.peakAttack,c.recoveryHistory):s.internalPeakModel.step(target,c.reduction,c.recoveryHistory);}
          else {c.recoveryHistory=0.;c.reduction=target+std::pow(s.release,hop)*(c.reduction-target);}
        }else {
          if(active[c.owner]&&sc)c.reduction=s.externalPeak.step(target,c.reduction,c.recoveryHistory);
          else {c.recoveryHistory=0.;c.reduction=target+std::pow(s.release,hop)*(c.reduction-target);}
        }
        if(std::abs(c.reduction)<.0001)c.reduction=0.;
      }
      if constexpr(Internal)for(int b=0;b<p.count;++b){
        // Follow several simultaneous partials. Match in log-frequency,
        // not by detector-cell index, so crossing a cell does not reset memory.
        std::array<bool,motionTracks> used{};
        for(int n=0;n<motionTracks;++n){int best=-1;double largest=amp(-75.);
          for(int i=0;i<valid;++i)if(cells[i].owner==b&&peakAmplitude[i]>largest){best=i;largest=peakAmplitude[i];}
          if(best<0||!active[b])break;
          const double f=std::log2(peakHz[best]);const double depth=-peakTarget[best];peakAmplitude[best]=0.;
          int slot=-1;double distance=.125;
          for(int j=0;j<motionTracks;++j)if(!used[j]&&motion[b][j].center!=0.){
            const double d=std::abs(f-motion[b][j].center);if(d<distance){distance=d;slot=j;}}
          if(slot<0)for(int j=0;j<motionTracks;++j)if(!used[j]&&motion[b][j].center==0.&&motion[b][j].mix<1e-5){slot=j;break;}
          if(slot<0)continue;used[slot]=true;auto& m=motion[b][slot];
          if(m.center==0.){m.average=f;m.travel=0.;}else{m.average=f+motionAverage*(m.average-f);const double d=std::abs(f-m.average);m.travel=d+motionTravel*(m.travel-d);}m.center=f;
          m.targetMix=smoothstep((m.travel-.005)/.008)*smoothstep((depth-2.)/3.);
          if(m.targetMix>0.){const double center=std::clamp(std::exp2(m.average),20.,rate*.449);
            const double shallow=smoothstep((12.-depth)/6.);m.flat=shallow;
            const double travel=2.*std::log(2.)*std::max(.008,m.travel);
            const double narrow=std::clamp(.75*std::cbrt(amp(-depth))/travel,1.5,12.);
            const double broad=std::clamp(.62*amp(-depth)/travel,.75,12.);
            const double q=broad+shallow*(narrow-broad);
            const double g=std::tan(pi*center/rate);m.k=1./q;m.a1=1./(1.+g*(g+m.k));m.a2=g*m.a1;m.a3=g*m.a2;}
          const double available=std::max(0.,p.band[b].range+state[b].reduction);
          const double wanted=std::clamp(peakTarget[best]-state[b].reduction,-.92*available,0.);m.targetDb=wanted+motionDepth*(m.targetDb-wanted);
        }
        for(int j=0;j<motionTracks;++j)if(!used[j]){auto& m=motion[b][j];m.center=m.average=m.travel=0.;m.targetMix=0.;m.targetDb*=motionDepth;}
      }
      Quad scales{1.,1.,1.,1.};
      if constexpr(Internal)for(int b=0;b<p.count;++b)scales[b]=capBand(b,std::max(0.,p.band[b].range-std::max(glueBudget(p.band[b]),p.band[b].source==InternalBand&&p.band[b].spectral?-state[b].reduction:0.)),centers);
      else for(int b=0;b<p.count;++b)scales[b]=capBand(b,std::max(0.,p.band[b].range),centers);
      for(int i=0;i<valid;++i){auto& c=cells[i];
        // Per-band wet/dry mix and solo/bypass are applied by EngineCore.
        c.updateEQ(c.reduction*scales[c.owner],Internal,centers[i],rate);tail|=std::abs(c.applied)>.0005||std::abs(c.audioGain-1.)>1e-6;
      }
      if(!enabled&&!tail){for(int i=0;i<valid;++i){auto& c=cells[i];c.audio={};c.externalAudio={};c.detector={};c.reduction=c.applied=c.peak=c.power=c.level=0.;c.eq={};c.recoveryHistory=0.;c.audioGain=c.targetGain=1.;}running=false;return false;}
    }
    const auto before=wet;
    Quad deepest{};Quad deepestGain{1.,1.,1.,1.};
    for(int i=0;i<valid;++i){auto& c=cells[i];
      if constexpr(Internal){
        if(std::abs(c.applied)>.0005||std::abs(c.audioGain-1.)>1e-6){
          c.audioGain=c.targetGain+gainSmooth*(c.audioGain-c.targetGain);
          for(int ch=0;ch<2;++ch){auto& x=wet[c.owner][ch];x+=(c.audioGain-1.)*c.audio[ch].tick(x,c.eq);}
          deepestGain[c.owner]=std::min(deepestGain[c.owner],c.audioGain);
        }else {c.audio={};c.externalAudio={};c.audioGain=1.;}
      }else if(std::abs(c.applied)>.0005||std::abs(c.audioGain-1.)>1e-6){
        c.audioGain=c.targetGain+gainSmooth*(c.audioGain-c.targetGain);
        const double g=c.externalG,k=1./(6.5*std::sqrt(std::max(1e-12,c.audioGain)));
        const double a1=1./(1.+g*(g+k)),a2=g*a1,a3=g*a2;
        for(int ch=0;ch<2;++ch){auto& x=wet[c.owner][ch];x+=(c.audioGain-1.)*c.externalAudio[ch].tick(x,a1,a2,a3,k);}
        deepestGain[c.owner]=std::min(deepestGain[c.owner],c.audioGain);
      }else {c.externalAudio={};c.audioGain=1.;}
    }
    for(int b=0;b<p.count;++b)deepest[b]=db(deepestGain[b]);
    if constexpr(Internal)for(int b=0;b<p.count;++b){const auto& st=state[b];
      for(auto& m:motion[b]){
        m.mix=m.targetMix+motionBlend*(m.mix-m.targetMix);
        m.gainDb=st.recovery.step(m.targetDb,m.gainDb,st.attack,m.history);
        if(m.mix<1e-8)m.mix=0.;
        if(m.mix>0.||m.targetMix>0.){const double g=amp(m.gainDb);for(int ch=0;ch<2;++ch){
          const double u=m.filter[ch][0].tick(before[b][ch]*g-wet[b][ch],m.a1,m.a2,m.a3,m.k);
          const double v=m.filter[ch][1].tick(u,m.a1,m.a2,m.a3,m.k);
          const double w=m.filter[ch][2].tick(v,m.a1,m.a2,m.a3,m.k);
          const double correction=u+m.flat*(2.*u-3.*v+w);
          wet[b][ch]+=m.mix*correction;}
          deepest[b]=std::min(deepest[b],db(deepestGain[b]+m.mix*(g-deepestGain[b])));
        }else m.filter={};
      }
    }
    for(int b=0;b<p.count;++b)if(deepest[b]<0.){
      double combined=deepest[b];if constexpr(Internal)if(p.band[b].source==InternalBand&&p.band[b].spectral)combined+=state[b].reduction;
      effective[b]=std::min(effective[b],db(1.+master*state[b].blend*state[b].solo*(amp(combined)-1.)));}
    return true;
  }
  SpectralValues centers()const{SpectralValues g{};for(int i=0;i<valid;++i)g[i*(Internal?1:4)]=float(cells[i].center);return g;}
  SpectralValues gains()const{SpectralValues g{};for(int i=0;i<valid;++i)g[i*(Internal?1:4)]=float(db(cells[i].audioGain));return g;}
};
using SpectralBank=SpectralBankImpl<false>;
using InternalPeakBank=SpectralBankImpl<true>;
