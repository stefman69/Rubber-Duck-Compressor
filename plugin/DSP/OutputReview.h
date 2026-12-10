#pragma once
#include "Learn.h"
#include <memory>
#include <chrono>
#include <optional>
namespace mb4 {
// UI-owned, bounded contiguous capture. Never concatenate missing audio frames.
struct ReviewCapture {
  std::vector<std::array<float,4>> samples;
  double rate=0.; unsigned sequence=0,route=0,epoch=0;
  size_t oldest=0; unsigned revision=0;
  void clear(){samples.clear();rate=0.;sequence=0;oldest=0;++revision;}
  void release(){clear();std::vector<std::array<float,4>>{}.swap(samples);}
  void append(const SpectrumFrame& f){
    if(!std::isfinite(f.rate)||f.rate<8000||f.rate>192000)return;
    if(f.rate!=rate||f.routeGeneration!=route||f.resetGeneration!=epoch||f.sequence!=sequence+1)clear();
    const auto limit=size_t(2.*f.rate);
    rate=f.rate;route=f.routeGeneration;epoch=f.resetGeneration;sequence=f.sequence;++revision;
    for(size_t i=0;i<FFTSize;++i){
      const std::array<float,4> x{{f.l[i],f.r[i],f.sl[i],f.sr[i]}};
      if(samples.size()<limit)samples.push_back(x);
      else{samples[oldest]=x;oldest=(oldest+1)%limit;}
    }
  }
  // Linearize the moved capture once per review, never per FFT frame.
  void linearize(){if(oldest&&oldest<samples.size())std::rotate(samples.begin(),samples.begin()+oldest,samples.end());oldest=0;}
  bool usable()const{return rate>=8000&&samples.size()>=size_t(rate*1.5);}
};
struct ReviewMetrics {
  double power=0,peak=0,quietPower=0,loudPower=0,guardReduction=0,activeLoss90=0,activeBoost90=0;size_t n=0,quietN=0,loudN=0;bool finite=true;
  double rmsDb()const{return 10.*std::log10(std::max(1e-24,power/std::max(size_t(1),n)));}
  double peakDb()const{return db(peak);}
  double crest()const{return peakDb()-rmsDb();}
  double contrast()const{return 10.*std::log10(std::max(1e-24,loudPower/std::max(size_t(1),loudN))/std::max(1e-24,quietPower/std::max(size_t(1),quietN)));}
};
// One controlled reference + original candidate + up to two softened
// candidates. The reference and candidates see identical samples at native SR.
// No audio-thread use. The UI calls advance in bounded time slices.
class OutputReview {
  ReviewCapture capture;
  std::unique_ptr<Engine> engine;
  std::array<Settings,4> settings;
  std::array<ReviewMetrics,4> metrics{};
  std::vector<double> levels;
  // Reference and candidates share the same source-time windows even when
  // their limiter algorithms have different latency. UI-owned only.
  struct WindowEnergy { double power=0.; size_t n=0; };
  std::array<std::vector<WindowEnergy>,4> rendered;
  size_t endSample=0,delay=0; double activeGate=0.;
  void summarizeWindows(ReviewMetrics& m){
    if(stage==0)return;
    std::vector<double> changes;
    for(size_t i=0;i<levels.size();++i){
      const auto& r=rendered[0][i];const auto& c=rendered[stage][i];
      if(levels[i]<activeGate||r.n<window/2||r.n!=c.n||r.power/r.n<1e-12)continue;
      changes.push_back(10.*std::log10(std::max(1e-24,c.power)/r.power));
    }
    if(changes.size()<4)return;
    std::sort(changes.begin(),changes.end());
    const size_t k=(changes.size()-1)/10;
    m.activeLoss90=std::max(0.,-changes[k]);
    m.activeBoost90=std::max(0.,changes[changes.size()-1-k]);
  }
  size_t pos=0,warmup=0,window=1; int stage=0,best=1,lastStage=2;
  bool external=false,done=false,valid=false;Strength strength;CompressionFlavor flavor;
  double lo=0,hi=0;
  void beginStage(){engine->reset(capture.rate);engine->set(settings[stage]);pos=0;delay=settings[stage].peakAlgorithm?size_t(TruePeakGuard::latencySamples(capture.rate)):0u;}
  double score(const ReviewMetrics& m)const{
    const auto& r=metrics[0];if(!m.finite||!m.n)return 1e9;
    const double change=m.rmsDb()-r.rmsDb();
    // Intensity-aware guardrails, not a target loudness or an aesthetic score.
    const int rank=strengthRank(strength);const bool named=flavor!=CompressionFlavor::Adaptive;
    const double maxLoss=external?(named?std::array<double,5>{5,9,15,26,40}[rank]:std::array<double,5>{5,9,15,24,30}[rank]):(named?std::array<double,5>{3,6,12,22,36}[rank]:std::array<double,5>{3,5,12,20,38}[rank]);
    const double maxBoost=std::array<double,5>{3,5,7,9,11}[rank];
    double s=std::max(0.,-change-maxLoss)+std::max(0.,change-maxBoost);
    // In Limiter style, the sample-peak guard is an intentional stage.
    // Bound its workload instead of rejecting all purposeful peak limiting.
    const double guardBudget=!external&&limitingStyle(flavor)?std::array<double,5>{3.,5.,7.,9.,12.}[rank]:1.;
    s+=std::max(0.,m.guardReduction-guardBudget);
    // A quiet tail can conceal a crushed active passage in overall RMS.
    // Limit recurrent local loss/boost, not isolated sample peaks. The
    // intentional deep cuts of external and limiter models are exempt.
    if(named&&!external&&!limitingStyle(flavor)){
      const double localLoss=std::array<double,5>{4.5,8.,15.,28.,42.}[rank];
      const double localBoost=std::array<double,5>{4.,6.,8.,10.,12.}[rank];
      s+=std::max(0.,m.activeLoss90-localLoss)+std::max(0.,m.activeBoost90-localBoost);
    }
    s+=2.*std::max(0.,m.peakDb()-std::max(-.3,r.peakDb())-.2);
    // Only compare dynamic contrast when both groups actually contain signal.
    if(!external&&r.quietN&&r.loudN&&r.contrast()>6.)s+=std::max(0.,r.contrast()-m.contrast()-(named?std::array<double,5>{3,6,12,24,36}[rank]:std::array<double,5>{3,5,12,18,32}[rank]));
    return s;
  }
public:
  OutputReview(ReviewCapture c,Settings reference,Settings candidate,Settings softened,bool ext,Strength s,CompressionFlavor f=CompressionFlavor::Adaptive,std::optional<Settings> conservative=std::nullopt):capture(std::move(c)),settings{{reference,candidate,softened,conservative.value_or(softened)}},external(ext),strength(s),flavor(f){
    lastStage=conservative?3:2;
    if(!capture.usable()){done=true;return;}
    capture.linearize();
    warmup=size_t(capture.rate*.35);window=std::max(size_t(1),size_t(capture.rate*.020));
    std::vector<double> sideLevels;
    for(size_t i=0;i<capture.samples.size();i+=window){double p=0,sp=0;size_t n=0;for(size_t j=i;j<std::min(i+window,capture.samples.size());++j){const auto& x=capture.samples[j];for(float v:x)if(!std::isfinite(v)){done=true;return;}p+=(double(x[0])*x[0]+double(x[1])*x[1])*.5;sp+=(double(x[2])*x[2]+double(x[3])*x[3])*.5;++n;}levels.push_back(p/n);sideLevels.push_back(sp/n);}
    size_t maxDelay=0;for(const auto& s:settings)if(s.peakAlgorithm)maxDelay=std::max(maxDelay,size_t(TruePeakGuard::latencySamples(capture.rate)));
    endSample=capture.samples.size()-maxDelay;
    // Ignore warm-up and near-silent windows in contrast quantiles. For sparse
    // material the old full-capture quartiles could both describe silence.
    std::vector<double> sorted;double top=0.;
    for(size_t i=0;i<levels.size();++i)if(i*window>=warmup&&(i+1)*window<=endSample)top=std::max(top,levels[i]);
    activeGate=std::max(1e-8,top*1e-4);
    for(size_t i=0;i<levels.size();++i)if(i*window>=warmup&&(i+1)*window<=endSample&&levels[i]>=activeGate)sorted.push_back(levels[i]);
    if(sorted.empty()){done=true;return;}
    if(external){
      // Pre-roll and discarded warmup are not evidence of useful ducking.
      double sideTop=0.;for(size_t i=0;i<levels.size();++i)if(i*window>=warmup&&(i+1)*window<=endSample)sideTop=std::max(sideTop,sideLevels[i]);
      const double sideGate=std::max(1e-9,sideTop*1e-4);
      bool overlap=false;for(size_t i=0;i<levels.size();++i)if(i*window>=warmup&&(i+1)*window<=endSample&&levels[i]>=activeGate&&sideLevels[i]>=sideGate){overlap=true;break;}
      if(!overlap){done=true;return;}
    }
    std::sort(sorted.begin(),sorted.end());hi=sorted[sorted.size()*3/4];lo=sorted[sorted.size()/4];if(lo>=hi*.25)lo=0.;
    for(auto& w:rendered)w.resize(levels.size());
    engine=std::make_unique<Engine>();valid=true;beginStage();
  }
  // Exposed sample budget for deterministic regression; wall-clock cap for UI.
  bool advance(size_t maxSamples=4096,double maxMs=3.){
    const auto until=std::chrono::steady_clock::now()+std::chrono::duration<double,std::milli>(maxMs);
    while(!done&&maxSamples--){const auto& x=capture.samples[pos];auto y=engine->tick(x[0],x[1],x[2],x[3],external);auto& m=metrics[stage];
      if(!std::isfinite(y[0])||!std::isfinite(y[1]))m.finite=false;
      else if(pos>=delay+warmup&&pos-delay<endSample){const double p=(y[0]*y[0]+y[1]*y[1])*.5;m.power+=p;++m.n;m.guardReduction=std::max(m.guardReduction,-engine->peakReduction());m.peak=std::max({m.peak,std::abs(y[0]),std::abs(y[1])});const auto index=(pos-delay)/window;const auto l=levels[index];auto& w=rendered[stage][index];w.power+=p;++w.n;if(l>=hi){m.loudPower+=p;++m.loudN;}else if(lo>0.&&l<=lo&&l>=activeGate){m.quietPower+=p;++m.quietN;}}
      if(++pos==capture.samples.size()){
        summarizeWindows(m);
        if(stage==0&&!m.finite){valid=false;done=true;break;}
        if(stage>0){if(stage==1||score(m)<score(metrics[best]))best=stage;
          if(score(m)<=.01||stage==lastStage){done=true;break;}}
        ++stage;beginStage();
      }
      if((maxSamples&63u)==0&&std::chrono::steady_clock::now()>=until)break;
    }return done;
  }
  bool usable()const{return valid;}
  bool complete()const{return done;}
  int chosenStage()const{return best;}
  bool softened()const{return done&&valid&&best>1;}
  // Invalid review (e.g. sparse trigger) returns the rolling capture to the editor.
  ReviewCapture takeCapture(){return std::move(capture);}
  bool acceptable()const{return done&&valid&&score(chosen())<=.01;}
  const ReviewMetrics& reference()const{return metrics[0];}
  const ReviewMetrics& original()const{return metrics[1];}
  const ReviewMetrics& chosen()const{return metrics[best];}
};
inline void softenRecommendation(Guess& g,Guess& extras,int count,CompressionFlavor flavor=CompressionFlavor::Adaptive,double factor=.65){
  factor=std::clamp(factor,0.,1.);
  for(int b=0;b<count;++b){auto& q=g.bands[b];auto& e=extras.bands[b];if(q.selected){if(limitingStyle(flavor)&&q.source<ExternalBand){
      const double desired=factor*std::max(0.,-curve(q.peak,q.threshold,q.ratio,q.knee,q.range));
      q.range*=factor;q.threshold=internalThreshold(q.peak,std::min(desired,q.range),q.ratio,q.knee,q.range);
    }else{q.ratio=1.+factor*(q.ratio-1.);q.range*=factor;}q.focus.depth*=factor;q.glue*=factor;q.autoMakeup*=factor;q.warmth*=1.-(1.-factor)*(.20/.35);}if(e.selected){e.glue*=factor;e.autoMakeup*=factor;e.warmth*=1.-(1.-factor)*(.20/.35);}}
}
}
