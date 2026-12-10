#pragma once
#include "Engine.h"
#include <atomic>
#include <complex>
#include <cstdint>
namespace mb4 {
constexpr int FFTSize=4096, Bins=FFTSize/2+1;
struct SpectrumFrame { std::array<float,FFTSize> l{},r{},sl{},sr{},ol{},orr{}; double rate=48000; unsigned routeGeneration=0, resetGeneration=0,sequence=0; };
// One audio producer, one UI consumer. Slot ownership transfers via release/acquire.
// No allocations, locks or FFT on the audio thread. Full queue drops new frames.
constexpr int MeterCount=22;
using MeterValues=std::array<float,MeterCount>;
class Telemetry {
  static_assert(std::atomic<unsigned>::is_always_lock_free,"lock-free indices required");
  static_assert(std::atomic<float>::is_always_lock_free,"lock-free meters required");
  std::array<SpectrumFrame,8> queue{}; unsigned producerSlot=0; bool frameCaptureActive=true, fullMeterActive=true;
  std::atomic<unsigned> read{0},write{0},serial{0};
  std::array<std::atomic<float>,MeterCount> meter{};
  std::array<std::atomic<float>,spectralCells> spectralMeter{},internalCenterMeter{};
  std::array<std::atomic<float>,4> glueMeter{},makeupMeter{};
  std::array<double,MeterCount> envelope{}; double rate=48000,decay=0; int pos=0,interval=0;
  std::atomic<unsigned> sideMask{0}, routeGeneration{0}, resetGeneration{0};
  unsigned previousRouteMask=0,previousMainMask=0,frameSequence=0; bool routeKnown=false;
  std::atomic<bool> running{true},duplicateAux{false},visuals{false},analysisFrames{false};
public:
  void setVisualsRequested(bool enabled){visuals.store(enabled,std::memory_order_release);}
  bool visualsRequested()const{return visuals.load(std::memory_order_acquire);}
  void setAnalysisFramesRequested(bool enabled){analysisFrames.store(enabled,std::memory_order_release);}
  bool analysisFramesRequested()const{return analysisFrames.load(std::memory_order_acquire);}
  void reset(double sr){resetGeneration.fetch_add(1,std::memory_order_release);rate=std::max(8000.,sr);decay=pole(350,rate);pos=interval=0;envelope={};sideMask.store(0,std::memory_order_relaxed);for(auto& v:meter)v.store(0,std::memory_order_relaxed);for(auto& v:spectralMeter)v.store(0,std::memory_order_relaxed);for(auto& v:internalCenterMeter)v.store(0,std::memory_order_relaxed);for(auto& v:glueMeter)v.store(0,std::memory_order_relaxed);for(auto& v:makeupMeter)v.store(0,std::memory_order_relaxed);serial.fetch_add(1,std::memory_order_release);}
  void observeTransport(bool playing){const bool old=running.load(std::memory_order_relaxed);if(old==playing)return;reset(rate);running.store(playing,std::memory_order_release);}
  bool transportRunning()const{return running.load(std::memory_order_acquire);}
  void observeDuplicate(bool d){duplicateAux.store(d,std::memory_order_release);}
  bool duplicateSide()const{return duplicateAux.load(std::memory_order_acquire);}
  // Observe real processed bus layout, not reset/transport or meter silence.
  void observeRoute(unsigned mask,unsigned mainMask=3){if(!routeKnown||mask!=previousRouteMask||mainMask!=previousMainMask){routeKnown=true;previousRouteMask=mask;previousMainMask=mainMask;pos=0;envelope[8]=envelope[9]=0;meter[8].store(0,std::memory_order_relaxed);meter[9].store(0,std::memory_order_relaxed);sideMask.store(mask,std::memory_order_relaxed);routeGeneration.fetch_add(1,std::memory_order_release);}else sideMask.store(mask,std::memory_order_relaxed);}
  unsigned resetVersion()const{return resetGeneration.load(std::memory_order_acquire);}
  unsigned routeVersion()const{return routeGeneration.load(std::memory_order_acquire);}
  void push(double l,double r,double ol,double or_,const Quad& gr,double sl=0,double sr=0,unsigned mask=0,const Quad& detector={},const Quad& focus={},const Quad& focusDetector={},const std::array<double,2>* graph=nullptr,bool capture=true,bool fullMeters=true){
    if(!transportRunning())return;
    if(!(mask&1)&&!(mask&2)){sl=sr=0;envelope[8]=envelope[9]=0;}
    sideMask.store(mask,std::memory_order_relaxed);
    if(fullMeters){
    const std::array<double,MeterCount> values{std::abs(l),std::abs(r),std::abs(ol),std::abs(or_),-gr[0],-gr[1],-gr[2],-gr[3],std::abs(sl),std::abs(sr),detector[0],detector[1],detector[2],detector[3],-focus[0],-focus[1],-focus[2],-focus[3],focusDetector[0],focusDetector[1],focusDetector[2],focusDetector[3]};
    for(int j=0;j<MeterCount;++j)envelope[j]=std::max(values[j],envelope[j]*decay);
    }else{
      // Hidden editors still need main/aux activity and output peaks for
      // auto-learning, but the 16 visual-only envelopes are not needed.
      if(fullMeterActive){for(int j=4;j<MeterCount;++j)if(j!=8&&j!=9)envelope[j]=0.;}
      envelope[0]=std::max(std::abs(l),envelope[0]*decay);envelope[1]=std::max(std::abs(r),envelope[1]*decay);
      envelope[2]=std::max(std::abs(ol),envelope[2]*decay);envelope[3]=std::max(std::abs(or_),envelope[3]*decay);
      envelope[8]=std::max(std::abs(sl),envelope[8]*decay);envelope[9]=std::max(std::abs(sr),envelope[9]*decay);
    }
    fullMeterActive=fullMeters;
    if(++interval>=std::max(1,int(rate/60))){for(int j=0;j<MeterCount;++j)meter[j].store(float(envelope[j]),std::memory_order_relaxed);serial.fetch_add(1,std::memory_order_release);interval=0;}
    // A suspended capture is a real discontinuity, never concatenate it
    // with a partial frame. Meter envelopes still run for automatic learning.
    if(!capture){if(frameCaptureActive){pos=0;++frameSequence;frameCaptureActive=false;}return;}
    frameCaptureActive=true;
    auto& building=queue[producerSlot];
    building.l[pos]=float(l);building.r[pos]=float(r);building.sl[pos]=float(sl);building.sr[pos]=float(sr);building.ol[pos]=float(graph?(*graph)[0]:ol);building.orr[pos]=float(graph?(*graph)[1]:or_);
    if(++pos==FFTSize){pos=0;building.sequence=++frameSequence;building.rate=rate;building.routeGeneration=routeVersion();building.resetGeneration=resetVersion();const unsigned next=(producerSlot+1)%queue.size();if(next!=read.load(std::memory_order_acquire)){producerSlot=next;write.store(next,std::memory_order_release);}}
  }
  unsigned meters(MeterValues& dest)const{auto s=serial.load(std::memory_order_acquire);for(int j=0;j<MeterCount;++j)dest[j]=meter[j].load(std::memory_order_relaxed);return s;}
  void publishMakeup(const Quad& g){for(int i=0;i<4;++i)makeupMeter[i].store(float(g[i]),std::memory_order_relaxed);}
  Quad makeupGains()const{Quad g{};for(int i=0;i<4;++i)g[i]=makeupMeter[i].load(std::memory_order_relaxed);return g;}
  void publishGlue(const Quad& g){for(int i=0;i<4;++i)glueMeter[i].store(float(g[i]),std::memory_order_relaxed);}
  Quad glueGains()const{Quad g{};for(int i=0;i<4;++i)g[i]=glueMeter[i].load(std::memory_order_relaxed);return g;}
  void publishSpectral(const SpectralValues& gains){for(int i=0;i<spectralCells;++i)spectralMeter[i].store(gains[i],std::memory_order_relaxed);}
  void publishInternalCenters(const SpectralValues& hz){for(int i=0;i<spectralCells;++i)internalCenterMeter[i].store(hz[i],std::memory_order_relaxed);}
  SpectralValues internalCenters()const{SpectralValues g{};for(int i=0;i<spectralCells;++i)g[i]=internalCenterMeter[i].load(std::memory_order_relaxed);return g;}
  SpectralValues spectralGains()const{SpectralValues g{};for(int i=0;i<spectralCells;++i)g[i]=spectralMeter[i].load(std::memory_order_relaxed);return g;}
  unsigned sideChannels()const{return sideMask.load(std::memory_order_relaxed);}
  bool popNext(SpectrumFrame& f){auto r=read.load(std::memory_order_relaxed);if(r==write.load(std::memory_order_acquire))return false;f=queue[r];read.store((r+1)%queue.size(),std::memory_order_release);return true;}
  bool popLatest(SpectrumFrame& f){bool got=false;auto r=read.load(std::memory_order_relaxed);const auto w=write.load(std::memory_order_acquire);while(r!=w){f=queue[r];r=(r+1)%queue.size();read.store(r,std::memory_order_release);got=true;}return got;}
};
// UI-thread FFT. Two channel powers are averaged, so anti-phase stereo is visible.
template<int N> class SpectrumT {
  static_assert(N>0&&(N&(N-1))==0,"radix two FFT required");
  static constexpr int K=N/2+1;
  std::array<std::complex<double>,N> work{};
  // All plans are immutable and shared between plugin instances. Keep the
  // original twiddle recurrence and summation order (no FFT approximation).
  struct Plan {
    std::array<double,N> window{};
    std::array<unsigned,N> reversal{};
    std::array<std::complex<double>,N-1> twiddles{};
    double sum=0.;
    Plan(){for(int i=0;i<N;++i){window[i]=.5-.5*std::cos(2*pi*i/(N-1));sum+=window[i];}
      for(unsigned i=1,j=0;i<N;++i){unsigned bit=N>>1;for(;j&bit;bit>>=1)j^=bit;j^=bit;reversal[i]=j;}
      for(int len=2;len<=N;len*=2){const auto step=std::polar(1.,-2*pi/len);std::complex<double> w(1,0);for(int j=0;j<len/2;++j){twiddles[len/2-1+j]=w;w*=step;}}
    }
  };
  static const Plan& plan(){static const Plan value;return value;}
  void transform(const std::array<float,N>& samples){const auto& p=plan();
    for(int i=0;i<N;++i)work[i]={samples[i]*p.window[i],0};
    for(unsigned i=1;i<N;++i){const unsigned j=p.reversal[i];if(i<j)std::swap(work[i],work[j]);}
    for(int len=2;len<=N;len*=2)for(int i=0;i<N;i+=len)for(int j=0;j<len/2;++j){auto u=work[i+j],v=work[i+j+len/2]*p.twiddles[len/2-1+j];work[i+j]=u+v;work[i+j+len/2]=u-v;}
  }
public:
  SpectrumT(){(void)plan();}
  std::array<float,K> analyzePair(const std::array<float,N>& l,const std::array<float,N>& r){std::array<float,K> power{};transform(l);for(int i=0;i<K;++i)power[i]=float(std::norm(work[i]));transform(r);for(int i=0;i<K;++i){double scale=(i==0||i==K-1?1.:2.)/plan().sum;power[i]=float(10*std::log10(std::max(1e-16,(power[i]+std::norm(work[i]))*.5*scale*scale)));}return power;}
};
class Spectrum:public SpectrumT<FFTSize>{
public:
  std::array<float,Bins> analyze(const SpectrumFrame& f,bool side=false){return analyzePair(side?f.sl:f.l,side?f.sr:f.r);}
  std::array<float,Bins> analyzeOutput(const SpectrumFrame& f){return analyzePair(f.ol,f.orr);}
};
// Optional long-window learning only. Live graph stays on its original FFT.
// Reject noncontiguous or stale frames; all extra transforms run in UI code.
constexpr int LearnFFTSize=16384, LearnBins=LearnFFTSize/2+1;
class LongSpectrum {
  SpectrumT<LearnFFTSize> fft;
  std::array<float,LearnFFTSize> l{},r{},sl{},sr{};
  unsigned previous=0,route=0,epoch=0;double rate=0;int pos=0;
public:
  void clear(){pos=0;previous=0;rate=0;}
  bool append(const SpectrumFrame& f,bool internal){
    if(f.rate!=rate||f.routeGeneration!=route||f.resetGeneration!=epoch||f.sequence!=previous+1){pos=0;}
    rate=f.rate;route=f.routeGeneration;epoch=f.resetGeneration;previous=f.sequence;
    std::copy(f.l.begin(),f.l.end(),l.begin()+pos);std::copy(f.r.begin(),f.r.end(),r.begin()+pos);
    const auto& a=internal?f.l:f.sl;const auto& b=internal?f.r:f.sr;
    std::copy(a.begin(),a.end(),sl.begin()+pos);std::copy(b.begin(),b.end(),sr.begin()+pos);
    pos+=FFTSize;if(pos!=LearnFFTSize)return false;pos=0;return true;
  }
  std::array<float,LearnBins> main(){return fft.analyzePair(l,r);}
  std::array<float,LearnBins> side(){return fft.analyzePair(sl,sr);}
};
// Give the normal spectrum range most of the graph height while retaining deep thresholds.
inline double spectrumPosition(double db){return db< -90?std::clamp((db+120.)/30.,0.,1.)*.10:.10+.90*std::clamp((db+90.)/102.,0.,1.);}
inline double graphPosition(double hz){return std::log(std::clamp(hz,20.,20000.)/20.)/std::log(1000.);}
inline double graphFrequency(double x){return 20.*std::pow(1000.,std::clamp(x,0.,1.));}
}
