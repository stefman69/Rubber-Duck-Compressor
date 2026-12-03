#pragma once
#include "Telemetry.h"
#include <atomic>
#include <cstdint>
#include <vector>
namespace mb4 {
// 20 ms non-overlapping windows. 8 seconds of processed audio, no FFT or
// allocations on the audio thread. Statistics use the actual detector filters.
constexpr int LearnWindows=400;
struct LearnWindow { Quad main{},side{},peak{},focusPeak{}; double mainPeak=0,sidePeak=0; };
struct LearnData { unsigned token=0; bool disconnected=false; std::array<LearnWindow,LearnWindows> windows{}; };
struct FocusGuess { double hz=0,q=3,depth=6,width=0; bool broadBass=false,combined=false,moving=false; };
using FocusPlan=std::array<FocusGuess,4>;
struct GuessBand { FocusGuess focus{}; bool selected=false; double threshold=-18,ratio=1,attack=10,release=100,knee=6,range=0,overlap=0,peak=-120; int source=ExternalBand; };
enum class GuessStatus { NoSignal, NoOverlap, Ready };
struct Guess { GuessStatus status=GuessStatus::NoSignal; std::array<GuessBand,4> bands{}; int activeWindows=0; bool transient=false; std::array<double,2> peakHz{}; int peakCount=0; };
// Single UI producer of requests, audio producer of result, single UI consumer.
// Result slot is immutable while ready is true; tokens reject canceled results.
struct LearnRequest { unsigned token=0;bool overrideCross=false,internal=false;std::array<double,3> cross{}; FocusPlan focus{}; };
class Learner {
  static_assert(std::atomic<unsigned>::is_always_lock_free,"lock-free learning tokens required");
  std::atomic<unsigned> request{0},progress{0};std::atomic<bool> hasCross{false}, internalMode{false};std::array<std::atomic<int>,3> requestedCross{{120,800,4000}};std::atomic<bool> ready{false};
  std::array<std::atomic<int>,4> requestedHz{},requestedQ{};
  unsigned serial=0,active=0;bool finished=false,published=false;
  int pos=0,frames=0,windowSize=960;double rate=48000;
  std::array<double,3> cross{};LearnData capture{},mailbox{};LearnWindow window{};
  void restart(unsigned id,double sr,const std::array<double,3>& x){active=id;rate=sr;cross=x;finished=false;published=false;pos=frames=0;windowSize=std::max(1,int(std::round(sr*.020)));capture.token=id;capture.disconnected=false;window={};progress.store(0,std::memory_order_relaxed);}
public:
  unsigned start(bool internal=false){request.store(0,std::memory_order_release);internalMode.store(internal,std::memory_order_relaxed);hasCross.store(false,std::memory_order_relaxed);if(++serial==0)++serial;request.store(serial,std::memory_order_release);return serial;}
  unsigned start(const std::array<double,3>& x,const FocusPlan& focus={},bool internal=false){request.store(0,std::memory_order_release);internalMode.store(internal,std::memory_order_relaxed);for(int i=0;i<3;++i)requestedCross[i].store(int(std::round(x[i])),std::memory_order_relaxed);for(int b=0;b<4;++b){requestedHz[b].store(int(std::round(focus[b].hz)),std::memory_order_relaxed);requestedQ[b].store(int(std::round(focus[b].q*100)),std::memory_order_relaxed);}hasCross.store(true,std::memory_order_relaxed);if(++serial==0)++serial;request.store(serial,std::memory_order_release);return serial;}
  LearnRequest requested()const{LearnRequest r;r.token=request.load(std::memory_order_acquire);if(!r.token)return r;r.internal=internalMode.load(std::memory_order_relaxed);r.overrideCross=hasCross.load(std::memory_order_relaxed);if(r.overrideCross)for(int i=0;i<3;++i)r.cross[i]=requestedCross[i].load(std::memory_order_relaxed);if(r.overrideCross)for(int b=0;b<4;++b){r.focus[b].hz=requestedHz[b].load(std::memory_order_relaxed);r.focus[b].q=requestedQ[b].load(std::memory_order_relaxed)/100.;}if(request.load(std::memory_order_acquire)!=r.token)return {};return r;}
  void cancel(){request.store(0,std::memory_order_release);}
  int percent()const{return int(progress.load(std::memory_order_relaxed)*100/LearnWindows);}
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
  void push(const AnalysisSample& s){if(finished)return;for(int i=0;i<4;++i){window.main[i]+=s.mainPower[i];window.side[i]+=s.sidePower[i];window.peak[i]=std::max(window.peak[i],s.sidePeak[i]);window.focusPeak[i]=std::max(window.focusPeak[i],s.focusPeak[i]);}window.mainPeak=std::max(window.mainPeak,s.mainPeak);window.sidePeak=std::max(window.sidePeak,s.fullSidePeak);
    if(++frames==windowSize){for(int i=0;i<4;++i){window.main[i]/=frames;window.side[i]/=frames;}capture.windows[pos++]=window;window={};frames=0;progress.store(unsigned(pos),std::memory_order_relaxed);if(pos==LearnWindows){finished=true;if(!ready.load(std::memory_order_acquire)){mailbox=capture;published=true;ready.store(true,std::memory_order_release);}}}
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
inline void calibrateFocus(Guess& g,const LearnData& d,const FocusPlan& plan,int count){
  for(int b=0;b<count;++b){auto& q=g.bands[b];q.focus={};if(!q.selected||plan[b].hz<=0)continue;std::array<double,LearnWindows> peaks{};int n=0;double top=0;for(auto& w:d.windows)top=std::max(top,w.focusPeak[b]);const double gate=std::max(amp(-65),top*.1);for(auto& w:d.windows)if(w.focusPeak[b]>=gate&&w.mainPeak>=amp(-75))peaks[n++]=db(w.focusPeak[b]);if(n<10)continue;const double level=quantile(peaks,n,plan[b].moving?.35:.70);const double threshold=std::clamp(std::round((level-plan[b].depth/(1.-1./q.ratio))*10)/10.,minThreshold,0.);if(level<=threshold)continue;q.focus=plan[b];q.threshold=std::min(q.threshold,threshold);}
}
enum class Strength { Light=0, Moderate=1, Aggressive=2, Heavy=3 };
inline double strengthFactor(Strength s){return s==Strength::Light?.50:s==Strength::Heavy?2.75:s==Strength::Aggressive?1.60:1.;}
inline double strengthCeilingScale(Strength s){return s==Strength::Heavy?2.75/3.:s==Strength::Aggressive?1.60/1.75:1.;}
inline void adjustStrength(Guess& g, Strength s){
  if(s==Strength::Moderate)return;const double f=strengthFactor(s);
  for(auto& b:g.bands){if(!b.selected)continue;
    const double target=std::max(0.,(b.peak-b.threshold)*(1.-1./b.ratio))*f;
    b.ratio=std::clamp(1.+(b.ratio-1.)*f,1.1,20.);
    b.threshold=std::clamp(b.peak-target/(1.-1./b.ratio),minThreshold,0.);
    b.range=std::clamp(b.range*f,0.,maxRange*strengthCeilingScale(s));
  }
}
inline void adjustFocusStrength(FocusPlan& plan,Strength s){for(auto& f:plan)if(f.hz>0){f.depth=std::min((f.broadBass?66.:maxFocusDepth)*strengthCeilingScale(s),f.depth*strengthFactor(s));if(f.width>0){f.width=std::clamp(f.width*(f.combined?(s==Strength::Heavy?1.15:1.):(s==Strength::Light?.65:s==Strength::Heavy?1.15:s==Strength::Aggressive?1.:.85)),0.,maxFocusWidth);if(f.combined||f.moving){const double r=std::exp2(f.width*.5);f.q=std::clamp(std::min(f.q,std::floor(20./(r-1./r))/20.),.35,12.);}}}}
// Analyze the private, unprocessed main-signal detector, not the output.
inline Guess recommendInternal(const LearnData& d,int count,Strength strength){
  Guess g;count=std::clamp(count,1,4);Quad energy{};double total=0,top=0;
  for(auto& w:d.windows)top=std::max(top,w.mainPeak);
  if(top<amp(-75))return g;
  for(auto& w:d.windows){if(w.mainPeak<std::max(amp(-75),top*.01))continue;++g.activeWindows;for(int b=0;b<count;++b)energy[b]+=w.main[b];}
  for(auto v:energy)total+=v;if(g.activeWindows<10||total<=1e-18)return g;
  g.status=GuessStatus::NoOverlap;
  for(int b=0;b<count;++b){if(energy[b]/total<.003)continue;
    std::array<double,LearnWindows> levels{};double peak=0;int n=0;for(auto& w:d.windows)peak=std::max(peak,w.peak[b]);
    for(auto& w:d.windows)if(w.peak[b]>=std::max(amp(-75),peak*.025))levels[n++]=db(w.peak[b]);if(n<5)continue;
    auto& q=g.bands[b];q.selected=true;q.source=InternalBand;q.peak=quantile(levels,n,.85);double low=quantile(levels,n,.35),spread=std::max(0.,q.peak-low);
    double f=strengthFactor(strength),desired=std::clamp((2.+spread*.22)*f,1.,(strength==Strength::Heavy?24.:14.)*strengthCeilingScale(strength));
    q.ratio=std::clamp(1.+(1.5+spread*.10)*f,1.5,strength==Strength::Heavy?20.:12.);q.threshold=std::clamp(q.peak-desired/(1.-1./q.ratio),minThreshold,0.);
    q.attack=spread>10?3.:12.;q.release=spread>10?90.:160.;q.knee=6.;q.range=desired+3.;q.overlap=energy[b]/total;g.status=GuessStatus::Ready;
  }return g;
}
// No automatic overwrite if the user/host changed parameters during learning.
template<size_t N> inline bool unchanged(const std::array<double,N>& a,const std::array<double,N>& b){for(size_t i=0;i<N;++i)if(std::abs(a[i]-b[i])>1e-8)return false;return true;}
}
