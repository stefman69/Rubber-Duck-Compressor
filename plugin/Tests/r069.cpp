#include "SignalFixtures.h"
#include "../DSP/OutputReview.h"
#include <iomanip>
// Deterministic bowed-string proxy: vibrato, sustained harmonics, changing
// note body, and a small number of high narrow peaks. No real-instrument claim.
static double violin(double t){
 const double phase=2*pi*440*t+.65*std::sin(2*pi*5.8*t);
 const double env=.22*(.62+.38*std::sin(2*pi*1.3*t)*std::sin(2*pi*1.3*t));
 return env*(std::sin(phase)+.47*std::sin(2*phase)+.25*std::sin(3*phase)+.18*std::sin(5*phase)+.09*std::sin(9*phase));
}
static std::unique_ptr<Capture> violinCapture(double gain){
 constexpr double sr=48000.;auto c=std::make_unique<Capture>();auto learner=std::make_unique<Learner>();auto fft=std::make_unique<Spectrum>();auto probe=std::make_unique<InternalDetectorProbe>();probe->reset(sr);
 SpectrumFrame frame;frame.rate=sr;std::array<LR,3> filters;for(int k=0;k<3;++k)filters[k].set(cross[k],sr);Tree tree;
 const auto id=learner->start(true);check(learner->beginBlock(sr,cross,true,id),"violin capture start");int pos=0;
 for(int i=0;i<int(sr*.02)*LearnWindows;++i){const double x=gain*violin(i/sr);const auto split=tree.tick(x,filters,4);AnalysisSample a;a.mainPeak=a.fullSidePeak=std::abs(x);for(int b=0;b<4;++b){a.mainPower[b]=a.sidePower[b]=split[b]*split[b];a.sidePeak[b]=std::abs(split[b]);}a.narrowMeasured=true;a.narrowPeak=probe->tick(x,-x,cross,4);learner->push(a);frame.l[pos]=float(x);frame.r[pos]=float(-x);if(++pos==FFTSize){pos=0;const auto spec=fft->analyze(frame);c->spectrum.add(spec,spec,sr);}}
 check(learner->take(c->d),"violin capture complete");return c;
}
static Guess learned(const Capture& c,Strength strength){
#ifdef RD_R068_REFERENCE
 const auto calibration=strength;
#else
 const auto calibration=internalCalibrationStrength(strength);
#endif
 auto g=recommendDetectorAwareInternal(c.d,4,calibration,&c.spectrum,cross);
 check(g.status==GuessStatus::Ready,"occupied signal learned");guideInternal(g,Instrument::Strings,calibration);strengthenInternal(g,strength);return g;
}
static Settings settings(const Guess& g,Strength strength,double liftFactor=1.){
 Settings s;s.count=4;s.cross=cross;int linked=0;
 for(int b=0;b<4;++b){const auto& q=g.bands[b];auto& v=s.band[b];if(!q.selected)continue;v.source=q.source;v.spectral=q.source==InternalBand&&!q.wide;v.threshold=q.threshold;v.ratio=q.ratio;v.range=q.range;v.attack=q.attack;v.release=q.release;v.knee=q.knee;v.mix=q.mix;v.glue=q.glue;v.autoMakeup=q.autoMakeup;v.warmth=q.warmth;v.detail=detailRecommendation(q,strength)*liftFactor;linked+=q.glue>0.;}
 s.glueLink=linked>=2?.5:0.;return s;
}
static double review(const Guess& g,Strength strength,double gain){
 ReviewCapture c;c.rate=48000.;c.samples.reserve(96000);for(int i=0;i<96000;++i){const float x=float(gain*violin(i/c.rate));c.samples.push_back({x,-x,0,0});}
 auto candidate=settings(g,strength),reference=candidate;for(auto& b:reference.band){b.ratio=1.;b.range=0.;b.glue=b.autoMakeup=b.warmth=b.detail=0.;}
 Guess softer=g,extras;softenRecommendation(softer,extras,4);OutputReview result(std::move(c),reference,candidate,settings(softer,strength,.65),false,strength);while(!result.advance(4096,100.)){}
 check(result.usable()&&result.acceptable(),"actual output review accepts candidate");return result.chosen().rmsDb()-result.reference().rmsDb();
}
int main(){try{
 std::cout<<std::fixed<<std::setprecision(3);double priorThreshold=0.;
 for(double gain:{1.,amp(-12.),amp(-24.)}){
  auto capture=violinCapture(gain);auto a=learned(*capture,Strength::Heavy),h=learned(*capture,Strength::HeavyPlus);
  int b=0;for(int k=1;k<4;++k)if(h.bands[k].overlap>h.bands[b].overlap)b=k;
  const auto& q=h.bands[b];check(q.selected&&a.bands[b].selected,"dominant band measured");
  const double lossA=review(a,Strength::Heavy,gain),lossH=review(h,Strength::HeavyPlus,gain);
  std::cout<<"Input "<<db(gain)<<" dB: Aggressive RMS "<<lossA<<" / Heavy "<<lossH<<"; dominant band "<<b+1<<" threshold "<<q.threshold<<", ratio "<<q.ratio<<", peak "<<q.peak<<", body spread "<<q.character.spread<<"\n";
#ifndef RD_R068_REFERENCE
  check(lossH<lossA-4.,"Heavy is audibly stronger after output review");
  check(q.wide&&q.ratio>=12.&&q.mix>=.99,"Heavy broadly compresses dominant band");
  check(-curve(q.peak-std::clamp(q.character.spread,0.,18.),q.threshold,q.ratio,q.knee,q.range)>=20.,"body-level gain reduction, not only peak reduction");
  if(gain<1.)check(std::abs(q.threshold-priorThreshold+12.)<2.,"threshold follows quieter copies of same audio");
#endif
  priorThreshold=q.threshold;
 }
 Guess g;g.status=GuessStatus::Ready;auto& b=g.bands[0];b.selected=true;b.source=ExternalBand;b.range=10.;b.ratio=4.;b.threshold=-36.;const auto before=b;strengthenInternal(g,Strength::HeavyPlus);check(same(before,b),"external policy unchanged by internal strength refinement");
 std::cout<<"PASS R069 level-relative violin and output review\n";
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}
