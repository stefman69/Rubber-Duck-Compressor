#pragma once
#include "Learn.h"
#include <memory>
#include <chrono>
namespace mb4 {
// UI-owned, bounded contiguous capture. Never concatenate missing audio frames.
struct ReviewCapture {
  std::vector<std::array<float,4>> samples;
  double rate=0.; unsigned sequence=0,route=0,epoch=0;
  void clear(){samples.clear();rate=0.;sequence=0;}
  void append(const SpectrumFrame& f){
    if(!std::isfinite(f.rate)||f.rate<8000||f.rate>192000)return;
    if(f.rate!=rate||f.routeGeneration!=route||f.resetGeneration!=epoch){clear();}
    const auto limit=size_t(2.*f.rate);
    if(samples.size()>=limit)return;
    if(f.sequence!=sequence+1)samples.clear();
    rate=f.rate;route=f.routeGeneration;epoch=f.resetGeneration;sequence=f.sequence;
    const auto n=std::min(size_t(FFTSize),limit-samples.size());
    for(size_t i=0;i<n;++i)samples.push_back({f.l[i],f.r[i],f.sl[i],f.sr[i]});
  }
  bool usable()const{return rate>=8000&&samples.size()>=size_t(rate*1.5);}
};
struct ReviewMetrics {
  double power=0,peak=0,quietPower=0,loudPower=0,guardReduction=0;size_t n=0,quietN=0,loudN=0;bool finite=true;
  double rmsDb()const{return 10.*std::log10(std::max(1e-24,power/std::max(size_t(1),n)));}
  double peakDb()const{return db(peak);}
  double crest()const{return peakDb()-rmsDb();}
  double contrast()const{return 10.*std::log10(std::max(1e-24,loudPower/std::max(size_t(1),loudN))/std::max(1e-24,quietPower/std::max(size_t(1),quietN)));}
};
// One controlled reference + original candidate + at most one softened
// candidate. The reference and candidates see identical samples at native SR.
// No audio-thread use. The UI calls advance in bounded time slices.
class OutputReview {
  ReviewCapture capture;
  std::unique_ptr<Engine> engine;
  std::array<Settings,3> settings;
  std::array<ReviewMetrics,3> metrics{};
  std::vector<double> levels;
  size_t pos=0,warmup=0,window=1; int stage=0;
  bool external=false,done=false,valid=false;Strength strength;CompressionFlavor flavor;
  double lo=0,hi=0;
  void beginStage(){engine->reset(capture.rate);engine->set(settings[stage]);pos=0;}
  double score(const ReviewMetrics& m)const{
    const auto& r=metrics[0];if(!m.finite||!m.n)return 1e9;
    const double change=m.rmsDb()-r.rmsDb();
    // Intensity-aware guardrails, not a target loudness or an aesthetic score.
    const double maxLoss=external?std::array<double,4>{5,9,15,24}[int(strength)]:std::array<double,4>{3,5,20,38}[int(strength)];
    const double maxBoost=std::array<double,4>{3,5,7,9}[int(strength)];
    double s=std::max(0.,-change-maxLoss)+std::max(0.,change-maxBoost);
    // In Limiter style, the sample-peak guard is an intentional stage.
    // Bound its workload instead of rejecting all purposeful peak limiting.
    const double guardBudget=!external&&limitingStyle(flavor)?std::array<double,4>{3.,6.,9.,12.}[int(strength)]:1.;
    s+=std::max(0.,m.guardReduction-guardBudget);
    s+=2.*std::max(0.,m.peakDb()-std::max(-.3,r.peakDb())-.2);
    // Only compare dynamic contrast when both groups actually contain signal.
    if(!external&&r.quietN&&r.loudN&&r.contrast()>6.)s+=std::max(0.,r.contrast()-m.contrast()-std::array<double,4>{3,5,18,32}[int(strength)]);
    return s;
  }
public:
  OutputReview(ReviewCapture c,Settings reference,Settings candidate,Settings softened,bool ext,Strength s,CompressionFlavor f=CompressionFlavor::Adaptive):capture(std::move(c)),engine(std::make_unique<Engine>()),settings{{reference,candidate,softened}},external(ext),strength(s),flavor(f){
    if(!capture.usable()){done=true;return;}
    warmup=size_t(capture.rate*.35);window=std::max(size_t(1),size_t(capture.rate*.020));
    double sideEnergy=0.;for(size_t i=0;i<capture.samples.size();i+=window){double p=0;size_t n=0;for(size_t j=i;j<std::min(i+window,capture.samples.size());++j){const auto& x=capture.samples[j];for(float v:x)if(!std::isfinite(v)){done=true;return;}p+=(double(x[0])*x[0]+double(x[1])*x[1])*.5;sideEnergy+=(double(x[2])*x[2]+double(x[3])*x[3])*.5;++n;}levels.push_back(p/n);}
    auto sorted=levels;std::sort(sorted.begin(),sorted.end());hi=sorted[sorted.size()*3/4];lo=sorted[sorted.size()/4];
    if(hi<1e-8||(external&&sideEnergy/capture.samples.size()<1e-9)){done=true;return;}if(lo>=hi*.25)lo=0.;
    valid=true;beginStage();
  }
  // Exposed sample budget for deterministic regression; wall-clock cap for UI.
  bool advance(size_t maxSamples=4096,double maxMs=3.){
    const auto until=std::chrono::steady_clock::now()+std::chrono::duration<double,std::milli>(maxMs);
    while(!done&&maxSamples--){const auto& x=capture.samples[pos];auto y=engine->tick(x[0],x[1],x[2],x[3],external);auto& m=metrics[stage];
      if(!std::isfinite(y[0])||!std::isfinite(y[1]))m.finite=false;
      else if(pos>=warmup){const double p=(y[0]*y[0]+y[1]*y[1])*.5;m.power+=p;++m.n;m.guardReduction=std::max(m.guardReduction,-engine->peakReduction());m.peak=std::max({m.peak,std::abs(y[0]),std::abs(y[1])});const auto delay=settings[stage].peakAlgorithm?size_t(TruePeakGuard::latencySamples(capture.rate)):0u;const auto l=levels[(pos>delay?pos-delay:0)/window];if(l>=hi){m.loudPower+=p;++m.loudN;}else if(lo>1e-10&&l<=lo&&l>1e-10){m.quietPower+=p;++m.quietN;}}
      if(++pos==capture.samples.size()){
        if(stage==0&&!m.finite){valid=false;done=true;break;}
        if(stage==1&&score(m)<=.01){done=true;break;}
        if(stage==2){done=true;break;}
        ++stage;beginStage();
      }
      if((maxSamples&63u)==0&&std::chrono::steady_clock::now()>=until)break;
    }return done;
  }
  bool usable()const{return valid;}
  bool complete()const{return done;}
  bool softened()const{return done&&valid&&stage==2&&score(metrics[2])<score(metrics[1]);}
  bool acceptable()const{return done&&valid&&score(chosen())<=.01;}
  const ReviewMetrics& reference()const{return metrics[0];}
  const ReviewMetrics& original()const{return metrics[1];}
  const ReviewMetrics& chosen()const{return metrics[softened()?2:1];}
};
inline void softenRecommendation(Guess& g,Guess& extras,int count,CompressionFlavor flavor=CompressionFlavor::Adaptive){
  for(int b=0;b<count;++b){auto& q=g.bands[b];auto& e=extras.bands[b];if(q.selected){if(limitingStyle(flavor)&&q.source<ExternalBand){
      const double desired=.65*std::max(0.,-curve(q.peak,q.threshold,q.ratio,q.knee,q.range));
      q.range*=.65;q.threshold=internalThreshold(q.peak,std::min(desired,q.range),q.ratio,q.knee,q.range);
    }else{q.ratio=1.+.65*(q.ratio-1.);q.range*=.65;}q.focus.depth*=.65;q.glue*=.65;q.autoMakeup*=.65;q.warmth*=.80;}if(e.selected){e.glue*=.65;e.autoMakeup*=.65;e.warmth*=.80;}}
}
}
