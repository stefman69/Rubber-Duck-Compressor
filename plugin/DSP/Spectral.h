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
// Separate state for each channel; the SSE path holds both channels in a
// register through the cascade. Scalar path follows the same recurrence.
struct PackedBiquad {
  std::array<double,2> z1{},z2{};
  double tick(int ch,double x,const Coeff& c){double y=c.b0*x+z1[ch];z1[ch]=c.b1*x-c.a1*y+z2[ch];z2[ch]=c.b2*x-c.a2*y;if(std::abs(z1[ch])<1e-25)z1[ch]=0.;if(std::abs(z2[ch])<1e-25)z2[ch]=0.;return y;}
#if defined(MB4_DETECTOR_SSE2)
  __m128d tick(__m128d x,const Coeff& c){const auto y=_mm_add_pd(_mm_mul_pd(_mm_set1_pd(c.b0),x),_mm_loadu_pd(z1.data()));
    auto n1=_mm_add_pd(_mm_sub_pd(_mm_mul_pd(_mm_set1_pd(c.b1),x),_mm_mul_pd(_mm_set1_pd(c.a1),y)),_mm_loadu_pd(z2.data()));
    auto n2=_mm_sub_pd(_mm_mul_pd(_mm_set1_pd(c.b2),x),_mm_mul_pd(_mm_set1_pd(c.a2),y));
    const auto sign=_mm_set1_pd(-0.),eps=_mm_set1_pd(1e-25);n1=_mm_andnot_pd(_mm_cmplt_pd(_mm_andnot_pd(sign,n1),eps),n1);n2=_mm_andnot_pd(_mm_cmplt_pd(_mm_andnot_pd(sign,n2),eps),n2);
    _mm_storeu_pd(z1.data(),n1);_mm_storeu_pd(z2.data(),n2);return y;}
#endif
};
struct PackedFocus {
  std::array<double,2> s1{},s2{};
  double tick(int ch,double x,double a1,double a2,double a3,double k){const double v3=x-s2[ch],v1=a1*s1[ch]+a2*v3,v2=s2[ch]+a2*s1[ch]+a3*v3;s1[ch]=2*v1-s1[ch];s2[ch]=2*v2-s2[ch];if(std::abs(s1[ch])<1e-25)s1[ch]=0.;if(std::abs(s2[ch])<1e-25)s2[ch]=0.;return k*v1;}
#if defined(MB4_DETECTOR_SSE2)
  __m128d tick(__m128d x,double a1,double a2,double a3,double k){const auto S1=_mm_loadu_pd(s1.data()),S2=_mm_loadu_pd(s2.data());const auto v3=_mm_sub_pd(x,S2);
    const auto v1=_mm_add_pd(_mm_mul_pd(_mm_set1_pd(a1),S1),_mm_mul_pd(_mm_set1_pd(a2),v3));const auto v2=_mm_add_pd(_mm_add_pd(S2,_mm_mul_pd(_mm_set1_pd(a2),S1)),_mm_mul_pd(_mm_set1_pd(a3),v3));
    const auto sign=_mm_set1_pd(-0.),eps=_mm_set1_pd(1e-25),two=_mm_set1_pd(2.);auto n1=_mm_sub_pd(_mm_mul_pd(two,v1),S1),n2=_mm_sub_pd(_mm_mul_pd(two,v2),S2);
    n1=_mm_andnot_pd(_mm_cmplt_pd(_mm_andnot_pd(sign,n1),eps),n1);n2=_mm_andnot_pd(_mm_cmplt_pd(_mm_andnot_pd(sign,n2),eps),n2);_mm_storeu_pd(s1.data(),n1);_mm_storeu_pd(s2.data(),n2);return _mm_mul_pd(_mm_set1_pd(k),v1);}
#endif
};
struct SpectralCell {
  double hz=0, center=0, sine=0,cosine=0, alpha=0, level=0, reduction=0, applied=0, peakDecay=0;
  Coeff detectorCoeff{},eq{};
  double recoveryHistory=0.,audioGain=1.,targetGain=1.;
  PackedBiquad audio{};
  PackedFocus externalAudio{};double externalG=0.;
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
  struct DetectorLanes {
    std::array<double,cellCount> b0{},a1{},a2{},held{},energy{},decay{};
    struct Channel { std::array<double,cellCount> z1{},z2{},w1{},w2{}; };
    std::array<Channel,2> ch{};
    // Every detector uses the same two cascaded bandpasses (b1=0, b2=-b0).
    void configure(int i,const Coeff& c,double d){b0[i]=c.b0;a1[i]=c.a1;a2[i]=c.a2;decay[i]=d;}
    void clearEnvelope(int i){held[i]=energy[i]=0.;}
    void clear(int i){for(auto& c:ch)c.z1[i]=c.z2[i]=c.w1[i]=c.w2[i]=0.;clearEnvelope(i);}
#if defined(MB4_DETECTOR_AVX)
    bool wide=false;
    static MB4_AVX_INLINE __m256d cleanWide(__m256d v,__m256d sign,__m256d eps){return _mm256_andnot_pd(_mm256_cmp_pd(_mm256_andnot_pd(sign,v),eps,_CMP_LT_OQ),v);}
    static MB4_AVX_INLINE __m256d tickWide(Channel& c,int i,__m256d x,__m256d B0,__m256d A1,__m256d A2,__m256d sign,__m256d zero,__m256d eps){
      const auto d=_mm256_mul_pd(B0,x),y=_mm256_add_pd(d,_mm256_loadu_pd(&c.z1[i]));
      const auto z1=_mm256_add_pd(_mm256_sub_pd(zero,_mm256_mul_pd(A1,y)),_mm256_loadu_pd(&c.z2[i])),z2=_mm256_sub_pd(_mm256_xor_pd(sign,d),_mm256_mul_pd(A2,y));
      const auto e=_mm256_mul_pd(B0,y),o=_mm256_add_pd(e,_mm256_loadu_pd(&c.w1[i]));
      const auto w1=_mm256_add_pd(_mm256_sub_pd(zero,_mm256_mul_pd(A1,o)),_mm256_loadu_pd(&c.w2[i])),w2=_mm256_sub_pd(_mm256_xor_pd(sign,e),_mm256_mul_pd(A2,o));
      _mm256_storeu_pd(&c.z1[i],cleanWide(z1,sign,eps));_mm256_storeu_pd(&c.z2[i],cleanWide(z2,sign,eps));_mm256_storeu_pd(&c.w1[i],cleanWide(w1,sign,eps));_mm256_storeu_pd(&c.w2[i],cleanWide(w2,sign,eps));return o;
    }
    template<bool TrackPower> MB4_AVX_FUNCTION int processWide(int i,int end,double l,double r,double pole){
      const auto vx=_mm256_set1_pd(l),vy=_mm256_set1_pd(r),eps=_mm256_set1_pd(1e-25),sign=_mm256_set1_pd(-0.),zero=_mm256_setzero_pd(),p=_mm256_set1_pd(pole);
      for(;i+3<end;i+=4){const auto B0=_mm256_loadu_pd(&b0[i]),A1=_mm256_loadu_pd(&a1[i]),A2=_mm256_loadu_pd(&a2[i]);
        const auto left=tickWide(ch[0],i,vx,B0,A1,A2,sign,zero,eps),right=tickWide(ch[1],i,vy,B0,A1,A2,sign,zero,eps);
        const auto peak=_mm256_max_pd(_mm256_andnot_pd(sign,left),_mm256_andnot_pd(sign,right));
        _mm256_storeu_pd(&held[i],_mm256_max_pd(_mm256_mul_pd(_mm256_loadu_pd(&held[i]),_mm256_loadu_pd(&decay[i])),peak));
        if constexpr(TrackPower){const auto power=_mm256_mul_pd(peak,peak);_mm256_storeu_pd(&energy[i],_mm256_add_pd(power,_mm256_mul_pd(p,_mm256_sub_pd(_mm256_loadu_pd(&energy[i]),power))));}
      }
      _mm256_zeroupper();return i;
    }
#endif
    // Fuse both channels and their envelopes into one pass. Load each
    // coefficient only once; do not spill detector output to a scratch array.
    // Exact transposed-biquad recurrence, full sample rate, unchanged poles.
    template<bool TrackPower> void process(int first,int end,double l,double r,double pole){int i=first;
#if defined(MB4_DETECTOR_AVX)
      if(wide&&end-first>=4)i=processWide<TrackPower>(first,end,l,r,pole);
#endif
#if defined(MB4_DETECTOR_SSE2)
      const auto vx=_mm_set1_pd(l),vy=_mm_set1_pd(r),eps=_mm_set1_pd(1e-25),sign=_mm_set1_pd(-0.),zero=_mm_setzero_pd(),p=_mm_set1_pd(pole);
      auto clean=[&](__m128d v){return _mm_andnot_pd(_mm_cmplt_pd(_mm_andnot_pd(sign,v),eps),v);};
      for(;i+1<end;i+=2){
        const auto B0=_mm_loadu_pd(&b0[i]),A1=_mm_loadu_pd(&a1[i]),A2=_mm_loadu_pd(&a2[i]);
        auto tick=[&](Channel& c,__m128d x){const auto d=_mm_mul_pd(B0,x),y=_mm_add_pd(d,_mm_loadu_pd(&c.z1[i]));
          const auto z1=_mm_add_pd(_mm_sub_pd(zero,_mm_mul_pd(A1,y)),_mm_loadu_pd(&c.z2[i])),z2=_mm_sub_pd(_mm_xor_pd(sign,d),_mm_mul_pd(A2,y));
          const auto e=_mm_mul_pd(B0,y),o=_mm_add_pd(e,_mm_loadu_pd(&c.w1[i]));
          const auto w1=_mm_add_pd(_mm_sub_pd(zero,_mm_mul_pd(A1,o)),_mm_loadu_pd(&c.w2[i])),w2=_mm_sub_pd(_mm_xor_pd(sign,e),_mm_mul_pd(A2,o));
          _mm_storeu_pd(&c.z1[i],clean(z1));_mm_storeu_pd(&c.z2[i],clean(z2));_mm_storeu_pd(&c.w1[i],clean(w1));_mm_storeu_pd(&c.w2[i],clean(w2));return o;};
        const auto left=tick(ch[0],vx),right=tick(ch[1],vy),peak=_mm_max_pd(_mm_andnot_pd(sign,left),_mm_andnot_pd(sign,right));
        _mm_storeu_pd(&held[i],_mm_max_pd(_mm_mul_pd(_mm_loadu_pd(&held[i]),_mm_loadu_pd(&decay[i])),peak));
        if constexpr(TrackPower){const auto power=_mm_mul_pd(peak,peak);_mm_storeu_pd(&energy[i],_mm_add_pd(power,_mm_mul_pd(p,_mm_sub_pd(_mm_loadu_pd(&energy[i]),power))));}
      }
#elif defined(MB4_DETECTOR_NEON)
      const auto vx=vdupq_n_f64(l),vy=vdupq_n_f64(r),eps=vdupq_n_f64(1e-25),zero=vdupq_n_f64(0.),p=vdupq_n_f64(pole);
      auto clean=[&](float64x2_t v){return vbslq_f64(vcltq_f64(vabsq_f64(v),eps),zero,v);};
      for(;i+1<end;i+=2){
        const auto B0=vld1q_f64(&b0[i]),A1=vld1q_f64(&a1[i]),A2=vld1q_f64(&a2[i]);
        auto tick=[&](Channel& c,float64x2_t x){const auto d=vmulq_f64(B0,x),y=vaddq_f64(d,vld1q_f64(&c.z1[i]));
          const auto z1=vaddq_f64(vsubq_f64(zero,vmulq_f64(A1,y)),vld1q_f64(&c.z2[i])),z2=vsubq_f64(vnegq_f64(d),vmulq_f64(A2,y));
          const auto e=vmulq_f64(B0,y),o=vaddq_f64(e,vld1q_f64(&c.w1[i]));
          const auto w1=vaddq_f64(vsubq_f64(zero,vmulq_f64(A1,o)),vld1q_f64(&c.w2[i])),w2=vsubq_f64(vnegq_f64(e),vmulq_f64(A2,o));
          vst1q_f64(&c.z1[i],clean(z1));vst1q_f64(&c.z2[i],clean(z2));vst1q_f64(&c.w1[i],clean(w1));vst1q_f64(&c.w2[i],clean(w2));return o;};
        const auto left=tick(ch[0],vx),right=tick(ch[1],vy),peak=vmaxq_f64(vabsq_f64(left),vabsq_f64(right));
        vst1q_f64(&held[i],vmaxq_f64(vmulq_f64(vld1q_f64(&held[i]),vld1q_f64(&decay[i])),peak));
        if constexpr(TrackPower){const auto power=vmulq_f64(peak,peak);vst1q_f64(&energy[i],vaddq_f64(power,vmulq_f64(p,vsubq_f64(vld1q_f64(&energy[i]),power))));}
      }
#endif
      for(;i<end;++i){auto tick=[&](Channel& c,double x){const double d=b0[i]*x,y=d+c.z1[i],z1=(0.-a1[i]*y)+c.z2[i],z2=-d-a2[i]*y,e=b0[i]*y,o=e+c.w1[i],w1=(0.-a1[i]*o)+c.w2[i],w2=-e-a2[i]*o;
          c.z1[i]=std::abs(z1)<1e-25?0.:z1;c.z2[i]=std::abs(z2)<1e-25?0.:z2;c.w1[i]=std::abs(w1)<1e-25?0.:w1;c.w2[i]=std::abs(w2)<1e-25?0.:w2;return o;};
        const double left=tick(ch[0],l),right=tick(ch[1],r),peak=std::max(std::abs(left),std::abs(right));held[i]=std::max(held[i]*decay[i],peak);if constexpr(TrackPower){const double power=peak*peak;energy[i]=power+pole*(energy[i]-power);}}
    }
  };
  struct NoMainLanes {};
  DetectorLanes triggerLanes{};
  std::conditional_t<Internal,NoMainLanes,DetectorLanes> mainLanes{};
  std::array<int,cellCount> detectFirst{},detectEnd{};int detectSpans=0;
  std::array<bool,cellCount> audioWasRunning{};
  std::array<int,cellCount> audioCells{};int audioCount=0;
  double centerPole=0.;
  double rate=48000, powerPole=0,gainSmooth=0;double externalGateFloor=amp(-85.),motionPeakFloor=amp(-75.);int phase=0,valid=0;bool running=false;
  std::array<double,3> lastCross{};int lastCount=0;std::array<bool,4> active{};bool enabledBySettings=false;
  int hop=16;
  // A very deep narrow moving notch can turn pitch vibrato into tremolo.
  // Detect continuous movement of the dominant local peak (not jumps
  // between distinct notes/partials), then stabilize only its local notch.
  struct Motion { double center=0.,average=0.,travel=0.,mix=0.,targetMix=0.,gainDb=0.,targetDb=0.,history=0.; double a1=1.,a2=0.,a3=0.,k=0.,flat=0.; std::array<PackedFocus,3> filter{}; };
  static constexpr int motionTracks=8;
  std::array<std::array<Motion,Internal?motionTracks:1>,4> motion{}; double motionAverage=0.,motionTravel=0.,motionBlend=0.,motionDepth=0.;

  // Bound the cascade at every frequency using the monotonic skirts of
  // each fixed-bandwidth notch. Subintervals are defined by actual centres;
  // each filter's greatest loss lies at one endpoint (or its centre).
  double capBand(int band,double range,const std::array<double,cellCount>& centers)const{
    std::array<int,cellCount> ids{};int n=0;double sum=0.;
    for(int i=0;i<valid;++i)if(cells[i].owner==band&&cells[i].reduction<0.){ids[n++]=i;sum-=cells[i].reduction;}
    if(sum<=range||!n)return 1.;if(range<=0.)return 0.;
    // A fixed-Q notch's loss/dB is greatest as attenuation approaches zero.
    // Bound each filter's loss for any smaller gain using this derivative.
    std::array<double,cellCount> coss{},alpha{},prevUpper{},a{},depth{},sines{};
    for(int j=0;j<n;++j){const auto& c=cells[ids[j]];
      if constexpr(Internal){const double w=2.*pi*centers[ids[j]]/rate;coss[j]=std::cos(w);sines[j]=std::sin(w);alpha[j]=sines[j]/(2.*internalPeakQ);}
      else {coss[j]=c.cosine;sines[j]=c.sine;alpha[j]=c.alpha;}
      depth[j]=-c.reduction;if constexpr(!Internal)a[j]=amp(c.reduction);}
    double maximumUpper=0.;
    for(int k=0;k<2*n-1;++k){
      const double f=k%2?std::sqrt(centers[ids[k/2]]*centers[ids[k/2+1]]):centers[ids[k/2]];
      const double w=2.*pi*f/rate,si=k%2?std::sin(w):sines[k/2],co=k%2?std::cos(w):coss[k/2];double upper=0.;int j=0;
      // Independent filter bounds are evaluated in SIMD pairs; accumulate in
      // the original frequency order to retain the exact scalar summation.
#if defined(MB4_DETECTOR_SSE2)
      if constexpr(Internal){const auto vs=_mm_set1_pd(si),vc=_mm_set1_pd(co),one=_mm_set1_pd(1.);
        for(;j+1<n;j+=2){const auto u=_mm_div_pd(_mm_sub_pd(vc,_mm_loadu_pd(&coss[j])),_mm_mul_pd(_mm_loadu_pd(&alpha[j]),vs));
          const auto bound=_mm_mul_pd(_mm_loadu_pd(&depth[j]),_mm_div_pd(one,_mm_add_pd(one,_mm_mul_pd(u,u))));
          const auto v=k?_mm_max_pd(_mm_loadu_pd(&prevUpper[j]),bound):bound;double pair[2];_mm_storeu_pd(pair,v);upper+=pair[0];upper+=pair[1];_mm_storeu_pd(&prevUpper[j],bound);}}
#elif defined(MB4_DETECTOR_NEON)
      if constexpr(Internal){const auto vs=vdupq_n_f64(si),vc=vdupq_n_f64(co),one=vdupq_n_f64(1.);
        for(;j+1<n;j+=2){const auto u=vdivq_f64(vsubq_f64(vc,vld1q_f64(&coss[j])),vmulq_f64(vld1q_f64(&alpha[j]),vs));
          const auto bound=vmulq_f64(vld1q_f64(&depth[j]),vdivq_f64(one,vaddq_f64(one,vmulq_f64(u,u))));
          const auto v=k?vmaxq_f64(vld1q_f64(&prevUpper[j]),bound):bound;upper+=vgetq_lane_f64(v,0);upper+=vgetq_lane_f64(v,1);vst1q_f64(&prevUpper[j],bound);}}
#endif
      for(;j<n;++j){const double u=(co-coss[j])/(alpha[j]*si);
        const double u2=u*u;
        double slope=1./(1.+u2);
        if constexpr(!Internal){
          // Bound the external peaking EQ loss derivative at both endpoints
          // of the depth interval; it is monotonic for fixed frequency.
          slope=std::max(slope,.5*(a[j]/(u2+a[j])+1./(1.+a[j]*u2)));
        }
        const double bound=depth[j]*slope;
        upper+=k?std::max(prevUpper[j],bound):bound;prevUpper[j]=bound;}
      maximumUpper=std::max(maximumUpper,upper);
    }
    return maximumUpper<=range?1.:std::clamp(range/maximumUpper,0.,1.);
  }
  static double smoothstep(double v){v=std::clamp(v,0.,1.);return v*v*(3.-2.*v);}
public:
  void reset(double sr){rate=sr;hop=Internal?std::max(16,int(sr*.001)):16;phase=0;running=false;valid=0;lastCount=0;active={};enabledBySettings=false;triggerLanes={};mainLanes={};
#if defined(MB4_DETECTOR_AVX)
    triggerLanes.wide=detectorAVXAvailable();if constexpr(!Internal)mainLanes.wide=triggerLanes.wide;
#endif
    detectSpans=0;audioCount=0;audioWasRunning={};centerPole=std::exp(-double(hop)/(rate*.012));powerPole=pole(10.,sr);gainSmooth=pole(Internal?3.:20.,sr);motion={};motionAverage=pole(180.,sr/hop);motionTravel=pole(100.,sr/hop);motionBlend=pole(120.,sr);motionDepth=pole(100.,sr/hop);for(auto& cell:cells)cell={};for(int i=0;i<cellCount;++i){const double f=spectralHz(i*(Internal?1:4));if(f>=sr*.45)break;cells[i].configure(f,sr,Internal);triggerLanes.configure(i,cells[i].detectorCoeff,cells[i].peakDecay);if constexpr(!Internal)mainLanes.configure(i,cells[i].detectorCoeff,cells[i].peakDecay);++valid;}}
  // Band activity is constant between Settings updates. Compute it once per
  // update; sidechain connection is applied at sample rate in tick().
  void configureActivity(const Settings& p){
    enabledBySettings=false;
    for(int b=0;b<4;++b){active[b]=b<p.count&&spectralActive(p.band[b])&&(Internal?p.band[b].source==InternalBand:p.band[b].source>=ExternalBand);
      if constexpr(Internal)active[b]=active[b]&&p.band[b].ratio>1.&&p.band[b].range>0.;
      enabledBySettings|=active[b]&&(Internal||(p.band[b].ratio>1.&&p.band[b].range>0.));}
  }
  // A mode transition gets its own new gain path. Keep valid detector
  // history for neighbouring bands, but never carry obsolete cuts into it.
  void clearBandReduction(int band){motion[band]={};for(int i=0;i<valid;++i){auto& c=cells[i];if(c.owner!=band)continue;c.audio={};c.externalAudio={};c.reduction=c.applied=c.recoveryHistory=0.;c.audioGain=c.targetGain=1.;if constexpr(!Internal)c.eq={};}}
  void clearResponseHistory(){for(int i=0;i<valid;++i)cells[i].recoveryHistory=0.;}
  void clearSide(){for(int i=0;i<valid;++i){auto& c=cells[i];triggerLanes.clear(i);if constexpr(!Internal)mainLanes.clear(i);c.level=c.recoveryHistory=0.;}}
  // Process each owning band before wet/dry mixing. The dry path stays exact.
  // Each cell uses its owner's ordinary threshold, ratio, knee and time constants.
  // A relative floor rejects off-frequency detector leakage without normalising
  // away the actual sidechain amplitude. Multiple simultaneous peaks are allowed.
  bool tick(std::array<std::array<double,2>,4>& wet,const Settings& p,const std::array<double,3>& cross,
            const std::array<BandState,4>& state,double sl,double sr,bool sc,double master,Quad& effective,double mainL=0.,double mainR=0.,bool needMetrics=true){
    const bool enabled=enabledBySettings&&(Internal||sc);
    if(!enabled&&!running)return false;
    if(!running){phase=0;running=true;lastCount=0;audioCount=0;}
    // Crossovers are already smoothed by EngineCore. Map at control rate,
    // not on every sample. Clear old owners to prevent stale filter histories.
    if(!phase&&(lastCount!=p.count||lastCross!=cross)){
      if(lastCount!=p.count)motion={};lastCount=p.count;lastCross=cross;
      for(int i=0;i<valid;++i){auto& c=cells[i];const int owner=bandAt(c.hz,cross,p.count);
        if(owner!=c.owner){motion[c.owner]={};motion[owner]={};c.audio={};c.externalAudio={};c.reduction=c.applied=c.recoveryHistory=0.;c.audioGain=c.targetGain=1.;c.eq={};c.owner=owner;}}
    }
    if constexpr(Internal)if(!phase){detectSpans=0;for(int i=0;i<valid;++i){auto& c=cells[i];
      const bool needed=active[c.owner]||active[cells[std::max(0,i-6)].owner]||active[cells[std::min(valid-1,i+6)].owner];
      if(c.detect&&!needed){triggerLanes.clear(i);c.level=0.;}c.detect=needed;
      if(needed){if(i==0||!cells[i-1].detect){detectFirst[detectSpans]=i;detectEnd[detectSpans++]=i+1;}else detectEnd[detectSpans-1]=i+1;}}}
    if(enabled){
      if constexpr(Internal){for(int k=0;k<detectSpans;++k){triggerLanes.template process<true>(detectFirst[k],detectEnd[k],sc?sl:0.,sc?sr:0.,powerPole);}}
      else {triggerLanes.template process<true>(0,valid,sc?sl:0.,sc?sr:0.,powerPole);mainLanes.template process<false>(0,valid,mainL,mainR,powerPole);}
    }else if(Internal||!phase)for(int i=0;i<valid;++i){auto& c=cells[i];if constexpr(Internal)if(!c.detect)continue;triggerLanes.clearEnvelope(i);c.level=0.;if constexpr(!Internal){triggerLanes.clear(i);mainLanes.clear(i);}}
    if(++phase>=hop){phase=0;
      for(int i=0;i<valid;++i){auto& c=cells[i];c.level=p.band[c.owner].rms?std::sqrt(std::max(0.,triggerLanes.energy[i])):triggerLanes.held[i];}
      bool tail=false;
      Quad mainTop{};if constexpr(!Internal)for(int i=0;i<valid;++i)mainTop[cells[i].owner]=std::max(mainTop[cells[i].owner],mainLanes.held[i]);
      std::array<double,cellCount> centers{},peakHz{},peakTarget{},peakAmplitude{};
      Quad releaseHop{};for(int b=0;b<4;++b)releaseHop[b]=Internal?state[b].releaseHopInternal:state[b].releaseHopExternal;
      for(int i=0;i<valid;++i){auto& c=cells[i];const auto& b=p.band[c.owner];const auto& s=state[c.owner];
        centers[i]=c.center;double target=0.;if(sc&&active[c.owner]&&c.level>1e-10){
          auto weightAt=[&](){
            double strongest=c.level;
            for(int j=std::max(0,i-(Internal?6:5));j<=std::min(valid-1,i+(Internal?6:5));++j)strongest=std::max(strongest,cells[j].level);
            const double relative=db(c.level/strongest);
            return Internal?smoothstep((relative+8.)/6.):smoothstep((relative+19.)/11.);
          };
          if constexpr(Internal){
            const double left=i?cells[i-1].level:0.,right=i+1<valid?cells[i+1].level:0.;
            const auto local=internalLocalPeak(c.level,left,right,i&&i+1<valid);
            if(local.amplitude!=0.){
              const double weight=weightAt();
              const double offset=local.offset;
              const double desired=std::min(rate*.449999,c.hz*std::exp2(offset*.0625));
              const double t=centerPole;
              centers[i]=c.reduction==0.?desired:desired+t*(c.center-desired);
              const double level=db(local.amplitude);
              target=(p.dynamicsResponse==MuResponse?muCurve(level,b.threshold,std::max(1.,b.ratio),b.knee,b.range):curve(level,b.threshold,std::max(1.,b.ratio),b.knee,b.range))*weight;
              if(weight>.75&&target<-.1){peakAmplitude[i]=local.amplitude;peakHz[i]=desired;peakTarget[i]=target;}
            }
          }else{
            const double weight=weightAt();
            target=curve(db(c.level),b.threshold,std::max(1.,b.ratio),b.knee,b.range)*weight;
            const double gate=std::max(externalGateFloor,mainTop[c.owner]*.003);target*=smoothstep((mainLanes.held[i]/gate-1.)/3.);
          }
        }
        if constexpr(Internal){
          // Spend broadband reduction first; the local peak only adds the residual.
          if(active[c.owner]){if(glueBudget(b)>0.)target=std::min(0.,target-s.reduction);c.reduction=p.dynamicsResponse==StandardResponse?s.peakRecovery.step(target,c.reduction,s.peakAttack,c.recoveryHistory):s.internalPeakModel.step(target,c.reduction,c.recoveryHistory);}
          else {c.recoveryHistory=0.;c.reduction=target+releaseHop[c.owner]*(c.reduction-target);}
        }else {
          if(active[c.owner]&&sc)c.reduction=s.externalPeak.step(target,c.reduction,c.recoveryHistory);
          else {c.recoveryHistory=0.;c.reduction=target+releaseHop[c.owner]*(c.reduction-target);}
        }
        if(std::abs(c.reduction)<.0001)c.reduction=0.;
      }
      if constexpr(Internal)for(int b=0;b<p.count;++b){
        // Follow several simultaneous partials. Match in log-frequency,
        // not by detector-cell index, so crossing a cell does not reset memory.
        std::array<bool,motionTracks> used{};
        for(int n=0;n<motionTracks;++n){int best=-1;double largest=motionPeakFloor;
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
      audioCount=0;
      for(int i=0;i<valid;++i){auto& c=cells[i];
        // Per-band wet/dry mix and solo/bypass are applied by EngineCore.
        c.updateEQ(c.reduction*scales[c.owner],Internal,centers[i],rate);
        const bool audible=std::abs(c.applied)>.0005||std::abs(c.audioGain-1.)>1e-6;
        tail|=audible;
        // Only cells with an active cut or its exact existing release tail
        // need to enter the sample-rate audio loop. Detector lanes are unchanged.
        if(audible)audioCells[audioCount++]=i;
        else if(audioWasRunning[i]){c.audio={};c.externalAudio={};c.audioGain=1.;audioWasRunning[i]=false;}
      }
      if(!enabled&&!tail){for(int i=0;i<valid;++i){auto& c=cells[i];c.audio={};c.externalAudio={};triggerLanes.clear(i);audioWasRunning[i]=false;c.reduction=c.applied=c.level=0.;c.eq={};c.recoveryHistory=0.;c.audioGain=c.targetGain=1.;}running=false;return false;}
    }
    const auto before=wet;
    Quad deepest{};Quad deepestGain{1.,1.,1.,1.};
#if defined(MB4_DETECTOR_SSE2)
    __m128d channels[4];for(int b=0;b<4;++b)channels[b]=_mm_loadu_pd(wet[b].data());
#endif
    for(int k=0;k<audioCount;++k){const int i=audioCells[k];auto& c=cells[i];
      if constexpr(Internal){
        if(std::abs(c.applied)>.0005||std::abs(c.audioGain-1.)>1e-6){
          audioWasRunning[i]=true;c.audioGain=c.targetGain+gainSmooth*(c.audioGain-c.targetGain);
#if defined(MB4_DETECTOR_SSE2)
          auto& x=channels[c.owner];const auto filtered=c.audio.tick(x,c.eq);x=_mm_add_pd(x,_mm_mul_pd(_mm_set1_pd(c.audioGain-1.),filtered));
#else
          for(int ch=0;ch<2;++ch){auto& x=wet[c.owner][ch];x+=(c.audioGain-1.)*c.audio.tick(ch,x,c.eq);}
#endif
          deepestGain[c.owner]=std::min(deepestGain[c.owner],c.audioGain);
        }else if(audioWasRunning[i]){c.audio={};c.externalAudio={};c.audioGain=1.;audioWasRunning[i]=false;}
      }else if(std::abs(c.applied)>.0005||std::abs(c.audioGain-1.)>1e-6){
        audioWasRunning[i]=true;c.audioGain=c.targetGain+gainSmooth*(c.audioGain-c.targetGain);
        const double g=c.externalG,k=1./(6.5*std::sqrt(std::max(1e-12,c.audioGain)));
        const double a1=1./(1.+g*(g+k)),a2=g*a1,a3=g*a2;
#if defined(MB4_DETECTOR_SSE2)
        auto& x=channels[c.owner];const auto filtered=c.externalAudio.tick(x,a1,a2,a3,k);x=_mm_add_pd(x,_mm_mul_pd(_mm_set1_pd(c.audioGain-1.),filtered));
#else
        for(int ch=0;ch<2;++ch){auto& x=wet[c.owner][ch];x+=(c.audioGain-1.)*c.externalAudio.tick(ch,x,a1,a2,a3,k);}
#endif
        deepestGain[c.owner]=std::min(deepestGain[c.owner],c.audioGain);
      }else if(audioWasRunning[i]){c.externalAudio={};c.audioGain=1.;audioWasRunning[i]=false;}
    }
#if defined(MB4_DETECTOR_SSE2)
    for(int b=0;b<4;++b)_mm_storeu_pd(wet[b].data(),channels[b]);
#endif
    if(needMetrics)for(int b=0;b<p.count;++b)deepest[b]=db(deepestGain[b]);
    if constexpr(Internal)for(int b=0;b<p.count;++b){const auto& st=state[b];
      for(auto& m:motion[b]){
        if(m.mix==0.&&m.targetMix==0.&&m.targetDb==0.&&m.gainDb==0.&&m.history==0.)continue;
        m.mix=m.targetMix+motionBlend*(m.mix-m.targetMix);
        m.gainDb=st.recovery.step(m.targetDb,m.gainDb,st.attack,m.history);
        if(m.mix<1e-8)m.mix=0.;
        if(m.mix>0.||m.targetMix>0.){const double g=amp(m.gainDb);
#if defined(MB4_DETECTOR_SSE2)
          const auto previous=_mm_loadu_pd(wet[b].data());
          const auto input=_mm_sub_pd(_mm_mul_pd(_mm_loadu_pd(before[b].data()),_mm_set1_pd(g)),previous);
          const auto u=m.filter[0].tick(input,m.a1,m.a2,m.a3,m.k),v=m.filter[1].tick(u,m.a1,m.a2,m.a3,m.k),w=m.filter[2].tick(v,m.a1,m.a2,m.a3,m.k);
          const auto shape=_mm_add_pd(_mm_sub_pd(_mm_mul_pd(_mm_set1_pd(2.),u),_mm_mul_pd(_mm_set1_pd(3.),v)),w);
          const auto correction=_mm_add_pd(u,_mm_mul_pd(_mm_set1_pd(m.flat),shape));
          _mm_storeu_pd(wet[b].data(),_mm_add_pd(previous,_mm_mul_pd(_mm_set1_pd(m.mix),correction)));
#else
          for(int ch=0;ch<2;++ch){const double u=m.filter[0].tick(ch,before[b][ch]*g-wet[b][ch],m.a1,m.a2,m.a3,m.k);
            const double v=m.filter[1].tick(ch,u,m.a1,m.a2,m.a3,m.k),w=m.filter[2].tick(ch,v,m.a1,m.a2,m.a3,m.k);
            const double correction=u+m.flat*(2.*u-3.*v+w);wet[b][ch]+=m.mix*correction;}
#endif
          if(needMetrics)deepest[b]=std::min(deepest[b],db(deepestGain[b]+m.mix*(g-deepestGain[b])));
        }else m.filter={};
      }
    }
    if(needMetrics)for(int b=0;b<p.count;++b)if(deepest[b]<0.){
      double combined=deepest[b];if constexpr(Internal)if(p.band[b].source==InternalBand&&p.band[b].spectral)combined+=state[b].reduction;
      effective[b]=std::min(effective[b],db(1.+master*state[b].blend*state[b].solo*(amp(combined)-1.)));}
    return true;
  }
  SpectralValues centers()const{SpectralValues g{};for(int i=0;i<valid;++i)g[i*(Internal?1:4)]=float(cells[i].center);return g;}
  SpectralValues gains()const{SpectralValues g{};for(int i=0;i<valid;++i)g[i*(Internal?1:4)]=float(db(cells[i].audioGain));return g;}
};
using SpectralBank=SpectralBankImpl<false>;
using InternalPeakBank=SpectralBankImpl<true>;
