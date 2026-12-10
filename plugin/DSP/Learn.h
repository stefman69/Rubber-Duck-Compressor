#pragma once
#include "Telemetry.h"
#include <atomic>
#include <cstdint>
#include <vector>
namespace mb4 {
// 20 ms non-overlapping windows. 8 seconds of processed audio, no FFT or
// allocations on the audio thread. Statistics use the actual detector filters.
constexpr int LearnWindows=400;
struct LearnWindow { Quad main{},side{},peak{},focusPeak{}; double mainPeak=0,sidePeak=0; Quad narrowPeak{},mainBandPeak{}; bool narrowMeasured=false,mainPeakMeasured=false; Quad mainLinkedPower{}; bool linkedPowerMeasured=false; Quad narrowLower{}; };
struct LearnData { unsigned token=0; bool disconnected=false; std::array<LearnWindow,LearnWindows> windows{}; };
struct FocusGuess { double hz=0,q=3,depth=6,width=0; bool broadBass=false,combined=false,moving=false; double threshold=1.; };
using FocusPlan=std::array<FocusGuess,4>;
enum class SignalKind { Unknown, ShortHits, SustainedLow, MidrangePhrases, MixedBed, Steady };
struct SignalCharacter { SignalKind kind=SignalKind::Unknown; double duty=0,strongDuty=0,medianRunMs=0,intervalMs=0,crest=0,spread=0,lowShare=0,midShare=0,highShare=0,spectralCoverage=0; bool spectral=false,localTriggerTiming=false; };
inline const char* signalKindName(SignalKind k){switch(k){case SignalKind::ShortHits:return "Short hits";case SignalKind::SustainedLow:return "Sustained low end";case SignalKind::MidrangePhrases:return "Midrange phrases";case SignalKind::MixedBed:return "Mixed / layered";case SignalKind::Steady:return "Steady";default:return "Uncertain";}}
struct GuessBand { FocusGuess focus{}; bool selected=false; double threshold=-18,ratio=1,attack=10,release=100,knee=6,range=0,overlap=0,peak=-120,glue=0,autoMakeup=0,mix=1.,warmth=0.; int source=ExternalBand; SignalCharacter character{}; double detectorPeak=-120., detectorCorrection=0.; bool detectorCalibrated=false,wide=false; double learnedLiftScale=1.; };
enum class GuessStatus { NoSignal, NoOverlap, Ready };
struct Guess { GuessStatus status=GuessStatus::NoSignal; std::array<GuessBand,4> bands{}; int activeWindows=0; bool transient=false; std::array<double,2> peakHz{}; int peakCount=0; };
// Single UI producer of requests, audio producer of result, single UI consumer.
// Result slot is immutable while ready is true; tokens reject canceled results.
struct LearnRequest { unsigned token=0;bool overrideCross=false,internal=false;std::array<double,3> cross{}; FocusPlan focus{}; };
class Learner {
  static_assert(std::atomic<unsigned>::is_always_lock_free&&std::atomic<int>::is_always_lock_free&&std::atomic<bool>::is_always_lock_free,"lock-free learning request fields required");
  std::atomic<unsigned> request{0},progress{0};std::atomic<bool> hasCross{false}, internalMode{false};std::array<std::atomic<int>,3> requestedCross{{120,800,4000}};std::atomic<bool> ready{false};
  std::array<std::atomic<int>,4> requestedHz{},requestedQ{};
  unsigned serial=0,active=0;bool finished=false,published=false;
  int pos=0,frames=0,windowSize=960;double rate=48000;
  std::array<double,3> cross{};LearnData capture{},mailbox{};LearnWindow window{};
  void restart(unsigned id,double sr,const std::array<double,3>& x){active=id;rate=sr;cross=x;finished=false;published=false;pos=frames=0;windowSize=std::max(1,int(std::round(sr*.020)));capture.token=id;capture.disconnected=false;window={};progress.store(0,std::memory_order_relaxed);}
public:
  // Sequentially consistent publication and snapshot of the small request.
  // A matching nonzero token brackets all metadata reads; no spin or lock.
  unsigned start(bool internal=false){request.store(0,std::memory_order_seq_cst);internalMode.store(internal,std::memory_order_seq_cst);hasCross.store(false,std::memory_order_seq_cst);if(++serial==0)++serial;request.store(serial,std::memory_order_seq_cst);return serial;}
  unsigned start(const std::array<double,3>& x,const FocusPlan& focus={},bool internal=false){request.store(0,std::memory_order_seq_cst);internalMode.store(internal,std::memory_order_seq_cst);for(int i=0;i<3;++i)requestedCross[i].store(int(std::round(x[i])),std::memory_order_seq_cst);for(int b=0;b<4;++b){requestedHz[b].store(int(std::round(focus[b].hz)),std::memory_order_seq_cst);requestedQ[b].store(int(std::round(focus[b].q*100)),std::memory_order_seq_cst);}hasCross.store(true,std::memory_order_seq_cst);if(++serial==0)++serial;request.store(serial,std::memory_order_seq_cst);return serial;}
  LearnRequest requested()const{LearnRequest r;r.token=request.load(std::memory_order_seq_cst);if(!r.token)return r;r.internal=internalMode.load(std::memory_order_seq_cst);r.overrideCross=hasCross.load(std::memory_order_seq_cst);if(r.overrideCross)for(int i=0;i<3;++i)r.cross[i]=requestedCross[i].load(std::memory_order_seq_cst);if(r.overrideCross)for(int b=0;b<4;++b){r.focus[b].hz=requestedHz[b].load(std::memory_order_seq_cst);r.focus[b].q=requestedQ[b].load(std::memory_order_seq_cst)/100.;}if(request.load(std::memory_order_seq_cst)!=r.token)return {};return r;}
  void cancel(){request.store(0,std::memory_order_seq_cst);}
  int percent()const{return request.load(std::memory_order_acquire)?int(progress.load(std::memory_order_relaxed)*100/LearnWindows):0;}
  void resetAudio(){active=0;finished=false;}
  bool beginBlock(double sr,const std::array<double,3>& x,bool connected){return beginBlock(sr,x,connected,requested().token);}
  bool beginBlock(double sr,const std::array<double,3>& x,bool connected,unsigned id){
    if(!id||request.load(std::memory_order_acquire)!=id){active=0;return false;}
    if(id!=active||sr!=rate||x!=cross)restart(id,sr,x);
    if(finished){if(!published&&!ready.load(std::memory_order_acquire)){mailbox=capture;published=true;ready.store(true,std::memory_order_release);}
      return false;}
    // Keep waiting for audio even if disconnected, so routing can be established.
    // A fully silent/no-aux capture reports no signal rather than applying a guess.
    if(!connected)capture.disconnected=true;
    return true;
  }
  bool capturing()const{return active!=0&&!finished&&request.load(std::memory_order_relaxed)==active;} // audio-thread only, after successful beginBlock
  void push(const AnalysisSample& s){if(!capturing())return;for(int i=0;i<4;++i){window.main[i]+=s.mainPower[i];window.mainLinkedPower[i]+=s.mainLinkedPower[i];window.side[i]+=s.sidePower[i];window.peak[i]=std::max(window.peak[i],s.sidePeak[i]);window.focusPeak[i]=std::max(window.focusPeak[i],s.focusPeak[i]);if(s.mainPeakMeasured)window.mainBandPeak[i]=std::max(window.mainBandPeak[i],s.mainBandPeak[i]);}window.mainPeakMeasured|=s.mainPeakMeasured;window.linkedPowerMeasured|=s.linkedPowerMeasured;if(s.narrowMeasured){window.narrowMeasured=true;for(int i=0;i<4;++i){window.narrowPeak[i]=std::max(window.narrowPeak[i],s.narrowPeak[i]);window.narrowLower[i]=std::max(window.narrowLower[i],s.narrowLower[i]);}}window.mainPeak=std::max(window.mainPeak,s.mainPeak);window.sidePeak=std::max(window.sidePeak,s.fullSidePeak);
    if(++frames==windowSize){for(int i=0;i<4;++i){window.main[i]/=frames;window.mainLinkedPower[i]/=frames;window.side[i]/=frames;}capture.windows[pos++]=window;window={};frames=0;progress.store(unsigned(pos),std::memory_order_relaxed);if(pos==LearnWindows){finished=true;if(!ready.load(std::memory_order_acquire)){mailbox=capture;published=true;ready.store(true,std::memory_order_release);}}}
  }
  bool take(LearnData& out){if(!ready.load(std::memory_order_acquire))return false;out=mailbox;ready.store(false,std::memory_order_release);return true;}
};
inline double quantile(std::array<double,LearnWindows>& a,int count,double q){if(!count)return 0;int i=std::clamp(int(std::round((count-1)*q)),0,count-1);std::nth_element(a.begin(),a.begin()+i,a.begin()+count);return a[i];}
// UI-only accumulation of raw unsmoothed FFT power over active sidechain frames.
// Relative gating excludes silence; frame power is averaged, never peak-held.
struct PeakProfile {
  std::vector<double> main=std::vector<double>(Bins),side=std::vector<double>(Bins); double rate=0; int frames=0;
  // Per-frame simultaneous bass overlap; separate averages lose moving conflicts.
  std::vector<double> joint, visits;
  double mainTotal=0,sideTotal=0;
  int bassMotionFrames=0;double bassMotionMean=0,bassMotionM2=0;
  int bins()const{return int(main.size());}int fftSize()const{return (bins()-1)*2;}
  void clear(){main.assign(Bins,0.);side.assign(Bins,0.);rate=0;frames=0;joint.clear();visits.clear();mainTotal=sideTotal=0;bassMotionFrames=0;bassMotionMean=bassMotionM2=0;}
  template<size_t N> void add(const std::array<float,N>& m,const std::array<float,N>& s,double sr){
    if(rate!=sr||main.size()!=N){main.assign(N,0.);side.assign(N,0.);frames=0;rate=sr;joint.clear();visits.clear();mainTotal=sideTotal=0;bassMotionFrames=0;bassMotionMean=bassMotionM2=0;}
    double strongest=-160.;for(int i=1;i<bins();++i)if(i*sr/fftSize()>=20&&i*sr/fftSize()<=20000)strongest=std::max(strongest,double(s[i]));
    if(strongest < -65.)return;
    const int bassHi=std::min(bins()-1,int(160.*fftSize()/sr));
    if(joint.size()!=size_t(bassHi+1)){joint.assign(bassHi+1,0.);visits.assign(bassHi+1,0.);}
    const int lo=std::max(1,int(std::ceil(20.*fftSize()/sr)));
    // Compute each power only once. These are UI/idle-thread analysis frames.
    double maxM=-160.; for(int i=lo;i<bins()&&hz(i)<=20000.;++i)maxM=std::max(maxM,double(m[i]));
    double frameBass=0,frameBassLog=0;
    for(int i=1;i<bins();++i){const double a=std::pow(10.,m[i]/10.),b=std::pow(10.,s[i]/10.);main[i]+=a;side[i]+=b;
      if(i>=lo&&hz(i)<=20000.){mainTotal+=a;sideTotal+=b;}
      if(i>=lo&&i<=bassHi&&m[i]>=std::max(-75.,maxM-36.)&&s[i]>=std::max(-65.,strongest-36.)){const double shared=std::sqrt(a*b);joint[i]+=shared;visits[i]+=1.;frameBass+=shared;frameBassLog+=shared*std::log2(hz(i));}}
    if(frameBass>1e-12){const double centroid=frameBassLog/frameBass;const double delta=centroid-bassMotionMean;++bassMotionFrames;bassMotionMean+=delta/bassMotionFrames;bassMotionM2+=delta*(centroid-bassMotionMean);}
    ++frames;
  }
  std::array<int,2> peaks()const{
    std::array<int,2> out{-1,-1};if(frames<3||rate<=0)return out;
    const int lo=std::max(1,int(std::ceil(20*fftSize()/rate))),hi=std::min(bins()-2,int(20000*fftSize()/rate));
    for(int i=lo;i<=hi;++i)if(side[i]>=side[i-1]&&side[i]>side[i+1]&&(out[0]<0||side[i]>side[out[0]]))out[0]=i;
    if(out[0]<0||side[out[0]]/frames<1e-7){out[0]=-1;return out;}
    for(int i=lo;i<=hi;++i){if(i==out[0]||side[i]<side[out[0]]*.2511886||std::abs(i-out[0])<3||std::abs(std::log2(double(i)/out[0]))<1./3.)continue;
      if(side[i]>=side[i-1]&&side[i]>side[i+1]&&(out[1]<0||side[i]>side[out[1]]))out[1]=i;}
    return out;
  }
  double hz(int i)const{return i*rate/fftSize();}
  double refinedHz(int i)const{if(i<=0||i>=bins()-1)return hz(i);const double a=std::log(std::max(side[i-1],1e-30)),b=std::log(std::max(side[i],1e-30)),c=std::log(std::max(side[i+1],1e-30));const double den=a-2*b+c;return (i+(den< -1e-9?std::clamp(.5*(a-c)/den,-.5,.5):0.))*rate/fftSize();}
  bool mainNear(int bin)const{if(bin<0)return false;const int a=std::max(1,std::min(bin-2,int(bin/std::pow(2.,1./3.)))),b=std::min(bins()-1,std::max(bin+2,int(std::ceil(bin*std::pow(2.,1./3.)))));double local=0,largest=0;for(int i=1;i<bins();++i){largest=std::max(largest,main[i]);if(i>=a&&i<=b)local=std::max(local,main[i]);}return frames>0&&local/frames>1e-8&&local>=largest*.0031623;}
};
// UI-only region search. Narrow peaks retain the original close-maximum
// rule. Broad conflicts may instead match a substantial shared half-power
// region, even when the two maxima are offset. Ranking rewards width without
// allowing wide, weak spectral tails to dominate a strong narrow peak.
struct Conflict { int bin=-1; double strength=0, mass=0, score=0, widthHz=0, centerHz=0, widthOct=0; bool broadBass=false, moving=false; };
inline std::vector<Conflict> conflictRegions(const PeakProfile& p){
  std::vector<Conflict> out;if(p.frames<3||p.rate<=0)return out;
  const int lo=std::max(1,int(std::ceil(20*p.fftSize()/p.rate))),hi=std::min(p.bins()-2,int(std::min(20000.,p.rate*.45)*p.fftSize()/p.rate));
  double mm=0,ss=0,mt=0,st=0;for(int k=lo;k<=hi;++k){mm=std::max(mm,p.main[k]);ss=std::max(ss,p.side[k]);mt+=p.main[k];st+=p.side[k];}
  if(mm/p.frames<1e-8||ss/p.frames<1e-8)return out;
  for(int k=lo;k<=hi;++k){
    if(p.side[k]<p.side[k-1]||p.side[k]<=p.side[k+1]||p.side[k]/p.frames<1e-8)continue;
    const int radius=std::max(1,int(std::round(k*.045)));double local=0;
    for(int j=std::max(lo,k-radius);j<=std::min(hi,k+radius);++j)if(p.main[j]>=p.main[j-1]&&p.main[j]>p.main[j+1])local=std::max(local,p.main[j]);
    int left=k,right=k;const double half=p.side[k]*.5;
    while(left>lo&&p.side[left-1]>=half)--left;
    while(right<hi&&p.side[right+1]>=half)++right;
    // A resolved broad lobe is at least three bins, not just one FFT bin
    // and its Hann-window leakage. Require overlap with a genuine main peak.
    double broadMain=0;for(int j=left;j<=right;++j)if(p.main[j]>=p.main[j-1]&&p.main[j]>p.main[j+1])broadMain=std::max(broadMain,p.main[j]);
    double area=0,sideArea=0,weighted=0;int shared=0;
    if(broadMain/p.frames>=1e-8)for(int j=left;j<=right;++j){
      const double w=std::sqrt((p.main[j]/mm)*(p.side[j]/ss));sideArea+=p.side[j]/ss;
      if(p.main[j]>=broadMain*.25){area+=w;weighted+=w*std::log(p.hz(j));++shared;}
    }
    const bool broad=right-left>=2&&shared>=3&&area>=.25*std::sqrt(broadMain/mm)*sideArea;
    if(broad)local=std::max(local,broadMain);
    if(local/p.frames<1e-8)continue;
    Conflict c;c.bin=k;c.strength=std::sqrt(std::clamp(local/mm,0.,1.)*std::clamp(p.side[k]/ss,0.,1.));
    c.mass=std::sqrt((local/mt)*(p.side[k]/st));c.centerHz=p.refinedHz(k);
    if(broad){c.mass=std::max(c.mass,area*std::sqrt(mm*ss/(mt*st)));c.centerHz=std::exp(weighted/area);c.widthHz=(right-left+1)*p.rate/p.fftSize();c.widthOct=std::log2((p.hz(right)+p.rate/p.fftSize()*.5)/std::max(20.,p.hz(left)-p.rate/p.fftSize()*.5));}
    c.score=c.strength*(1.+(broad?std::min(1.0,.20*(shared-2)):0.));
    if(c.strength>=.065&&c.mass>=.004)out.push_back(c);
  }
  // R021: resolve broad bass overlap from the shared power envelope itself.
  // A kick lobe need not have a coincident maximum in the target. Measure a
  // contiguous common-energy region, not the count of FFT bins alone.
  if(p.rate/p.fftSize()<=12.){
    const int bassHi=std::min(hi,int(150.*p.fftSize()/p.rate));
    std::vector<double> shared(p.bins(),0.);
    for(int k=lo;k<=bassHi;++k)if(p.main[k]/mm>=.025&&p.side[k]/ss>=.025&&p.main[k]/p.frames>=1e-8&&p.side[k]/p.frames>=1e-8)shared[k]=std::sqrt(p.main[k]/mm*p.side[k]/ss);
    for(int k=lo;k<=bassHi;++k){
      if(shared[k]<.14||shared[k]<shared[k-1]||shared[k]<=shared[k+1])continue;
      int l=k,r=k;while(l>lo&&shared[l-1]>=shared[k]*.32)--l;while(r<bassHi&&shared[r+1]>=shared[k]*.32)++r;
      const double df=p.rate/p.fftSize();const double lower=std::max(20.,p.hz(l)-df*.5),upper=p.hz(r)+df*.5;
      const double oct=std::log2(upper/lower);
      // At least 20 Hz AND a substantial octave span, above FFT leakage width.
      if(r-l<3||upper-lower<std::max(20.,4.*df)||oct<.32)continue;
      double mass=0,mp=0,sp=0,w=0;for(int j=l;j<=r;++j){mass+=shared[j];mp+=p.main[j];sp+=p.side[j];w+=shared[j]*std::log(p.hz(j));}
      if(mp/mt<.018||sp/st<.018||mass<=0)continue;
      Conflict c;c.bin=k;c.strength=shared[k];c.mass=std::sqrt(mp/mt*sp/st);c.centerHz=std::exp(w/mass);c.widthHz=upper-lower;c.widthOct=oct;c.broadBass=true;
      c.score=c.strength+1.8*std::sqrt(c.mass)+.35*std::min(1.,oct);
      // Replace narrow maxima inside the same broad conflict, not other lobes.
      out.erase(std::remove_if(out.begin(),out.end(),[&](const Conflict& a){return a.centerHz>=lower&&a.centerHz<=upper;}),out.end());
      out.push_back(c);k=r;
    }
  }
  // R023: moving bass conflicts are defined by simultaneous overlap occupancy,
  // not by coincident maxima of separately averaged spectra. A lobe that
  // sweeps through adjacent bins can be important even with a low mean peak.
  if(p.joint.size()>2&&p.rate/p.fftSize()<=12.&&p.mainTotal>0&&p.sideTotal>0&&p.bassMotionFrames>=3&&p.bassMotionM2/p.bassMotionFrames>=.01){
    const int end=std::min(int(p.joint.size())-1,hi);const double df=p.rate/p.fftSize();
    double top=0;for(int k=lo;k<=end;++k)top=std::max(top,p.joint[k]);
    const double total=std::sqrt(p.mainTotal*p.sideTotal);
    auto viable=[&](int k){return k>=lo&&k<=end&&top>0&&p.visits[k]>=std::max(3.,p.frames*.06)&&p.joint[k]>=top*.035&&p.joint[k]/total>=.00015;};
    for(int l=lo;l<=end;){if(!viable(l)){++l;continue;}int r=l;while(r<end&&viable(r+1))++r;
      // Bridge a single resolution-bin hole only, never a separated bass lobe.
      while(r+2<=end&&viable(r+2)&&df<=6.){r+=2;while(r<end&&viable(r+1))++r;}
      // A moving lobe may dwell at its end points. Connect a small valley
      // between two resolved broad components, but not two narrow tones.
      if(df<=6.&&r-l>=4){int next=r+1;while(next<=end&&!viable(next)&&p.hz(next)-p.hz(r)<=22.)++next;
        if(next<=end&&viable(next)&&p.hz(next)-p.hz(r)<=22.){int tail=next;while(tail<end&&viable(tail+1))++tail;
          if(tail-next>=4&&std::log2(p.hz(tail)/p.hz(l))<=1.85)r=tail;}}
      double sum=0,w=0,peak=0;int kmax=l;for(int k=l;k<=r;++k){const double z=p.joint[k];sum+=z;w+=z*std::log(p.hz(k));if(z>peak){peak=z;kmax=k;}}
      const double lower=std::max(20.,p.hz(l)-df*.5),upper=p.hz(r)+df*.5,oct=std::log2(upper/lower);
      if(r-l>=3&&upper-lower>=std::max(25.,4.*df)&&oct>=.35&&sum/total>=.012&&peak>0){
        Conflict c;c.bin=kmax;c.centerHz=std::exp(w/sum);c.widthHz=upper-lower;c.widthOct=oct;c.mass=sum/total;
        c.strength=std::clamp(peak/std::sqrt(mm*ss),.09,1.);c.broadBass=true;c.moving=true;
        c.score=c.strength+2.6*std::sqrt(c.mass)+.55*std::min(1.5,oct);
        out.erase(std::remove_if(out.begin(),out.end(),[&](const Conflict& a){return a.centerHz>=lower&&a.centerHz<=upper;}),out.end());out.push_back(c);
      }l=r+1;
    }
  }
  std::sort(out.begin(),out.end(),[](const Conflict& a,const Conflict& b){return a.score==b.score?a.bin<b.bin:a.score>b.score;});
  // Several local maxima on the same wide lobe are not independent targets.
  std::vector<Conflict> distinct;for(const auto& c:out){bool merged=false;for(const auto& d:distinct){const double dist=std::abs(c.centerHz-d.centerHz);if(dist<=std::max(p.rate/p.fftSize(),.5*std::max(c.widthHz,d.widthHz))||std::abs(std::log2(c.centerHz/d.centerHz))<.15){merged=true;break;}}if(!merged)distinct.push_back(c);}
  return distinct;
}
inline std::array<Conflict,4> conflicts(const PeakProfile& p,const std::array<double,3>& cross,int count){
  std::array<Conflict,4> out{};
  for(const auto& c:conflictRegions(p)){auto& b=out[bandAt(c.centerHz,cross,count)];const double mass=b.mass+c.mass;if(c.score>b.score)b=c;b.mass=mass;}
  return out;
}
// Keep the existing parameter ranges and one focus per band. Search legal
// crossover positions between the strongest distinct regions, maximizing
// independently addressable conflicts rather than the tallest peak alone.
inline std::array<double,3> separateConflicts(const PeakProfile& p,std::array<double,3> start,int count){
  const auto regions=conflictRegions(p);if(regions.empty()||count<2)return start;
  const int n=std::min(12,int(regions.size()));std::vector<double> centers;
  for(int i=0;i<n;++i)if(regions[i].strength>=.09)centers.push_back(regions[i].centerHz);
  if(centers.empty())return start;std::sort(centers.begin(),centers.end());
  auto objective=[&](const std::array<double,3>& x){Quad best{},margin{};for(int i=0;i<n;++i){const auto& r=regions[i];if(r.strength<.09)continue;int b=bandAt(r.centerHz,x,count);double gap=1.;for(int j:boundaryIndices(count))if(j>=0)gap=std::min(gap,std::abs(std::log2(r.centerHz/x[j])));if(r.score>best[b]){best[b]=r.score;margin[b]=std::clamp((gap-std::min(.5,r.widthOct*.5))/.20,0.,1.);}}double v=0;for(int b=0;b<count;++b)if(best[b]>0)v+=best[b]+.15+.08*margin[b];return v;};
  std::vector<double> trials;for(double f:centers){trials.push_back(f*std::exp2(-.25));trials.push_back(f*std::exp2(.25));}for(const auto& r:regions)if(r.broadBass){trials.push_back(r.centerHz*std::exp2(std::min(.8,r.widthOct*.5)+.20));trials.push_back(r.centerHz*std::exp2(-std::min(.8,r.widthOct*.5)-.20));}
  for(size_t j=1;j<centers.size();++j)trials.push_back(std::sqrt(centers[j-1]*centers[j]));
  double best=objective(start);
  for(int pass=0;pass<3;++pass)for(int i:boundaryIndices(count)){if(i<0)continue;auto chosen=start;
    for(double f:trials){auto trial=start;trial[i]=f;trial=safeCross(trial);trial[i]=std::round(trial[i]);double score=objective(trial);if(score>best+1e-9){best=score;chosen=trial;}}start=chosen;}
  return start;
}
// UI-only: compare simultaneous pre-gain band power, reject weak/unrelated bands,
// choose moderate peak-mode external-band settings, never invent missing audio.
inline Guess recommend(const LearnData& d,const PeakProfile* profile=nullptr,const std::array<double,3>& cross={120,800,4000},int count=4){
  count=std::clamp(count,1,4);
  Guess g;Quad mp{},sp{};int sideWindows=0;double maxSide=0,maxMain=0;for(auto& w:d.windows){maxSide=std::max(maxSide,w.sidePeak);maxMain=std::max(maxMain,w.mainPeak);}
  const double sideGate=std::max(amp(-65),maxSide*.035),mainGate=std::max(amp(-75),maxMain*.01);
  for(auto& w:d.windows){if(w.sidePeak>=sideGate)++sideWindows;if(w.sidePeak<sideGate||w.mainPeak<mainGate)continue;++g.activeWindows;for(int b=0;b<4;++b){mp[b]+=w.main[b];sp[b]+=w.side[b];}}
  if(d.disconnected||sideWindows<10||maxMain<amp(-75)||maxSide<amp(-65))return g;
  g.status=GuessStatus::NoOverlap;if(g.activeWindows<10)return g;
  double mt=0,st=0;for(int b=0;b<4;++b){mt+=mp[b];st+=sp[b];}if(mt<=1e-18||st<=1e-18)return g;
  const bool spectral=profile&&profile->frames>=3&&profile->rate>0;
  const auto conflict=spectral?conflicts(*profile,cross,count):std::array<Conflict,4>{};
  Quad scores{};double strongest=0;for(int b=0;b<count;++b){const double m=mp[b]/mt,v=sp[b]/st;
    if(m>=.003&&v>=.003){
      if(spectral){if(conflict[b].strength>=.065&&conflict[b].mass>=.004)scores[b]=std::sqrt(m*v)*(.4+.6*conflict[b].strength)*(conflict[b].broadBass?1.6:1.);}
      else if(m>=.015&&v>=.015)scores[b]=std::sqrt(m*v);
    }strongest=std::max(strongest,scores[b]);}
  if(strongest<=0)return g;
  // Classify short, repeated events from the full-range envelope; continuous
  // audio instead uses the broad overlap method. Short events use the strongest
  // recurring frequency peak and at most one distinct peak within 6 dB.
  std::array<double,LearnWindows> eventRuns{};int nrFull=0,runFull=0;
  const double eventGate=std::max(sideGate,maxSide*.16);
  for(auto& w:d.windows){if(w.sidePeak>=eventGate)++runFull;else if(runFull){eventRuns[nrFull++]=runFull*20.;runFull=0;}}
  if(runFull)eventRuns[nrFull++]=runFull*20.;
  g.transient=nrFull>=2&&quantile(eventRuns,nrFull,.5)<=140.&&sideWindows<LearnWindows*.80;
  std::array<bool,4> dominant{};
  if(g.transient&&spectral)for(int i:profile->peaks()){if(i<0)continue;double hz=profile->refinedHz(i);g.peakHz[g.peakCount++]=hz;int b=bandAt(hz,cross,count);if(scores[b]>0)dominant[b]=true;}
  // Assess every active band; dominant transient peaks get a full-range trigger.
  for(int b=0;b<count;++b){if(scores[b]<=0)continue;
    const bool full=g.transient&&dominant[b];
    std::array<double,LearnWindows> peaks{},runs{},gaps{};int n=0,nr=0,ng=0,run=0,gap=0;double top=0;for(auto& w:d.windows)top=std::max(top,full?w.sidePeak:w.peak[b]);const double bandGate=std::max(amp(-65),top*.10);
    double peakPower=0,meanPower=0;for(auto& w:d.windows){const double trigger=full?w.sidePeak:w.peak[b];const bool on=trigger>=bandGate&&w.sidePeak>=sideGate;
      if(on){if(gap&&nr)gaps[ng++]=gap*20.;gap=0;++run;if(w.mainPeak>=mainGate&&w.main[b]>=std::max(1e-12,mp[b]/std::max(1,g.activeWindows)*.01)){peaks[n++]=db(trigger);peakPower+=trigger*trigger;meanPower+=w.side[b];}}
      else {if(run){runs[nr++]=run*20.;run=0;}++gap;}}
    if(run)runs[nr++]=run*20.;if(n<10)continue;
    auto& q=g.bands[b];q.selected=true;q.overlap=scores[b];q.peak=quantile(peaks,n,.70);
    const double duration=quantile(runs,nr,.5), spacing=ng?quantile(gaps,ng,.5):180.;
    const double crest=10*std::log10(std::max(1.,peakPower/std::max(meanPower,1e-18)));
    q.character.kind=g.transient?SignalKind::ShortHits:SignalKind::MixedBed;
    q.character.crest=std::clamp(crest,0.,40.);
    q.character.medianRunMs=duration;
    q.character.intervalMs=ng?duration+spacing:0.;
    q.character.duty=std::clamp(double(n)/LearnWindows,0.,1.);
    double triggerOnMs=0.;for(int i=0;i<nr;++i)triggerOnMs+=runs[i];
    q.character.strongDuty=std::clamp(triggerOnMs/(20.*LearnWindows),0.,1.);
    q.character.spread=std::max(0.,q.peak-quantile(peaks,n,.30));
    const double weight=std::clamp(scores[b]/strongest,0.,1.);const double desired=g.transient?(dominant[b]?6.+6.*weight:2.+6.*weight):2.+5.*weight;
    q.source=full?ExternalFull:ExternalBand;q.ratio=std::round(((g.transient?4.:2.5)+(g.transient?4.:2.)*weight)*10)/10.;q.knee=g.transient?2.:6.;q.range=std::round((desired+4.)*10)/10.;
    q.threshold=std::clamp(std::round((q.peak-desired/(1.-1./q.ratio))*10)/10.,-60.,0.);
    q.attack=std::clamp(std::round((g.transient||duration<=60||crest>11?2.:duration*.07)*10)/10.,1.,20.);
    q.release=std::clamp(std::round(std::min(duration*.8+45.,spacing*.7+40.)),60.,300.);
    if(conflict[b].broadBass){q.attack=std::min(q.attack,3.);q.release=std::max(q.release,80.);}
    g.status=GuessStatus::Ready;
  }
  return g;
}
// Named sidechain models use the timing of the actual chosen detector. The
// full-range transient flag is useful for finding conflicts, not for deciding
// whether every selected split band contains a short hit.
inline void refineNamedExternalTiming(Guess& g,const LearnData& d,int count){
  if(g.status!=GuessStatus::Ready)return;
  for(int b=0;b<std::clamp(count,1,4);++b){auto& q=g.bands[b];if(!q.selected||q.source<ExternalBand)continue;
    const bool full=q.source==ExternalFull;auto level=[&](const LearnWindow& w){return full?w.sidePeak:w.peak[b];};
    double top=0.;for(const auto& w:d.windows)top=std::max(top,level(w));if(top<amp(-65))continue;
    const double gate=std::max(amp(-65),top*.16);
    std::array<double,LearnWindows> runs{},gaps{};int nr=0,ng=0,run=0,gap=0,active=0;
    for(const auto& w:d.windows){if(level(w)>=gate){if(gap&&nr)gaps[ng++]=gap*20.;gap=0;++run;++active;}
      else{if(run){runs[nr++]=run*20.;run=0;}++gap;}}
    if(run)runs[nr++]=run*20.;if(active<10||nr==0)continue;
    auto& c=q.character;c.localTriggerTiming=true;c.strongDuty=double(active)/LearnWindows;
    c.medianRunMs=quantile(runs,nr,.5);const double spacing=ng?quantile(gaps,ng,.5):0.;
    // Only repeated events provide a rhythmic release reference. A single
    // held note or one long pause is not a measured beat interval.
    c.intervalMs=nr>=3&&ng>=2?c.medianRunMs+spacing:0.;
    const bool hit=nr>=3&&c.medianRunMs<=140.&&c.strongDuty<.80;
    c.kind=hit?SignalKind::ShortHits:SignalKind::MixedBed;
    q.attack=hit?std::clamp(c.medianRunMs*.045,1.,5.):std::clamp(c.medianRunMs*.055,3.,20.);
    q.release=hit?std::clamp(std::min(c.medianRunMs*.8+45.,spacing*.7+40.),45.,300.):
      std::clamp(75.+.24*c.medianRunMs,75.,300.);
    if(!hit&&c.intervalMs>0.)q.release=std::min(q.release,std::max(60.,spacing*.8+40.));
  }
}
// Propose frequencies from simultaneous spectrum overlap. For transients,
// surround dominant overlapping peaks with the nearest legal boundaries;
// for sustained material use weighted overlap quantiles. Only active handles move.
// A second capture at these candidate frequencies calibrates detector levels.
inline std::array<double,3> proposeCross(const PeakProfile& p,const Guess& g,std::array<double,3> old,int count){
  if(p.frames<3||p.rate<=0||count<=1||g.status!=GuessStatus::Ready)return old;
  std::array<double,3> next=old;
  if(g.transient){
    std::array<double,2> focus{};int n=0;for(int k:p.peaks())if(k>=0&&p.mainNear(k))focus[n++]=p.hz(k);if(!n)return separateConflicts(p,old,count);
    for(int i:boundaryIndices(count)){if(i<0)continue;double f=old[i],best=1e9;for(int j=0;j<n;++j){double hz=focus[j];double dist=std::abs(std::log2(f/hz));if(dist<best){best=dist;next[i]=hz*(f>=hz?1.7:1./1.7);}}}
    if(n==2){if(focus[0]>focus[1])std::swap(focus[0],focus[1]);const double mid=std::sqrt(focus[0]*focus[1]);int chosen=-1;double distance=1e9;for(int i:boundaryIndices(count))if(i>=0&&old[i]>focus[0]&&old[i]<focus[1]){const double d=std::abs(std::log2(old[i]/mid));if(d<distance){distance=d;chosen=i;}}if(chosen>=0)next[chosen]=mid;}
  }else{
    std::vector<double> weights(p.bins());double total=0;for(int i=1;i<p.bins();++i){double hz=p.hz(i);if(hz<20||hz>20000)continue;weights[i]=std::sqrt(p.main[i]*p.side[i]);total+=weights[i];}if(total<=1e-15)return old;
    int j=0;for(int i:boundaryIndices(count)){if(i<0)continue;double q=total*double(++j)/count,sum=0;for(int k=1;k<p.bins();++k){sum+=weights[k];if(sum>=q){next[i]=p.hz(k);break;}}}
  }
  // Avoid placing a crossover through a dominant overlapping peak when
  // the original boundary already separated it cleanly.
  if(!g.transient)for(int i:boundaryIndices(count)){if(i<0)continue;for(int k:p.peaks()){if(k<0||!p.mainNear(k))continue;const double f=p.refinedHz(k);if(std::abs(std::log2(next[i]/f))<1./6.&&std::abs(std::log2(old[i]/f))>=1./6.){next[i]=old[i];break;}}}
  next=safeCross(next);for(int i=0;i<3;++i)next[i]=std::round(next[i]);
  auto occupied=[&](const std::array<double,3>& x){int n=0;for(const auto& c:conflicts(p,x,count))if(c.strength>=.065&&c.mass>=.004)++n;return n;};
  if(occupied(next)<occupied(old))next=old;
  return separateConflicts(p,next,count);
}
// Choose focus centers from the first capture, then calibrate the actual
// bandpass detector in the private second capture (not the audible engine).
inline FocusPlan planFocus(const PeakProfile& p,const Guess& g,const std::array<double,3>& cross,int count){
  FocusPlan out{};if(p.frames<3||p.rate<=0)return out;
  const auto matched=conflicts(p,cross,count);const auto ranked=p.peaks();const auto regions=conflictRegions(p);
  for(int b=0;b<count;++b){const auto& c=matched[b];if(c.bin<0||c.strength<.09||c.mass<.004)continue;
    const bool primary=g.transient&&c.bin==ranked[0],secondary=g.transient&&c.bin==ranked[1];
    const double depth=std::min(14.,2.+12.*std::pow(c.strength,.8)+(primary?2.:secondary?1.:0.));
    const bool broadBass=c.broadBass||(c.centerHz<150.&&c.widthHz>=std::max(20.,4.*p.rate/p.fftSize())&&c.widthOct>=.32&&c.mass>=.035);
    const double width=broadBass?std::clamp(c.widthOct*(c.moving?.85:.48),.30,c.moving?1.65:1.0):0.;
    const double d=broadBass?std::max(depth,9.+9.*std::sqrt(c.strength)+5.*std::min(1.,c.mass*2.)+(c.moving?3.:0.)):depth;
    out[b]={std::round(focusCenter(c.centerHz,cross,count,b,p.rate)),c.widthHz>0?std::clamp(c.centerHz/c.widthHz,.35,g.transient?3.:2.):(g.transient?3.:2.),d,width,broadBass};
    if(c.moving){out[b].moving=true;const double r=std::exp2(width*.5);out[b].q=std::clamp(std::min(out[b].q,1./(r-1./r)),.35,12.);}
    // A legal crossover cannot always separate two neighboring conflicts (e.g.
    // 65/105 Hz in two-band mode). Cover both with one rounded valley instead
    // of silently dropping the second. Never bridge a distant/weak candidate.
    // Use only resolved long-analysis data to avoid widening FFT leakage.
    if(p.rate/p.fftSize()<=12.){
      const double df=p.rate/p.fftSize();
      auto halfSpan=[&](const Conflict& v){return v.widthOct>0?std::min(.65,v.widthOct*.5):std::max(.04,std::log2(1.+df/v.centerHz));};
      double low=std::log2(c.centerHz)-halfSpan(c),high=std::log2(c.centerHz)+halfSpan(c);
      double centerLow=std::log2(c.centerHz),centerHigh=centerLow;
      bool combined=false;
      for(const auto& r:regions){
        if(r.bin==c.bin||bandAt(r.centerHz,cross,count)!=b||r.strength<std::max(.09,c.strength*.45)||r.mass<.004)continue;
        const double pos=std::log2(r.centerHz),l=std::min(low,pos-halfSpan(r)),h=std::max(high,pos+halfSpan(r));
        const double cl=std::min(centerLow,pos),ch=std::max(centerHigh,pos);
        if(ch-cl>.85||h-l>1.55)continue;
        low=l;high=h;centerLow=cl;centerHigh=ch;combined=true;
      }
      if(combined){
        auto& f=out[b];const double center=std::round(focusCenter(std::exp2((low+high)*.5),cross,count,b,p.rate));
        const double logCenter=std::log2(center),span=2.*std::max(logCenter-low,high-logCenter);
        if(span<=maxFocusWidth){
          f.hz=center;f.width=std::max(f.width,span);f.combined=true;
          // The sidechain bandpass is still a bell: set its Q so both peaks
          // reach within ~3 dB of center detector gain, not just the midpoint.
          const double r=std::exp2(f.width*.5),qLimit=1./(r-1./r);
          f.q=std::clamp(std::min(f.q,std::floor(qLimit*20.)/20.),.35,12.);
        }
      }
    }
  }
  return out;
}
inline void calibrateFocus(Guess& g,const LearnData& d,const FocusPlan& plan,int count,bool independent=false){
  for(int b=0;b<count;++b){auto& q=g.bands[b];q.focus={};if(!q.selected||plan[b].hz<=0)continue;std::array<double,LearnWindows> peaks{};int n=0;double top=0;for(auto& w:d.windows)top=std::max(top,w.focusPeak[b]);const double gate=std::max(amp(-65),top*.1);for(auto& w:d.windows)if(w.focusPeak[b]>=gate&&w.mainPeak>=amp(-75))peaks[n++]=db(w.focusPeak[b]);if(n<10)continue;const double level=quantile(peaks,n,plan[b].moving?.35:.70);const double threshold=std::clamp(std::round((level-plan[b].depth/(1.-1./q.ratio))*10)/10.,minThreshold,0.);if(level<=threshold)continue;q.focus=plan[b];if(independent){q.focus.threshold=threshold;}else q.threshold=std::min(q.threshold,threshold);}
}
// Append only: the four existing preference IDs retain their meaning.
enum class Strength { Light=0, Moderate=1, Aggressive=2, Heavy=3, HeavyPlus=4 };
inline constexpr int strengthCount=5;
inline int strengthRank(Strength s){return std::clamp(int(s),0,strengthCount-1);}
// Named models use an evenly spaced wet-reduction multiplier. The original
// Adaptive sidechain depth policy is deliberately retained for its first four IDs.
inline double modelStrengthFactor(Strength s){return .55+.45*strengthRank(s);}
inline double namedSideStrength(Strength s){return std::array<double,5>{.35,1.,1.85,3.,4.8}[strengthRank(s)];}

inline double legacyDetailRecommendation(const GuessBand& b,Strength s){
  if(!b.selected||b.source>=ExternalBand)return 0.;
  double a=0.;switch(b.character.kind){case SignalKind::MidrangePhrases:a=.48;break;case SignalKind::MixedBed:a=.28;break;case SignalKind::ShortHits:a=.20;break;case SignalKind::SustainedLow:a=.22;break;default:return 0.;}
  const double scale=s==Strength::Light?.55:s==Strength::Aggressive?1.25:s==Strength::Heavy?1.5:s==Strength::HeavyPlus?1.75:1.;
  return std::min(.65,a*scale);
}
inline double detailRecommendation(const GuessBand& b,Strength s){
  if(!b.selected||b.source>=ExternalBand)return 0.;
  const int m=strengthRank(s);
  const double original=legacyDetailRecommendation(b,s);
  // Measured, occupied bands still benefit from Lift without a confident role.
  constexpr double floor[]={.16,.27,.39,.52,.62};
  const double presence=b.character.kind==SignalKind::Steady?.8:1.;
  return std::min(.65,std::max(original,floor[m]*presence));
}
inline double externalDetailRecommendation(const GuessBand& main,Strength s){
  return .55*legacyDetailRecommendation(main,s);
}
inline double strengthFactor(Strength s){return s==Strength::Light?.50:s==Strength::HeavyPlus?3.20:s==Strength::Heavy?2.75:s==Strength::Aggressive?1.60:1.;}
inline double strengthCeilingScale(Strength s){return s==Strength::Heavy?2.75/3.:s==Strength::Aggressive?1.60/1.75:1.;}
inline void adjustStrength(Guess& g, Strength s,bool named=false){
  if(s==Strength::Moderate)return;const double f=named?namedSideStrength(s):strengthFactor(s);
  for(auto& b:g.bands){if(!b.selected)continue;
    const double target=std::max(0.,(b.peak-b.threshold)*(1.-1./b.ratio))*f;
    b.ratio=std::clamp(1.+(b.ratio-1.)*f,1.1,20.);
    b.threshold=std::clamp(b.peak-target/(1.-1./b.ratio),minThreshold,0.);
    b.range=std::clamp(b.range*f,0.,maxRange*(named?1.:strengthCeilingScale(s)));
  }
}
inline void adjustFocusStrength(FocusPlan& plan,Strength s,bool named=false){for(auto& f:plan)if(f.hz>0){f.depth=std::min((f.broadBass?66.:maxFocusDepth)*(named?1.:strengthCeilingScale(s)),f.depth*(named?namedSideStrength(s):strengthFactor(s)));if(f.width>0){f.width=std::clamp(f.width*(f.combined?((s==Strength::Heavy||s==Strength::HeavyPlus)?1.15:1.):(s==Strength::Light?.65:(s==Strength::Heavy||s==Strength::HeavyPlus)?1.15:s==Strength::Aggressive?1.:.85)),0.,maxFocusWidth);if(f.combined||f.moving){const double r=std::exp2(f.width*.5);f.q=std::clamp(std::min(f.q,std::floor(20./(r-1./r))/20.),.35,12.);}}}}
// Internal compression is about dynamics, not carving space for another
// track. Keep the external overlap/ducking strength policy independent.
struct InternalDynamicsProfile {
  double peak=-120., body=-120., crest=0., intervalMs=0.;
  bool transient=false;
};
inline InternalDynamicsProfile internalDynamics(const LearnData& d,int band){
  InternalDynamicsProfile p;
  std::array<double,LearnWindows> levels{},crests{},intervals{};
  double maxPeak=0.;for(const auto& w:d.windows)maxPeak=std::max(maxPeak,w.peak[band]);
  if(maxPeak<amp(-75))return p;
  const double gate=std::max(amp(-75),maxPeak*.025);
  int n=0,nc=0,ni=0,lastOnset=-100;double baseline=-120.;bool initialized=false;
  for(int i=0;i<LearnWindows;++i){const auto& w=d.windows[i];
    const double peak=w.peak[band],level=db(peak),rms=db(std::sqrt(std::max(0.,w.main[band])));
    if(peak>=gate){levels[n++]=level;if(w.main[band]>1e-16)crests[nc++]=std::clamp(level-rms,0.,40.);}
    // Detect a rise relative to a recent falling envelope. Hysteresis and a
    // refractory period prevent a sustained hit from becoming many onsets.
    if(!initialized){baseline=rms;initialized=true;}
    if(peak>=gate&&rms>baseline+6.&&i-lastOnset>=5){
      if(lastOnset>=0){const double ms=(i-lastOnset)*20.;if(ms>=100.&&ms<=1500.)intervals[ni++]=ms;}
      lastOnset=i;baseline=rms;
    }
    baseline+=(rms-baseline)*(rms<baseline?.55:.18);
  }
  if(n<5)return p;
  p.peak=quantile(levels,n,.92);p.body=quantile(levels,n,.45);
  p.crest=quantile(crests,nc,.80);
  // Require repeated, reasonably consistent intervals, not a BPM guess from
  // one isolated transient or a pause between unrelated musical phrases.
  if(ni>=3){const double med=quantile(intervals,ni,.5);int matchingIntervals=0;
    for(int i=0;i<ni;++i)matchingIntervals+=std::abs(intervals[i]-med)<=med*.25;
    if(matchingIntervals>=3&&matchingIntervals*3>=ni*2)p.intervalMs=med;
  }
  p.transient=p.crest>=8.||p.peak-p.body>=8.||p.intervalMs>0.;
  return p;
}
// Characterization only (R037). Do not equate frequency or envelope with
// instrument identity. No audio-thread changes and no new parameters.
inline SignalCharacter characterizeInternal(const LearnData& d,int band,const InternalDynamicsProfile& dynamics,const PeakProfile* spectrum=nullptr,const std::array<double,3>& cross={120,800,4000},int count=4){
  SignalCharacter c; if(band<0||band>=count||count<1||count>4||dynamics.peak<=-120.)return c;
  c.crest=dynamics.crest;c.spread=std::max(0.,dynamics.peak-dynamics.body);c.intervalMs=dynamics.intervalMs;
  double top=0.;for(const auto& w:d.windows)top=std::max(top,std::sqrt(std::max(0.,w.main[band])));
  if(top<amp(-75))return c;
  const double activeGate=std::max(amp(-75),top*amp(-30)),strongGate=std::max(activeGate,top*amp(-12));
  std::array<double,LearnWindows> runs{};int active=0,strong=0,run=0,nr=0;
  for(const auto& w:d.windows){const double rms=std::sqrt(std::max(0.,w.main[band]));active+=rms>=activeGate;
    if(rms>=strongGate){++strong;++run;}else if(run){runs[nr++]=run*20.;run=0;}}
  if(run)runs[nr++]=run*20.;c.duty=double(active)/LearnWindows;c.strongDuty=double(strong)/LearnWindows;c.medianRunMs=quantile(runs,nr,.5);
  // Require a meaningful duration of accepted FFT frames; a dropped queue
  // or a short burst may leave insufficient spectral evidence. Main-only.
  if(spectrum&&spectrum->rate>0&&spectrum->bins()>2&&spectrum->frames>=3){
    c.spectralCoverage=std::min(1.,spectrum->frames*double(spectrum->fftSize())/(8.*spectrum->rate));
    double total=0.,local=0.,low=0.,mid=0.,high=0.;
    for(int i=1;i<spectrum->bins();++i){const double f=spectrum->hz(i),v=spectrum->main[i];if(f<20.||f>std::min(20000.,spectrum->rate*.45)||!std::isfinite(v)||v<=0.)continue;total+=v;if(bandAt(f,cross,count)!=band)continue;local+=v;if(f<250.)low+=v;else if(f<4000.)mid+=v;else high+=v;}
    if(c.spectralCoverage>=.125&&total>1e-10&&local/total>=.005&&local/spectrum->frames>=1e-8){c.spectral=true;c.lowShare=low/local;c.midShare=mid/local;c.highShare=high/local;}
  }
  // Short repeated attacks require both temporal evidence and a real gap in
  // strong energy. A periodic but nearly constant bass is not a drum hit.
  if(active<10)return c;
  const bool shortEvents=nr>=3&&c.medianRunMs<=140.&&c.strongDuty<=.45&&(c.spread>=7.||c.crest>=8.||c.intervalMs>0.);
  if(shortEvents){c.kind=SignalKind::ShortHits;return c;}
  if(c.spectral&&c.lowShare>=.80&&c.duty>=.70&&c.strongDuty>=.55&&c.crest<=9.){c.kind=SignalKind::SustainedLow;return c;}
  // A continuous bed spanning frequency regions is a different compression
  // problem from isolated hits. Do not claim to identify a mix bus.
  if(c.spectral&&c.duty>=.85&&c.strongDuty>=.60&&std::max({c.lowShare,c.midShare,c.highShare})<=.80&&dynamics.transient){c.kind=SignalKind::MixedBed;return c;}
  if(c.spectral&&c.midShare>=.70&&nr>=2&&c.medianRunMs>=180.&&c.strongDuty>=.20&&c.strongDuty<=.85&&c.intervalMs==0.&&c.spread>=6.){c.kind=SignalKind::MidrangePhrases;return c;}
  if(c.duty>=.90&&c.strongDuty>=.85&&c.spread<5.&&c.crest<8.)c.kind=SignalKind::Steady;
  return c;
}
// Fit the actual soft-knee transfer curve, not the hard-knee approximation.
// Called only during recommendation on the main/UI thread.
inline double internalThreshold(double peak,double target,double ratio,double knee,double range){
  double lo=minThreshold,hi=0.;
  for(int i=0;i<32;++i){const double mid=(lo+hi)*.5;
    if(-curve(peak,mid,ratio,knee,range)>target)lo=mid;else hi=mid;
  }return (lo+hi)*.5;
}
inline Guess recommendInternal(const LearnData& d,int count,Strength strength,const PeakProfile* spectrum=nullptr,const std::array<double,3>& cross={120,800,4000}){
  Guess g;count=std::clamp(count,1,4);Quad energy{};double total=0,top=0;
  for(auto& w:d.windows)top=std::max(top,w.mainPeak);
  if(top<amp(-75))return g;
  for(auto& w:d.windows){if(w.mainPeak<std::max(amp(-75),top*.01))continue;++g.activeWindows;for(int b=0;b<count;++b)energy[b]+=w.main[b];}
  for(auto v:energy)total+=v;if(g.activeWindows<10||total<=1e-18)return g;
  g.status=GuessStatus::NoOverlap;
  constexpr std::array<double,4> targets{1.4,2.8,4.5,7.0},limits{2.5,4.0,6.0,9.0},ratios{1.7,2.4,3.5,5.0};
  const int mode=std::clamp(int(strength),0,3);
  for(int b=0;b<count;++b){if(energy[b]/total<.003)continue;
    const auto p=internalDynamics(d,b);if(p.peak<=-120.)continue;
    auto& q=g.bands[b];q.selected=true;q.source=InternalBand;q.peak=p.peak;q.character=characterizeInternal(d,b,p,spectrum,cross,count);
    // Already even material needs less control. Do not chase every transient
    // by lowering threshold until a time-averaged reduction target is met.
    const double spread=std::max(0.,p.peak-p.body);
    const double desired=targets[mode]*(.72+.28*std::clamp(spread/10.,0.,1.));
    q.ratio=ratios[mode];q.range=limits[mode];
    // A wider knee eases into reduction on dynamic material. Keep the
    // calibrated wet peak target, then let dry signal through rather than
    // compensating for parallel mixing by lowering the threshold.
    constexpr std::array<double,4> transientKnee{16.,14.,10.,8.},steadyKnee{12.,10.,8.,6.};
    constexpr std::array<double,4> transientMix{.70,.75,.85,.95},steadyMix{.85,.90,.95,1.};
    q.knee=p.transient?transientKnee[mode]:steadyKnee[mode];
    q.mix=p.transient?transientMix[mode]:steadyMix[mode];
    constexpr std::array<double,4> glueLimits{.5,1.,1.5,2.};
    q.glue=glueLimits[mode]*(p.transient?.6:1.);
    q.autoMakeup=.75; // recover most, not all, measured ordinary energy loss
    // Conservative, optional coloration: loud material needs less drive because
    // the saturation stage is already level dependent. Preserve sharp attacks.
    constexpr std::array<double,4> saturation{.32,.45,.58,.70};
    q.warmth=std::clamp(saturation[mode]*(p.transient?.65:1.)*std::clamp((-p.peak+3.)/15.,.55,1.),.05,.70);
    q.threshold=internalThreshold(q.peak,desired,q.ratio,q.knee,q.range);
    // Let drum-like hits breathe. More aggressive modes have progressively
    // faster attacks, but never the previous automatic 3 ms default.
    constexpr std::array<double,4> transientAttack{32.,26.,22.,18.},steadyAttack{20.,16.,12.,8.};
    q.attack=p.transient?transientAttack[mode]:steadyAttack[mode];
    // Release is an exponential time constant. About three time constants
    // fit before a recurring hit; leave a little room for its decay.
    q.release=p.intervalMs>0.?std::clamp((p.intervalMs-q.attack)*.25,45.,280.):(p.transient?110.:180.);
    q.overlap=energy[b]/total;g.status=GuessStatus::Ready;
  }return g;
}
// R038: separate characterization/baseline from the production profile policy.
// These are conservative acoustic-role presets, not instrument recognition.
// Never increase wet GR merely to compensate for dry blend or makeup.
inline Guess recommendProfiledInternal(const LearnData& d,int count,Strength strength,const PeakProfile* spectrum=nullptr,const std::array<double,3>& cross={120,800,4000}){
  auto g=recommendInternal(d,count,strength,spectrum,cross);
  const int m=std::clamp(int(strength),0,3);
  struct Policy { double target,range,glue,recovery,warmth; std::array<double,4> attack,release,ratio,knee,mix; };
  constexpr Policy hits{.85,.85,.70,.60,.75,{38,32,26,20},{95,100,105,110},{1.6,2.1,3.,4.3},{18,16,12,10},{.60,.68,.80,.90}};
  constexpr Policy bass{.85,.85,.95,.70,.90,{30,26,22,18},{260,240,220,200},{1.6,2.1,2.9,4.},{14,12,10,8},{.85,.90,.95,1.}};
  constexpr Policy phrases{1.,.90,.95,.75,.85,{24,20,16,12},{190,170,150,130},{1.7,2.3,3.2,4.5},{16,14,12,10},{.80,.87,.93,.98}};
  constexpr Policy mixed{.80,.80,1.,.65,.75,{38,32,26,22},{190,170,150,130},{1.5,1.8,2.3,3.},{18,16,14,12},{.75,.82,.90,.96}};
  constexpr Policy steady{.35,.50,.35,.45,.50,{32,28,24,20},{280,260,240,220},{1.3,1.5,1.8,2.2},{12,12,10,8},{.70,.78,.85,.92}};
  for(auto& q:g.bands){if(!q.selected||q.source!=InternalBand)continue;
    const Policy* p=nullptr;switch(q.character.kind){case SignalKind::ShortHits:p=&hits;break;case SignalKind::SustainedLow:p=&bass;break;case SignalKind::MidrangePhrases:p=&phrases;break;case SignalKind::MixedBed:p=&mixed;break;case SignalKind::Steady:p=&steady;break;default:continue;}
    // Refit the original attainable wet peak target using the new curve.
    const double target=-curve(q.peak,q.threshold,q.ratio,q.knee,q.range)*p->target;
    q.attack=p->attack[m];q.release=p->release[m];q.ratio=p->ratio[m];q.knee=p->knee[m];q.mix=p->mix[m];q.range*=p->range;
    if(q.character.kind==SignalKind::ShortHits&&q.character.intervalMs>0.)q.release=std::clamp((q.character.intervalMs-q.attack)*.20,35.,250.);
    if(q.character.kind==SignalKind::MixedBed&&q.character.intervalMs>0.)q.release=std::clamp((q.character.intervalMs-q.attack)*.30,65.,250.);
    q.threshold=internalThreshold(q.peak,target,q.ratio,q.knee,q.range);
    q.glue=std::min(q.range*.5,q.glue*p->glue);q.autoMakeup=p->recovery;q.warmth*=p->warmth;
  }return g;
}
// R039: measure the detector's own robust peak distribution, never chase
// blended or makeup-corrected output. Preserve R038 on incomplete evidence.
inline Guess recommendDetectorAwareInternal(const LearnData& d,int count,Strength strength,const PeakProfile* spectrum=nullptr,const std::array<double,3>& cross={120,800,4000}){
  auto g=recommendProfiledInternal(d,count,strength,spectrum,cross);
  for(int b=0;b<std::clamp(count,1,4);++b){auto& q=g.bands[b];if(!q.selected||q.character.kind==SignalKind::Unknown)continue;
    double top=0.,bandTop=0.;int measured=0;for(const auto& w:d.windows){if(w.narrowMeasured){++measured;top=std::max(top,w.narrowPeak[b]);}bandTop=std::max(bandTop,w.peak[b]);}
    if(measured!=LearnWindows||top<amp(-75)||bandTop<amp(-75))continue;
    const double gate=std::max(amp(-75),top*.025),bandGate=std::max(amp(-75),bandTop*.025);
    std::array<double,LearnWindows> levels{};int n=0,active=0;
    for(const auto& w:d.windows){active+=w.peak[b]>=bandGate;if(w.narrowPeak[b]>=gate)levels[n++]=db(w.narrowPeak[b]);}
    if(n<10||n*2<active)continue;
    q.detectorPeak=quantile(levels,n,.92);q.detectorCalibrated=true;
    // Cap movement in either direction. An unusually strong held spectral
    // peak should also raise the threshold rather than overcompress.
    const double deficit=q.detectorPeak-q.peak;
    // Severe spectral under-read on short hits: use the already existing
    // conventional split-band compressor, not a huge spectral threshold cut.
    // No full-track detector is substituted in a multiband layout.
    if(q.character.kind==SignalKind::ShortHits&&deficit< -9.){
      q.wide=true;const double original=q.threshold;
      // The wide detector has no narrow-filter settling/peak hold. Move the
      // knee into the hit body and shorten attack, retaining the dry blend.
      q.threshold=std::max(minThreshold,q.threshold-5.);q.attack=std::max(12.,q.attack*.65);q.detectorCorrection=q.threshold-original;continue;}
    const double delta=std::clamp(deficit,-9.,6.);
    const double old=q.threshold;q.threshold=std::clamp(old+delta,minThreshold,0.);q.detectorCorrection=q.threshold-old;
  }return g;
}
// External learning's existing peak array belongs to the auxiliary detector.
// Optional coloration/glue/recovery must be characterized from main audio.
// Reuse the measured main-band peaks, not the sidechain level. Legacy/synthetic
// captures without that measurement have only a conservative RMS proxy.
inline Guess recommendMainExtras(LearnData& d,int count,Strength strength,const PeakProfile* spectrum,const std::array<double,3>& cross){
  // This result is no longer needed by the external core recommender.
  for(auto& w:d.windows)for(int b=0;b<4;++b)w.peak[b]=w.mainPeakMeasured?w.mainBandPeak[b]:std::sqrt(std::max(0.,w.main[b]));
  return recommendProfiledInternal(d,count,strength,spectrum,cross);
}
// Optional learn permissions are independent of the live DSP values. A false
// permission never writes a value, including zero. External recommendations use a separate main-audio proposal.
struct ExtraPermissions { bool glue=false,recovery=false,warmth=false; };
struct ExtraWrite { bool enabled=false; double value=0.; };
inline std::array<ExtraWrite,3> extraWrites(const GuessBand& q,bool internal,ExtraPermissions p){
  if(!internal || (q.selected && q.source>=ExternalBand))return {};
  return {{{p.glue,q.selected&&q.source==InternalBand?q.glue:0.},
           {p.recovery,q.selected?q.autoMakeup*100.:0.},
           {p.warmth,q.selected?q.warmth*100.:0.}}};
}
// R055: optional instrument guidance. These are musical priors, not fixed EQ
// templates or instrument recognition. Never invent energy or overlap.
// Enum order is part of the append-only host state contract.
enum class Instrument { Auto=0,Kick,Snare,Toms,Cymbals,Drums,Bass,Cello,Strings,AcousticGuitar,ElectricGuitar,Piano,Vocals,Synth,Pad,MixBus };
inline constexpr int instrumentCount=16;
inline constexpr std::array<const char*,instrumentCount> instrumentNames{{"Auto (analyze)","Kick","Snare","Toms","Cymbals / hats","Drum bus","Bass / sub","Cello","Strings","Acoustic guitar","Electric guitar","Piano","Vocals","Synth / keys","Pads / ambience","Mix bus"}};
inline Instrument instrument(int id){return Instrument(std::clamp(id,0,instrumentCount-1));}
inline const char* instrumentName(Instrument i){return instrumentNames[int(instrument(int(i)))];}
struct InstrumentPolicy {
  // Moderate starting point: times ms, ratio, knee dB, wet fraction, wet
  // target scale, glue multiplier, recovery fraction, saturation multiplier.
  double attack,release,ratio,knee,mix,target,glue,recovery,warmth;
  // External trigger timing and broad region of likely masking. The region
  // only weights measured overlap; it never creates a cut or sets its center.
  double triggerAttack,triggerRelease,lo,hi;
};
inline constexpr std::array<InstrumentPolicy,instrumentCount> instrumentPolicies{{
  {20,160,2.4,12,.85,1.,1.,.65,1., 4,120,20,20000}, // Auto: not applied
  {28,100,3.0,12,.78,1.05,.90,.55,1.05, 1.5,90,35,180},
  {26,105,3.0,14,.75,1.00,.85,.55,1.00, 2,90,120,6000},
  {24,150,2.8,12,.82,1.00,.90,.60,1.00, 3,130,65,1000},
  {30,190,1.8,18,.72,.70,.55,.40,.55, 5,180,2500,18000},
  {32,130,2.0,16,.78,.85,1.10,.55,.75, 3,120,50,12000},
  {24,240,3.0,12,.93,1.10,1.00,.70,1.10, 5,180,35,400},
  {30,230,2.0,16,.88,.85,.85,.65,.85, 12,210,65,1200},
  {35,260,1.8,18,.84,.75,.80,.60,.75, 15,240,120,5500},
  {25,150,2.3,14,.83,.90,.85,.60,.80, 5,130,120,6000},
  {22,160,1.9,16,.85,.75,.75,.55,.75, 6,150,120,5000},
  {30,180,2.2,16,.85,.85,.85,.60,.80, 5,160,100,6000},
  {15,150,2.8,14,.94,1.10,.90,.75,.90, 5,150,150,5000},
  {20,180,2.2,14,.87,.85,.85,.60,.85, 6,170,60,8000},
  {35,280,1.8,18,.88,.70,.75,.55,.65, 15,250,100,8000},
  {30,200,1.6,18,.80,.65,1.00,.45,.50, 8,180,40,16000}
}};
inline const InstrumentPolicy& instrumentPolicy(Instrument i){return instrumentPolicies[int(instrument(int(i)))];}
inline double blendHint(double measured,double prior,double weight){return measured+(prior-measured)*weight;}
// Modest rumble rejection for conventional detectors only. Never filter
// a kick/bass trigger automatically; Auto remains unfiltered.
inline double recommendedDetectorHP(bool internal,Instrument main,Instrument trigger){
  const auto role=internal?main:trigger;
  switch(role){case Instrument::MixBus:case Instrument::Drums:return 40.;
    case Instrument::Vocals:case Instrument::AcousticGuitar:return 60.;
    case Instrument::Cymbals:return 150.;default:return 0.;}
}
inline bool drumHit(Instrument i){return i==Instrument::Kick||i==Instrument::Snare||i==Instrument::Toms;}
inline bool sustainedInstrument(Instrument i){return i==Instrument::Cello||i==Instrument::Strings||i==Instrument::Pad||i==Instrument::Bass;}
inline double strengthTiming(Strength s){return s==Strength::Light?1.12:s==Strength::Aggressive?.85:s==Strength::Heavy?.70:s==Strength::HeavyPlus?.60:1.;}
inline double strengthRatio(Strength s){return s==Strength::Light?.68:s==Strength::Aggressive?1.4:s==Strength::Heavy?1.85:s==Strength::HeavyPlus?2.10:1.;}
inline void guideInternal(Guess& g,Instrument main,Strength strength){
  if(main==Instrument::Auto||g.status!=GuessStatus::Ready)return;
  const auto& p=instrumentPolicy(main);
  for(auto& q:g.bands){if(!q.selected||q.source>=ExternalBand)continue;
    // Keep measured short-hit/steady characteristics in charge if the hint
    // disagrees. Calibrate against the same effective detector reference as
    // the original recommendation, including its wide fallback correction.
    const bool conflict=(q.character.kind==SignalKind::ShortHits&&sustainedInstrument(main))||(q.character.kind==SignalKind::Steady&&drumHit(main));
    const double w=conflict?.08:.22;
    const double ref=q.peak+q.detectorCorrection;
    const double oldTarget=-curve(ref,q.threshold,q.ratio,q.knee,q.range);
    const double target=oldTarget*blendHint(1.,p.target,w);
    q.attack=std::clamp(blendHint(q.attack,p.attack*strengthTiming(strength),w),.1,200.);
    if(q.wide&&q.character.kind==SignalKind::ShortHits)q.attack=std::min(q.attack,26.);
    double release=p.release;
    if(q.character.intervalMs>0.)release=std::min(release,std::max(45.,(q.character.intervalMs-q.attack)*.35));
    q.release=std::clamp(blendHint(q.release,release,w),5.,1000.);
    q.ratio=std::clamp(blendHint(q.ratio,1.+(p.ratio-1.)*strengthRatio(strength),w),1.1,20.);
    q.knee=std::clamp(blendHint(q.knee,p.knee,w),0.,24.);
    const double mixPrior=std::clamp(p.mix+(int(strength)-1)*.05,.55,1.);
    q.mix=std::clamp(blendHint(q.mix,mixPrior,w),.55,1.);
    // Keep the measured/intensity-selected range; the prior is not a new limit.
    q.threshold=internalThreshold(ref,std::min(target,q.range),q.ratio,q.knee,q.range);
    q.glue=std::min({2.,q.range*.5,q.glue*blendHint(1.,p.glue,w)});
    q.autoMakeup=std::clamp(blendHint(q.autoMakeup,p.recovery,w),0.,.80);
    q.warmth=std::clamp(q.warmth*blendHint(1.,p.warmth,w),0.,.70);
  }
}
// The new fifth level uses the strongest acoustic calibration; no Aggressive-to-Heavy jump.
inline Strength internalCalibrationStrength(Strength s){return s==Strength::HeavyPlus?Strength::Heavy:s;}
// Production-only internal strength refinement, after acoustic profiling and
// optional instrument hints. External overlap policy and measured roles stay
// intact. Increase the wet target, rather than forcing a threshold preset.
inline void strengthenInternal(Guess& g,Strength strength){
  if(g.status!=GuessStatus::Ready)return;
  const int m=strengthRank(strength);
  constexpr double scale[]={1.28,1.65,2.25,3.1,4.1},extra[]={.18,.45,1.0,2.0,3.0};
  constexpr double ratioScale[]={1.08,1.18,1.45,1.8,2.6},wetExtra[]={.03,.06,.10,.15,.20};
  constexpr double recoveryScale[]={.95,.80,.55,.32,.18};
  constexpr double targetFloor[]={.85,2.5,5.5,10.5,21.},rangeCeiling[]={8.,16.,30.,48.,64.};
  constexpr double wetFloor[]={.78,.86,.94,.99,1.},ratioFloor[]={1.4,2.,3.4,6.,12.};
  for(auto& q:g.bands){if(!q.selected||q.source>=ExternalBand||q.ratio<=1.||q.range<=0.)continue;
    const double oldRef=q.peak+q.detectorCorrection;
    const double original=-curve(oldRef,q.threshold,q.ratio,q.knee,q.range);
    if(original<=0.)continue;
    // Strong modes control the occupied band, not only a single harmonic.
    // Both strong modes favor broad band dynamics.
    if(q.source==InternalBand&&m>=3){
      if(!q.wide){q.wide=true;q.detectorCorrection=0.;}
    }
    // Heavy fits a substantial reduction at the measured note body, not just
    // the 92nd-percentile peak. A narrow isolated harmonic must not determine
    // the threshold for an otherwise quieter phrase. Preserve absolute level
    // tracking: a quieter copy shifts this threshold downward by the same dB.
    const double ref=m==4?q.peak-std::clamp(q.character.spread,0.,18.):q.peak+q.detectorCorrection;
    const double desired=std::min(m==4?32.:rangeCeiling[m]-.01,std::max(original*scale[m]+extra[m],targetFloor[m]+(m>=2?.20*std::min(15.,q.character.spread):0.)));
    q.range=std::min(rangeCeiling[m],std::max(q.range*scale[m]+extra[m],desired*1.22));
    q.ratio=std::min(20.,std::max(ratioFloor[m],1.+(q.ratio-1.)*ratioScale[m]));
    q.threshold=internalThreshold(ref,std::min(q.range-.01,desired),q.ratio,q.knee,q.range);
    q.mix=std::min(1.,std::max(wetFloor[m],q.mix+wetExtra[m]));
    q.autoMakeup*=recoveryScale[m];
    q.glue=std::min(2.,q.glue*(1.+.10*m));
  }
}
inline double roleFrequencyWeight(Instrument role,double hz){
  if(role==Instrument::Auto)return 1.;
  const auto& p=instrumentPolicy(role);
  // Soft octave skirts: even an unexpected instrument harmonic can matter.
  double distance=0.;if(hz<p.lo)distance=std::log2(p.lo/hz);else if(hz>p.hi)distance=std::log2(hz/p.hi);
  return .82+.30*std::exp(-distance*distance*.7);
}
inline Quad guidedOverlapWeight(const PeakProfile* profile,const std::array<double,3>& cross,int count,Instrument main,Instrument side){
  Quad weights{1.,1.,1.,1.};if(!profile||profile->frames<3||profile->rate<=0.)return weights;
  Quad sum{},mass{};
  for(int i=1;i<profile->bins();++i){const double hz=profile->hz(i);if(hz<20.||hz>20000.)continue;
    const double a=profile->main[i],b=profile->side[i];if(!(a>0.&&b>0.&&std::isfinite(a)&&std::isfinite(b)))continue;
    const double shared=std::sqrt(a*b);const int band=bandAt(hz,cross,count);
    mass[band]+=shared;sum[band]+=shared*roleFrequencyWeight(main,hz)*roleFrequencyWeight(side,hz);
  }
  for(int b=0;b<count;++b)if(mass[b]>1e-15)weights[b]=std::clamp(sum[b]/mass[b],.8,1.18);
  return weights;
}
struct PairPolicy {double depth=1.,attack=1.,release=1.,focusShare=.60;};
inline PairPolicy instrumentPair(Instrument main,Instrument side){
  // Directed pair: first is the material receiving the compression.
  if(main==Instrument::Bass&&side==Instrument::Kick)return {1.12,.70,.80,.72};
  if((main==Instrument::ElectricGuitar||main==Instrument::AcousticGuitar)&&side==Instrument::Snare)return {1.02,.85,.85,.65};
  if(main==Instrument::Piano&&side==Instrument::Cymbals)return {.78,1.30,1.05,.70};
  if((main==Instrument::Cello||main==Instrument::Strings)&&side==Instrument::Kick)return {.95,.90,1.05,.66};
  if((main==Instrument::Pad||main==Instrument::ElectricGuitar||main==Instrument::AcousticGuitar||main==Instrument::Piano)&&side==Instrument::Vocals)return {.93,1.,1.15,.68};
  return {};
}
inline void guideExternal(Guess& g,Instrument main,Instrument side,Strength strength,const PeakProfile* spectrum,const std::array<double,3>& cross,int count){
  if((main==Instrument::Auto&&side==Instrument::Auto)||g.status!=GuessStatus::Ready)return;
  const auto pair=instrumentPair(main,side);const auto weights=guidedOverlapWeight(spectrum,cross,count,main,side);
  const auto& m=instrumentPolicy(main);const auto& s=instrumentPolicy(side);
  for(int b=0;b<count;++b){auto& q=g.bands[b];if(!q.selected||q.source<ExternalBand)continue;
    const double target=-curve(q.peak,q.threshold,q.ratio,q.knee,q.range);
    const double depth=blendHint(1.,std::clamp(pair.depth*weights[b]*(main==Instrument::Auto?1.:blendHint(1.,m.target,.4)),.65,1.25),.25);
    // Sidechain trigger sets timing, measured event durations still constrain
    // the result. Main instrument only mildly biases transient preservation.
    if(side!=Instrument::Auto){const double w=(g.transient==drumHit(side))?.22:.08;
      q.attack=blendHint(q.attack,s.triggerAttack*strengthTiming(strength)*pair.attack,w);
      q.release=blendHint(q.release,s.triggerRelease*pair.release,w);
    }else if(main!=Instrument::Auto)q.attack=blendHint(q.attack,std::min(12.,m.attack*.35),.12);
    q.attack=std::clamp(q.attack,.1,200.);q.release=std::clamp(q.release,5.,1000.);
    if(main!=Instrument::Auto)q.knee=std::clamp(blendHint(q.knee,m.knee,.12),0.,24.);
    q.ratio=std::clamp(1.+(q.ratio-1.)*std::sqrt(depth),1.1,20.);
    // Preserve the measured/intensity-selected range.
    q.threshold=internalThreshold(q.peak,std::min(q.range,target*depth),q.ratio,q.knee,q.range);
  }
}
inline void guideFocusPlan(FocusPlan& plan,Instrument main,Instrument side){
  if(main==Instrument::Auto&&side==Instrument::Auto)return;
  const auto pair=instrumentPair(main,side);
  // Focus supplements spectral compression. Do not automatically use a
  // fixed notch or full-source manual depth; retain measured local conflicts.
  for(auto& f:plan)if(f.hz>0.)f.depth=std::clamp(f.depth*blendHint(1.,pair.focusShare*pair.depth,.20),0.,maxFocusDepth);
}
inline void coordinateGuidedExternal(Guess& core,Guess& extras,Instrument main,Instrument side,Strength strength,int count){
  if(main==Instrument::Auto&&side==Instrument::Auto)return;
  guideInternal(extras,main,strength);
  for(int b=0;b<count;++b){auto& q=core.bands[b];auto& e=extras.bands[b];if(e.selected&&q.selected){e.autoMakeup=std::min(e.autoMakeup,.30);}
    // The common coordinateExternalBudget below owns depth allocation.
    // Selecting an instrument must not invoke a second independent range cut.
  }
}
// R057: share a single learned attenuation budget per external band.
// This changes recommendations only; manual focus and glue remain unrestricted.
inline void lightAutomaticFocus(FocusPlan& plan,Strength strength){
  // R096: retain 75% of the original learned focus proposal. Its dynamic
  // threshold and the shared external attenuation budget remain authoritative.
  (void)strength;
  for(auto& f:plan)if(f.hz>0.)f.depth=std::clamp(.75*f.depth,0.,maxFocusDepth);
}
// Fit the spectral trigger from simultaneous band activity, not the full-range
// trigger or focus threshold. Allow for the narrower detector passband.
inline void calibrateLiveSidePeaks(Guess& g,const LearnData& d,int b,Strength strength){
  auto& q=g.bands[b];if(!q.selected||q.source<ExternalBand)return;
  double top=0.,mainTop=0.;for(const auto& w:d.windows){top=std::max(top,w.peak[b]);mainTop=std::max(mainTop,w.main[b]);}
  std::array<double,LearnWindows> levels{};int n=0;
  for(const auto& w:d.windows)if(w.peak[b]>=std::max(amp(-65.),top*.10)&&w.main[b]>=std::max(1e-14,mainTop*.003))levels[n++]=db(w.peak[b]);
  if(n<10)return;
  const int rank=strengthRank(strength);const double ref=quantile(levels,n,.65)-3.;
  const double oldTarget=-curve(q.peak,q.threshold,q.ratio,q.knee,q.range);
  const double desired=std::clamp(std::max(oldTarget,std::array<double,5>{2.,4.,8.,14.,24.}[rank]),0.,maxRange);
  q.source=ExternalBand;q.ratio=std::max(q.ratio,std::array<double,5>{2.,3.,4.,7.,12.}[rank]);
  q.range=std::min(maxRange,std::max(q.range,desired+2.));
  q.threshold=internalThreshold(ref,desired,q.ratio,q.knee,q.range);
  if(g.transient)q.release=std::min(q.release,180.);
}
inline void coordinateExternalBudget(Guess& core,Guess& extras,int count){
  for(int b=0;b<std::clamp(count,1,4);++b){auto& q=core.bands[b];auto& e=extras.bands[b];
    if(!q.selected||q.source<ExternalBand)continue;
    const double spectral=std::clamp(q.range,0.,maxRange);
    const double focus=q.focus.hz>0.?std::clamp(q.focus.depth,0.,maxFocusDepth):0.;
    if(e.selected){e.autoMakeup=std::min(e.autoMakeup,.30);e.glue=std::clamp(e.glue,0.,2.);}
    const double glue=e.selected&&e.source==InternalBand?glueLimit(e.glue):0.;
    const double budget=std::max({spectral,focus,glue}),total=spectral+focus+glue;
    if(total<=budget||total<=0.)continue;
    const double scale=budget/total;
    q.range=spectral*scale;
    if(q.focus.hz>0.)q.focus.depth=focus*scale;
    if(glue>0.)e.glue*=scale;
  }
}
// R061: choose the parallel blend after allocating the wet attenuation budget.
// This is a learning policy, not a DSP change. The attenuation floor estimates
// a single linear dry/wet blend at the planned wet depth; cascaded focus and
// spectral filters have different phase responses, so it is not a guarantee
// of frequency-by-frequency attenuation. OutputReview renders the actual path.
inline void recommendExternalMix(Guess& core,const Guess& extras,Instrument main,Instrument side,Strength strength,int count,bool named=false){
  if(core.status!=GuessStatus::Ready)return;
  const int mode=strengthRank(strength);
  constexpr std::array<double,5> base{.72,.80,.87,.94,.99};
  const auto retain=named?std::array<double,5>{.65,.75,.83,.91,.99}:std::array<double,5>{.65,.75,.86,.96,.99};
  double strongest=0.;for(int b=0;b<std::clamp(count,1,4);++b)if(core.bands[b].selected)strongest=std::max(strongest,core.bands[b].overlap);
  for(int b=0;b<std::clamp(count,1,4);++b){auto& q=core.bands[b];const auto& e=extras.bands[b];
    if(!q.selected||q.source<ExternalBand)continue;
    // A strong transient conflict needs a firmer cut; preserve more of the
    // main signal for mild or sustained masking. Hints only bias selected bands.
    const double relative=strongest>0.?std::clamp(q.overlap/strongest,0.,1.):1.;
    double desired=base[mode]+(core.transient?.08:0.)*relative;
    if(e.selected){if(e.character.kind==SignalKind::ShortHits)desired-=.05;else if(e.character.kind==SignalKind::SustainedLow)desired+=.04;}
    if(main!=Instrument::Auto)desired=blendHint(desired,std::clamp(instrumentPolicy(main).mix+.05*(mode-1),.55,1.),.15);
    // A kick/bass hint biases the wet blend, but actual depth and intensity
    // still decide it; never force an unconditional fully wet preset.
    if(main==Instrument::Bass&&side==Instrument::Kick)desired+=.08;
    const double focus=q.focus.hz>0.?std::max(0.,q.focus.depth):0.;
    const double depth=std::clamp(std::max(0.,q.range)+focus,0.,maxFocusDepth+maxRange);
    // Keep the specified fraction of the planned cut in dB at steady state.
    // Deep cuts need nearly full wet even if the source prefers parallel mix.
    const double floor=depth>1e-6?(1.-amp(-depth*retain[mode]))/(1.-amp(-depth)):0.;
    // Round upward to the existing 1% host parameter step so the review
    // and applied blend agree without rounding below the estimated floor.
    q.mix=std::clamp(std::ceil(100.*std::max(desired,floor)-1e-10)/100.,.65,1.);
  }
}
// No automatic overwrite if the user/host changed parameters during learning.
template<size_t N> inline bool unchanged(const std::array<double,N>& a,const std::array<double,N>& b){for(size_t i=0;i<N;++i)if(std::abs(a[i]-b[i])>1e-8)return false;return true;}
// Styles are measured-audio recommendation policies with model-specific DSP envelopes.
// They are inspired by compressor families, not circuit-level hardware replicas.
enum class CompressionFlavor { Adaptive, FET, Limiting, Downward, Upward, Parallel, VCA, Optical, VariableMu, Tape, TrueLimiting };
inline constexpr int compressionStyleCount=11;
inline constexpr std::array<const char*,compressionStyleCount> compressionStyleNames{{"Adaptive multiband","1176 / FET-inspired","Sample-peak limiter","Downward","Upward / detail","Parallel / punch","VCA bus","Optical-inspired","Variable-mu-inspired","Vintage tape-inspired","True-peak limiter"}};
// UI order is separate from persisted style IDs. Never reorder the enum.
inline constexpr std::array<int,compressionStyleCount> compressionStyleMenuOrder{{0,1,3,4,5,6,7,8,9,2,10}};
inline CompressionFlavor compressionFlavor(int i){return CompressionFlavor(std::clamp(i,0,compressionStyleCount-1));}
inline bool limitingStyle(CompressionFlavor f){return f==CompressionFlavor::Limiting||f==CompressionFlavor::TrueLimiting;}
inline int preferredStyleBands(CompressionFlavor f){switch(f){case CompressionFlavor::Adaptive:return 0;case CompressionFlavor::Upward:case CompressionFlavor::Downward:return 4;case CompressionFlavor::Parallel:case CompressionFlavor::Tape:return 2;default:return 1;}}
inline int styleResponse(CompressionFlavor f){switch(f){case CompressionFlavor::FET:return FetResponse;case CompressionFlavor::VCA:return VcaResponse;case CompressionFlavor::Tape:return TapeResponse;case CompressionFlavor::Optical:return OpticalResponse;case CompressionFlavor::VariableMu:return MuResponse;case CompressionFlavor::Parallel:return ParallelResponse;case CompressionFlavor::Upward:return UpwardResponse;default:return StandardResponse;}}
inline int styleColor(CompressionFlavor f,int current){switch(f){case CompressionFlavor::Adaptive:return current;case CompressionFlavor::Optical:case CompressionFlavor::VariableMu:return TubeColor;case CompressionFlavor::Tape:return TapeColor;case CompressionFlavor::FET:return TransformerColor;default:return OriginalColor;}}
// Peak-oriented variants default to the narrow detector; bus/leveling and general Adaptive remain conventional.
inline bool prefersInternalPeaks(CompressionFlavor f){return f==CompressionFlavor::Downward||f==CompressionFlavor::FET;}
inline bool allowsInternalPeaks(CompressionFlavor f){return f!=CompressionFlavor::Upward&&!limitingStyle(f);}
inline bool styleRms(CompressionFlavor f){return f==CompressionFlavor::Optical||f==CompressionFlavor::VariableMu||f==CompressionFlavor::Tape;}
// Moderate reference settings, not an analysis of the source.
inline Band manualStyleReference(CompressionFlavor f){
  Band b;b.threshold=-20.;b.ratio=3.;b.attack=10.;b.release=120.;b.knee=6.;b.range=12.;
  b.spectral=prefersInternalPeaks(f);b.rms=!b.spectral&&styleRms(f);
  switch(f){
    case CompressionFlavor::Adaptive:b.ratio=2.5;break;
    case CompressionFlavor::FET:b.threshold=-28.;b.ratio=4.;b.attack=.5;b.release=100.;b.knee=2.;b.range=18.;b.warmth=.15;break;
    case CompressionFlavor::Downward:b.threshold=-30.;b.ratio=4.;b.attack=8.;b.release=110.;b.range=18.;break;
    case CompressionFlavor::Upward:b.threshold=-24.;b.ratio=2.;b.range=10.;b.attack=8.;b.release=180.;b.detail=.45;break;
    case CompressionFlavor::Parallel:b.threshold=-24.;b.ratio=6.;b.attack=8.;b.release=110.;b.mix=.55;b.range=18.;break;
    case CompressionFlavor::VCA:b.threshold=-18.;b.ratio=2.;b.attack=20.;b.release=150.;b.range=8.;break;
    case CompressionFlavor::Optical:b.threshold=-24.;b.ratio=3.;b.attack=15.;b.release=350.;b.knee=9.;b.warmth=.10;break;
    case CompressionFlavor::VariableMu:b.threshold=-22.;b.ratio=3.;b.attack=25.;b.release=220.;b.knee=12.;b.warmth=.10;break;
    case CompressionFlavor::Tape:b.threshold=-20.;b.ratio=2.5;b.attack=8.;b.release=160.;b.knee=8.;b.warmth=.20;break;
    case CompressionFlavor::Limiting:case CompressionFlavor::TrueLimiting:b.threshold=-10.;b.ratio=20.;b.attack=.1;b.release=80.;b.knee=1.;b.range=20.;break;
  }return b;
}
inline double styleThreshold(double ref,double target,double ratio,double knee,double range,CompressionFlavor f){
  if(f!=CompressionFlavor::VariableMu)return internalThreshold(ref,target,ratio,knee,range);
  double lo=minThreshold,hi=0.;for(int i=0;i<32;++i){const double mid=(lo+hi)*.5;if(-muCurve(ref,mid,ratio,knee,range)>target)lo=mid;else hi=mid;}return (lo+hi)*.5;
}
inline double styledDetail(const GuessBand& q,Strength intensity,CompressionFlavor f){
  if(!q.selected||q.source>=ExternalBand)return 0.;
  const int m=strengthRank(intensity);const double base=detailRecommendation(q,intensity);
  const double motion=std::clamp(q.character.spread/16.,0.,1.);
  switch(f){
    case CompressionFlavor::Upward:{
      const auto& c=q.character;
      const double need=c.kind==SignalKind::Unknown?1.28:.55+.55*motion+.12*std::clamp(c.crest/18.,0.,1.);
      return std::clamp((.36+.14*m)*need*q.learnedLiftScale,0.,1.);
    }
    case CompressionFlavor::Downward:case CompressionFlavor::Limiting:case CompressionFlavor::TrueLimiting:case CompressionFlavor::Parallel:return 0.;
    case CompressionFlavor::Optical:case CompressionFlavor::VariableMu:case CompressionFlavor::Tape:return base*.20;
    case CompressionFlavor::VCA:case CompressionFlavor::FET:return base*.15;
    default:return base;
  }
}
// Named styles start with a Moderate measured recommendation, not an already
// intensified Adaptive guess. Each style constrains the response to its own
// sonic family, while duration, crest, spread and the measured reduction set
// the actual result. The style is not a preset that replaces those features.
// Only downward gain-control families have a separate external response.
// Upward detail and limiter output stages must not be driven by an unrelated
// sidechain signal. Adaptive/Downward retain their legacy external envelope.
inline int sideStyleResponse(CompressionFlavor f){const int r=styleResponse(f);return r==UpwardResponse?StandardResponse:r;}
inline void applyCompressionFlavor(Guess& g,Strength intensity,CompressionFlavor f,bool external,const Guess* main=nullptr){
  if(f==CompressionFlavor::Adaptive||g.status!=GuessStatus::Ready)return;
  const int m=strengthRank(intensity);const double force=modelStrengthFactor(intensity);
  for(int b=0;b<4;++b){auto& q=g.bands[b];if(!q.selected)continue;
    const auto& c=q.character;
    const bool hit=c.kind==SignalKind::ShortHits||(external&&g.transient&&!c.localTriggerTiming);
    const double crest=std::clamp(c.crest/18.,0.,1.);
    const double spread=std::clamp(c.spread/16.,0.,1.);
    const double transient=std::clamp(.55*crest+.25*spread+(hit?.20:0.),0.,1.);
    const double attack=std::clamp(q.attack,.1,200.);
    const double release=std::clamp(q.release,5.,1000.);
    const double motion=.75+.25*transient;
    // Preserve measured threshold reference, then refit the selected style's law.
    const double oldRef=q.peak+(q.wide?0.:q.detectorCorrection);
    const double reduction=std::max(0.,-curve(oldRef,q.threshold,q.ratio,q.knee,q.range));
    double target=reduction*force, cap=2.5+2.*m;
    // Main-program transient preservation matters even during external ducking.
    // The trigger still determines the attack/recovery and overlap budget.
    double protect=1.;
    if(external&&main&&main->bands[b].selected){const auto& mc=main->bands[b].character;protect=1.+.18*std::clamp(mc.crest/18.,0.,1.)+(mc.kind==SignalKind::ShortHits?.12:0.);}
    switch(f){
      case CompressionFlavor::FET:
        q.attack=std::clamp((.12+.055*attack)*(1.-.35*transient)/(1.+.075*m),.1,.8);
        q.release=std::clamp(release*(.62+.30*(1.-transient))/(1.+.06*m),50.,450.);
        if(!external){q.ratio=std::clamp(3.4+.6*m+2.*transient,4.,9.);q.knee=1.5+2.*(1.-transient);q.warmth=std::clamp(q.warmth*.36+.07+.07*transient+.025*m,0.,.42);q.autoMakeup*=.35;q.glue=0.;q.mix=1.;target*=motion;cap=2.5+2.*m;}break;
      case CompressionFlavor::Limiting:case CompressionFlavor::TrueLimiting:
        q.attack=.1;q.release=std::clamp(release*(.50+.35*(1.-transient))/(1.+.05*m),35.,220.);
        if(!external){q.ratio=20.;q.knee=1.;q.mix=1.;q.glue=0.;q.autoMakeup=0.;q.warmth=0.;cap=3.+2.5*m;}break;
      case CompressionFlavor::Downward:
        if(!external){q.ratio=std::clamp(1.+(q.ratio-1.)*std::sqrt(force),1.1,12.);q.glue=q.autoMakeup=q.warmth=0.;q.mix=1.;cap=2.5+2.*m;}break;
      case CompressionFlavor::Upward:
        if(!external){
          // Lift threshold is an RMS reference below the measured loud peaks.
          // Preserve headroom and keep the loud part of a phrase unchanged.
          q.threshold=std::clamp(q.peak-std::clamp(c.crest+2.+.25*c.spread,5.,20.)+1.25*m,-65.,-12.);
          q.attack=std::clamp(attack*.35,2.,18.);
          q.release=std::clamp(release*(.8+.55*transient),65.,350.);
          if(c.intervalMs>0.)q.release=std::clamp(.65*q.release+.35*c.intervalMs*.45,65.,350.);
          q.ratio=1.;q.range=0.;q.glue=q.autoMakeup=q.warmth=0.;q.mix=1.;q.focus={};
        }break;
      case CompressionFlavor::Parallel:
        q.attack=std::clamp(attack*(.24+.13*transient),1.,14.);q.release=std::clamp(release*(.72+.18*(1.-transient)),45.,250.);
        if(!external){
          if(hit)q.attack=std::max(q.attack,3.+3.*transient);
          if(c.intervalMs>0.){
            const double gap=std::max(0.,c.intervalMs-std::max(c.medianRunMs,q.attack));
            q.release=std::clamp(.45*q.release+.55*gap*.55,35.,250.);
          }
          q.ratio=std::clamp(3.5+1.2*m+2.*transient,4.,12.);q.knee=4.+3.*(1.-transient);
          // Preserve a substantial dry path, especially for percussive material.
          q.mix=std::clamp(.26+.085*m+.09*(1.-transient),.24,.70);
          target*=1.45*(.78+.22*std::max(spread,transient));cap=5.+2.3*m;
          q.autoMakeup=0.;q.glue=0.;q.warmth=0.;
        }break;
      case CompressionFlavor::VCA:
        q.attack=std::clamp(attack*(.78+.25*transient)/(1.+.05*m),3.,30.);q.release=std::clamp(release*(.80+.20*(1.-transient)),60.,350.);
        if(!external){
          // Bus compression follows the body of a rhythmic event rather than
          // shaving its leading edge. For regular events, release tracks the
          // measured gap; the VCA reservoir handles sustained passages.
          if(hit)q.attack=std::clamp(std::max(q.attack,12.+8.*transient),12.,30.);
          if(c.intervalMs>0.){
            const double gap=std::max(0.,c.intervalMs-std::max(c.medianRunMs,q.attack));
            q.release=std::clamp(.40*q.release+.60*gap*.55,45.,350.);
          }
          q.ratio=std::clamp(1.45+.42*m+.65*transient,1.5,4.5);
          q.knee=5.+4.*(1.-transient);q.glue=0.;q.warmth*=.08;q.autoMakeup*=.25;q.mix=1.;
          // Even material should not be compressed as much as a dynamic bus.
          target*=.85*(.65+.35*std::max(spread,transient));cap=1.6+1.3*m;
        }break;
      case CompressionFlavor::Optical:
        q.attack=std::clamp(attack*(.48+.25*transient),7.,32.);q.release=std::clamp(release*(2.0+.65*(1.-transient)),220.,850.);
        if(!external){
          // Optical memory already prolongs recovery for sustained signals;
          // avoid adding an excessively long nominal release on top of it.
          const double held=std::clamp(c.medianRunMs/600.,0.,1.);
          const double occupancy=std::clamp(c.strongDuty,0.,1.);
          q.attack=std::clamp(q.attack*(1.+.3*transient-.12*held),7.,32.);
          q.release=std::clamp(release*(1.25+.45*held+.25*occupancy),120.,550.);
          if(c.intervalMs>0.){
            const double gap=std::max(0.,c.intervalMs-std::max(c.medianRunMs,q.attack));
            q.release=std::clamp(.65*q.release+.35*gap*.70,120.,550.);
          }
          q.ratio=std::clamp(1.8+.43*m+.8*spread+.25*held,1.8,4.8);
          q.knee=14.+5.*(1.-transient);q.autoMakeup=std::min(q.autoMakeup,.30);q.glue=0.;q.mix=1.;
          q.warmth=std::clamp(q.warmth*.45+.04,.05,.35);
          // Level phrases, not already-even tones or isolated peaks. Keep the
          // intensity multiplier separate from measured envelope occupancy.
          const double need=.70+.30*std::max(spread,held);target*=.86*need;cap=(2.2+1.45*m)*need;
        }break;
      case CompressionFlavor::VariableMu:
        q.attack=std::clamp(attack*(1.12+.35*transient),12.,60.);q.release=std::clamp(release*(1.7+.65*(1.-transient)),180.,800.);
        if(!external){
          const double held=std::clamp(c.medianRunMs/600.,0.,1.);
          const double duty=std::clamp(c.strongDuty,0.,1.);
          // Bias memory is already slow under high drive. Shorten the nominal
          // RC release for closely spaced phrases instead of accumulating GR.
          q.release=std::clamp(release*(1.15+.48*held+.18*duty),90.,480.);
          if(c.intervalMs>0.){
            const double gap=std::max(0.,c.intervalMs-std::max(c.medianRunMs,q.attack));
            q.release=std::clamp(.55*q.release+.45*gap*.55,90.,480.);
          }
          if(hit)q.attack=std::max(q.attack,20.);
          q.ratio=std::clamp(1.6+.48*m+.8*spread+.25*held,1.6,5.);
          q.knee=18.+5.*(1.-transient);q.glue=0.;q.autoMakeup*=.4;q.mix=1.;
          // Fixed headroom coloration is level dependent. Keep the wet color
          // amount modest on bright transient sources and already-hot signals.
          const double headroom=std::clamp((-q.peak+3.)/24.,.45,1.);
          q.warmth=std::clamp((q.warmth*.5+.08+.024*m)*(.8+.2*headroom)*(1.-.25*transient),0.,.42);
          const double need=.65+.35*std::max(spread,transient);
          target*=.8*need;cap=(1.8+1.4*m)*need;
        }break;
      case CompressionFlavor::Tape:
        q.attack=std::clamp(attack*(.55+.2*transient),4.,30.);q.release=std::clamp(release*(1.12+.42*(1.-transient)),75.,500.);
        if(!external){
          const double held=std::clamp(c.medianRunMs/500.,0.,1.);
          const double duty=std::clamp(c.strongDuty,0.,1.);
          q.attack=std::clamp(attack*(.55+.35*transient),4.,30.);
          q.release=std::clamp(release*(.92+.30*held+.15*duty),60.,400.);
          if(c.intervalMs>0.){
            const double gap=std::max(0.,c.intervalMs-std::max(c.medianRunMs,q.attack));
            q.release=std::clamp(.60*q.release+.40*gap*.60,60.,400.);
          }
          q.ratio=std::clamp(1.4+.38*m+.6*spread,1.4,4.);q.knee=17.+6.*(1.-transient);
          // Hot/bright material already excites the saturation and head-loss
          // stages. Reduce learned drive, but leave manual Warmth unrestricted.
          const double hot=std::clamp((q.peak+18.)/18.,0.,1.);
          const double bright=std::clamp(c.highShare,0.,1.);
          q.warmth=std::clamp((q.warmth*.65+.16+.035*m)*(1.-.35*hot)*(1.-.30*bright),0.,.55);
          q.glue=0.;q.autoMakeup*=.25;q.mix=1.;
          const double need=.70+.30*std::max(spread,transient);
          target*=.75*need;cap=(1.8+1.5*m)*need;
        }break;
      default:break;
    }
    if(external){
      // A model may shape the measured detector, but must never substitute an
      // internal preset for the calibrated main/sidechain spectral conflict.
      q.attack=std::clamp(q.attack*protect,.1,std::max(.1,hit?std::min(12.,attack*2.):std::min(60.,attack*2.5)));
      const double held=std::clamp(c.medianRunMs/450.,0.,1.);
      const double occupancy=std::clamp(c.strongDuty,0.,1.);
      const int response=sideStyleResponse(f);
      if(response!=StandardResponse){
        // Distinct time constants remain tied to real trigger duration and
        // spacing, with a shorter nominal release for models with long tails.
        double scale=1.,tail=1.;
        switch(response){
          case FetResponse:scale=.78+.22*held;tail=1.65;break;
          case VcaResponse:scale=.88+.22*held;tail=1.55;break;
          case OpticalResponse:scale=.75+.24*held;tail=2.55;break;
          case MuResponse:scale=.72+.28*held;tail=1.85;break;
          case TapeResponse:scale=.90+.16*held;tail=1.45;break;
          case ParallelResponse:scale=.82+.18*held;tail=1.30;break;
        }
        q.release=std::clamp(q.release*scale*(.88+.20*occupancy),35.,500.);
        if(c.intervalMs>0.){
          const double gap=std::max(0.,c.intervalMs-c.medianRunMs);
          // About two slow time constants fit in the measured gap when
          // possible. Keep the requested depth/ratio and focus geometry.
          const double rhythmic=std::max(35.,gap/(2.*tail));
          q.release=std::min(q.release,std::max(35.,.35*q.release+.65*rhythmic));
        }
      }else if(c.intervalMs>0.)q.release=std::min(q.release,std::max(35.,(c.intervalMs-std::max(0.,c.medianRunMs))*.80+35.));
      q.release=std::clamp(q.release,35.,500.);
      continue;
    }
    q.source=InternalBand;q.wide=true;q.detectorCorrection=0.;
    if(f==CompressionFlavor::Upward)continue;
    target=std::clamp(target,0.,cap);
    // Avoid reusing the very large Adaptive range. A bounded reserve absorbs
    // louder peaks without forcing prolonged deep compression of the body.
    q.range=std::clamp(std::max(target*1.45,target+.5),.1,std::min(maxRange,cap*1.5+1.));
    if(f==CompressionFlavor::VariableMu)q.range=std::min(q.range,10.);
    const double ref=q.peak-(styleRms(f)?std::clamp(c.crest,3.,18.):0.);
    q.threshold=styleThreshold(ref,std::min(q.range-.01,target),q.ratio,q.knee,q.range,f);
  }
}
// R081: learn in the domain used by the selected model, after its timing and
// curve policy. Raw 20ms peak/power distributions are a proxy for the actual
// filtered, time-smoothed detector, not an exact prediction of rendered GR.
// This is UI-thread only and uses the final capture at the selected crossovers.
struct ModelDistribution {
  double loud=-120.,body=-120.,quiet=-120.; int windows=0;
};
inline ModelDistribution modelDistribution(const LearnData& d,int band,bool rms,bool linked){
  ModelDistribution out; if(band<0||band>=4)return out;
  std::array<double,LearnWindows> levels{}; double top=-120.;
  auto level=[&](const LearnWindow& w){
    if(rms){const double power=linked&&w.linkedPowerMeasured?w.mainLinkedPower[band]:w.main[band];
      return 10.*std::log10(std::max(1e-24,power));}
    return db(w.mainPeakMeasured?w.mainBandPeak[band]:w.peak[band]);
  };
  for(const auto& w:d.windows){const double v=level(w);if(std::isfinite(v))top=std::max(top,v);}
  if(top<-75.)return out;
  const double gate=std::max(-75.,top-36.);
  for(const auto& w:d.windows){const double v=level(w);if(std::isfinite(v)&&v>=gate)levels[out.windows++]=v;}
  if(out.windows<10)return out;
  out.loud=quantile(levels,out.windows,.92);out.body=quantile(levels,out.windows,.50);out.quiet=quantile(levels,out.windows,.20);
  return out;
}
inline double modelReduction(double level,const GuessBand& q,CompressionFlavor f){
  return -(f==CompressionFlavor::VariableMu?muCurve(level,q.threshold,q.ratio,q.knee,q.range):curve(level,q.threshold,q.ratio,q.knee,q.range));
}
// Slow, dynamic phrases need different timing from short attacks even when
// the spectral classifier is uncertain. Use the actual RMS envelope, never
// an instrument label alone. This is intentionally bounded: the named gain
// cell owns its own long-term memory and FET/limiter attack stays fast.
inline void refineNamedInternalTiming(GuessBand& q,const ModelDistribution& rms,CompressionFlavor f){
  if(rms.windows<10||limitingStyle(f)||f==CompressionFlavor::Adaptive)return;
  const auto& c=q.character;const double motion=std::max(0.,rms.loud-rms.quiet);
  const double sustained=std::clamp((c.medianRunMs-140.)/460.,0.,1.)*
    std::clamp((c.strongDuty-.25)/.45,0.,1.)*std::clamp(motion/12.,0.,1.);
  if(sustained<=0.||c.kind==SignalKind::ShortHits)return;
  switch(f){
    case CompressionFlavor::FET:q.release=std::min(450.,q.release*(1.+.45*sustained));break;
    case CompressionFlavor::VCA:q.attack=std::min(30.,q.attack*(1.+.35*sustained));q.release=std::min(350.,q.release*(1.+.35*sustained));break;
    case CompressionFlavor::Optical:q.attack=std::min(32.,q.attack*(1.+.20*sustained));q.release=std::min(550.,q.release*(1.+.15*sustained));break;
    case CompressionFlavor::VariableMu:q.attack=std::min(60.,q.attack*(1.+.30*sustained));q.release=std::min(480.,q.release*(1.+.20*sustained));break;
    case CompressionFlavor::Tape:q.attack=std::min(30.,q.attack*(1.+.30*sustained));q.release=std::min(400.,q.release*(1.+.25*sustained));break;
    case CompressionFlavor::Parallel:q.release=std::min(250.,q.release*(1.+.30*sustained));break;
    case CompressionFlavor::Downward:q.attack=std::min(200.,q.attack*(1.+.25*sustained));q.release=std::min(1000.,q.release*(1.+.30*sustained));break;
    case CompressionFlavor::Upward:q.release=std::min(350.,q.release*(1.+.30*sustained));break;
    default:break;
  }
}
inline void calibrateNamedModel(Guess& g,const LearnData& d,Strength intensity,CompressionFlavor f){
  if(g.status!=GuessStatus::Ready||f==CompressionFlavor::Adaptive)return;
  const int rank=strengthRank(intensity);
  for(int b=0;b<4;++b){auto& q=g.bands[b];if(!q.selected||q.source>=ExternalBand||!q.wide)continue;
    const bool upward=f==CompressionFlavor::Upward;
    const auto dist=modelDistribution(d,b,upward||styleRms(f),!upward);
    if(dist.windows<10)continue;
    refineNamedInternalTiming(q,upward||styleRms(f)?dist:modelDistribution(d,b,true,true),f);
    const double motion=std::max(0.,dist.loud-dist.quiet);
    if(upward){
      // Combined downward control and upward lift. Keep pure upward available
      // manually (ratio 1, range 0). Downward control uses the actual peak
      // distribution, as the conventional detector is peak-based.
      q.learnedLiftScale=.25+.75*std::clamp(motion/12.,0.,1.);
    }
    const auto control=upward?modelDistribution(d,b,false,true):dist;
    if(control.windows<10)continue;
    std::array<double,5> loud{{1.5,3.5,7.,12.,20.}},body{{0.,.6,2.5,6.,12.}};
    std::array<double,5> ratio{{1.8,2.5,4.,7.,12.}};
    switch(f){
      case CompressionFlavor::FET:ratio={{4.,4.,6.,10.,16.}};break;
      case CompressionFlavor::Limiting:case CompressionFlavor::TrueLimiting:
        loud={{2.,5.,10.,18.,30.}};body={{0.,1.,4.,10.,22.}};ratio={{20.,20.,20.,20.,20.}};break;
      case CompressionFlavor::Upward:
        loud={{1.5,4.,8.,14.,23.}};body={{0.,.5,3.,8.,15.}};ratio={{1.8,2.5,4.,7.,12.}};break;
      case CompressionFlavor::VCA:loud={{1.,4.,7.,12.,20.}};body={{0.,1.4,3.,7.,14.}};ratio={{1.5,2.5,3.5,5.,8.}};break;
      case CompressionFlavor::Optical:loud={{1.5,3.5,6.,10.,16.}};body={{0.,.6,2.,5.,9.}};ratio={{2.,2.5,3.5,5.,7.}};break;
      case CompressionFlavor::VariableMu:loud={{1.2,3.,5.5,9.,14.}};body={{0.,.5,1.8,4.,8.}};ratio={{2.,2.5,3.5,5.,7.}};break;
      case CompressionFlavor::Tape:loud={{1.,3.,5.5,10.,16.}};body={{0.,.5,2.,5.,9.}};ratio={{1.5,2.,3.,5.,7.}};break;
      case CompressionFlavor::Parallel:loud={{2.,7.5,12.,20.,30.}};body={{0.,2.8,6.,12.,22.}};ratio={{4.,5.,8.,12.,18.}};q.mix=std::max(q.mix,std::array<double,5>{.26,.56,.68,.82,.94}[rank]);break;
      default:break;
    }
    // Steady material is still intentionally compressed at high intensity;
    // the weak/light options alone substantially favor existing dynamics.
    const double need=.60+.40*std::clamp(motion/12.,0.,1.);
    const double scale=rank<2?need:rank==2?.85+.15*need:1.;
    const double target=loud[rank]*scale;
    q.ratio=std::max(q.ratio,ratio[rank]);
    if(limitingStyle(f))q.peak=control.loud;
    q.range=std::min(maxRange,std::max(target*1.35+1.,body[rank]+std::max(0.,control.loud-control.body)+1.));
    q.threshold=styleThreshold(control.loud,target,q.ratio,q.knee,q.range,f);
    if(rank>=2){
      // A sparse transient must not set Moderate to an extreme threshold.
      const double bodyReference=rank==2?std::max(control.body,control.loud-8.):control.body;
      q.threshold=std::min(q.threshold,styleThreshold(bodyReference,body[rank],q.ratio,q.knee,q.range,f));
    }else if(control.loud-control.body>=4.){
      const double bodyLimit=std::max(.2,body[rank]);
      if(modelReduction(control.body,q,f)>bodyLimit)
        q.threshold=std::max(q.threshold,styleThreshold(control.body,bodyLimit,q.ratio,q.knee,q.range,f));
    }
    // Do not automatically recover enough gain to erase the selected strong
    // compression. Manual makeup and recovery remain available.
    if(rank>=2)q.autoMakeup*=std::array<double,5>{1.,1.,.5,.25,0.}[rank];

  }
}
// Calibrate peak mode against the live narrow detector rather than broadband
// sample/RMS amplitudes. All local maxima share the threshold but react
// independently, continuously, at the actual detector's control rate.
// Strongest rank intentionally targets the lower occupied spectral peaks,
// not just the loudest time-window peak. No fixed frequency selection.
inline bool calibrateInternalPeaks(GuessBand& q,const LearnData& d,int band,Strength intensity,CompressionFlavor flavor){
  if(!q.selected||q.source>=ExternalBand||!allowsInternalPeaks(flavor))return false;
  std::array<double,LearnWindows> levels{},lower{};int n=0,nlow=0;double top=0.;
  for(const auto& w:d.windows)if(w.narrowMeasured)top=std::max(top,w.narrowPeak[band]);
  if(top<amp(-75.))return false;
  const double gate=std::max(amp(-75.),top*amp(-36.));
  for(const auto& w:d.windows)if(w.narrowMeasured&&w.narrowPeak[band]>=gate){
    levels[n++]=db(w.narrowPeak[band]);if(w.narrowLower[band]>=gate)lower[nlow++]=db(w.narrowLower[band]);}
  if(n<10)return false;
  const double loud=quantile(levels,n,.92),body=quantile(levels,n,.50),quiet=quantile(levels,n,.20);
  const double occupied=nlow>=10?quantile(lower,nlow,.35):quiet;
  const int rank=strengthRank(intensity);
  constexpr double target[]={2.5,6.,12.,23.,38.}, ratios[]={2.,3.,5.,10.,20.},ranges[]={6.,12.,22.,40.,64.};
  const double dynamics=std::clamp((loud-quiet)/18.,0.,1.);
  const double desired=target[rank]*(rank<2?.85+.15*dynamics:1.);
  q.source=InternalBand;q.wide=false;q.detectorCalibrated=true;q.detectorPeak=loud;
  q.ratio=std::max(q.ratio,ratios[rank]);q.range=ranges[rank];
  // The heavy endpoint is intentionally a sound-design effect. A large
  // range is required to lower multiple partials, not a small broadband plateau.
  q.knee=std::min(q.knee,std::array<double,5>{10.,8.,6.,3.,1.}[rank]);
  const double old=q.threshold;
  q.threshold=internalThreshold(loud,desired,q.ratio,q.knee,q.range);
  if(rank>=2)q.threshold=std::min(q.threshold,body-std::array<double,5>{0.,0.,3.,12.,25.}[rank]);
  if(rank==4)q.threshold=std::min(q.threshold,occupied-4.);
  q.threshold=std::clamp(q.threshold,minThreshold,0.);q.detectorCorrection=q.threshold-old;
  // A fast gain envelope still respects the resonator's finite settling
  // time. Do not let long bus-compressor attack prevent moving-peak cuts.
  q.attack=std::min(q.attack,std::array<double,5>{22.,14.,8.,4.,2.}[rank]);
  q.mix=flavor==CompressionFlavor::Parallel?q.mix:std::max(q.mix,std::array<double,5>{.85,.94,.99,1.,1.}[rank]);
  q.autoMakeup*=std::array<double,5>{.5,.35,.15,0.,0.}[rank];
  // Avoid exchanging the requested peak contrast for automatic broadband glue.
  q.glue=0.;return true;
}

}
