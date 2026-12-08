#include "SignalFixtures.h"
#include <iomanip>
#include <cstring>

static bool sameAll(const Guess& a,const Guess& b){
  if(a.status!=b.status||a.activeWindows!=b.activeWindows||a.transient!=b.transient||a.peakHz!=b.peakHz||a.peakCount!=b.peakCount)return false;
  for(int i=0;i<4;++i){const auto& x=a.bands[i];const auto& y=b.bands[i];if(!same(x,y)||x.wide!=y.wide||x.overlap!=y.overlap||x.peak!=y.peak||x.detectorPeak!=y.detectorPeak||x.detectorCorrection!=y.detectorCorrection||x.detectorCalibrated!=y.detectorCalibrated||x.focus.hz!=y.focus.hz||x.focus.q!=y.focus.q||x.focus.depth!=y.focus.depth||x.focus.width!=y.focus.width||x.focus.threshold!=y.focus.threshold)return false;}
  return true;
}
static void valid(const GuessBand& q){
  if(!q.selected)return;
  check(std::isfinite(q.threshold)&&q.threshold>=minThreshold&&q.threshold<=0.,"threshold bounds");
  check(q.ratio>=1&&q.ratio<=20&&q.attack>=.1&&q.attack<=200&&q.release>=5&&q.release<=1000&&q.knee>=0&&q.knee<=24&&q.range>=0&&q.range<=maxRange,"dynamics bounds");
  check(q.glue>=0&&q.glue<=3&&q.warmth>=0&&q.warmth<=1&&q.autoMakeup>=0&&q.autoMakeup<=1&&q.mix>=0&&q.mix<=1,"effect bounds");
}
struct PairCapture {LearnData d;PeakProfile spectrum;};
// Real time-domain capture, with measured spectral content, not hand-filled
// recommendations. Harmonic fixtures are not actual instrument recordings.
static double mainSignal(double t,bool high=false){return .20*std::sin(2*pi*(high?3100:72)*t)+.06*std::sin(2*pi*(high?6200:144)*t)+.07*std::sin(2*pi*520*t);}
static double trigger(double t,bool high=false,bool displaced=false){return .32*std::exp(-std::fmod(t,.5)/.042)*std::sin(2*pi*(displaced?1250:high?3100:72)*t);}
static std::unique_ptr<PairCapture> capturePair(double sr,int count,const std::array<double,3>& x,const FocusPlan& plan={},bool high=false,bool displaced=false){
  auto c=std::make_unique<PairCapture>();auto e=std::make_unique<Engine>();auto l=std::make_unique<Learner>();auto f=std::make_unique<Spectrum>();auto frame=std::make_unique<SpectrumFrame>();frame->rate=sr;Settings s;s.count=count;s.cross=x;
  for(int b=0;b<count;++b){s.band[b].source=ExternalBand;if(plan[b].hz>0){s.band[b].focus=true;s.band[b].focusHz=plan[b].hz;s.band[b].focusQ=plan[b].q;}}
  e->reset(sr);e->set(s);const auto tok=l->start(x,plan);int pos=0;
  for(int i=0;i<int(sr*8.05);++i){const double t=i/sr,m=mainSignal(t,high),sc=trigger(t,high,displaced);if(i%64==0)l->beginBlock(sr,x,true,tok);AnalysisSample a;e->tick(m,-m,sc,-sc,true,&a);l->push(a);frame->l[pos]=float(m);frame->r[pos]=float(-m);frame->sl[pos]=float(sc);frame->sr[pos]=float(-sc);if(++pos==FFTSize){pos=0;c->spectrum.add(f->analyze(*frame),f->analyze(*frame,true),sr);}}
  check(l->take(c->d),"external capture complete");return c;
}
static Settings settingsOf(const Guess& g,const Guess& extras,const std::array<double,3>& x,int count){
  Settings s;s.count=count;s.cross=x;
  for(int b=0;b<count;++b){auto& v=s.band[b];const auto& q=g.bands[b];const auto& extra=extras.bands[b];if(extra.selected){v.glue=extra.glue;v.autoMakeup=extra.autoMakeup;v.warmth=extra.warmth;}if(!q.selected)continue;
    v.source=q.source;v.spectral=!q.wide;v.threshold=q.threshold;v.ratio=q.ratio;v.attack=q.attack;v.release=q.release;v.knee=q.knee;v.range=q.range;v.mix=q.mix;if(q.focus.hz>0){v.focus=true;v.focusHz=q.focus.hz;v.focusQ=q.focus.q;v.focusDepth=q.focus.depth;v.focusWidth=q.focus.width;v.focusThreshold=q.focus.threshold<=0.?q.focus.threshold:q.threshold;v.focusRatio=q.ratio;}
  }return s;
}
static void render(const Settings& s,bool high){auto e=std::make_unique<Engine>();e->reset(48000);e->set(s);double in=0,out=0,peak=0;Quad gr{},focus{};
  for(int i=0;i<48000*4;++i){double t=i/48000.,m=mainSignal(t,high),sc=trigger(t,high);auto y=e->tick(m,-m,sc,-sc,true);check(std::isfinite(y[0])&&std::abs(y[0]+y[1])<1e-9,"finite linked stereo");if(t<2)continue;in+=m*m;out+=y[0]*y[0];peak=std::max(peak,std::abs(y[0]));for(int b=0;b<s.count;++b){gr[b]=std::max(gr[b],-e->effectiveReduction(b));focus[b]=std::max(focus[b],-e->focusReduction(b));}}
  check(out>1e-10&&peak<1.&&10*std::log10(out/in)>-25.,"guided output retains headroom and useful signal");check(*std::max_element(gr.begin(),gr.end())>1.&&*std::max_element(focus.begin(),focus.end())>.5,"guided spectral and focus produce measured reduction");std::cout<<"Output RMS change "<<10*std::log10(out/in)<<" dB; peak spectral/band GR "<<*std::max_element(gr.begin(),gr.end())<<" dB; peak focus GR "<<*std::max_element(focus.begin(),focus.end())<<" dB\n";
}
int main(){try{
  int matrix=0;auto c=capture(1,48000,4,1.,true);
  for(int k=0;k<4;++k){auto strength=Strength(k);auto base=recommendDetectorAwareInternal(c->d,4,strength,&c->spectrum,cross);auto copy=base;guideInternal(copy,Instrument::Auto,strength);check(sameAll(base,copy),"Auto internal exactly unchanged");
    for(int m=0;m<instrumentCount;++m){auto g=base;guideInternal(g,instrument(m),strength);for(int b=0;b<4;++b){valid(g.bands[b]);check(g.bands[b].selected==base.bands[b].selected&&g.bands[b].source==base.bands[b].source&&g.bands[b].wide==base.bands[b].wide&&g.bands[b].range==base.bands[b].range,"internal role retains measured selection and calibrated method");}++matrix;}}
  auto moderate=recommendDetectorAwareInternal(c->d,4,Strength::Moderate,&c->spectrum,cross);auto bass=moderate,hat=moderate;guideInternal(bass,Instrument::Bass,Strength::Moderate);guideInternal(hat,Instrument::Cymbals,Strength::Moderate);check(bass.bands[0].release>hat.bands[0].release&&bass.bands[0].ratio>hat.bands[0].ratio,"different roles lead to different recommendations");
  for(bool high:{false,true}){const int count=4;auto cap=capturePair(48000,count,cross,{},high);auto base=recommend(cap->d,&cap->spectrum,cross,count);check(base.status==GuessStatus::Ready,"measured external overlap");
    for(int k=0;k<4;++k){auto strength=Strength(k);auto original=base;adjustStrength(original,strength);for(int m=0;m<instrumentCount;++m)for(int a=0;a<instrumentCount;++a){auto g=original;guideExternal(g,instrument(m),instrument(a),strength,&cap->spectrum,cross,count);if(m==0&&a==0)check(sameAll(g,original),"Auto external exactly unchanged");for(int b=0;b<4;++b){valid(g.bands[b]);check(g.bands[b].selected==original.bands[b].selected&&g.bands[b].source==original.bands[b].source&&g.bands[b].peak==original.bands[b].peak&&g.bands[b].range==original.bands[b].range,"roles cannot manufacture overlap or change measured reference");}++matrix;}}
    auto main=high?Instrument::Piano:Instrument::Bass;auto side=high?Instrument::Cymbals:Instrument::Kick;auto g=base;adjustStrength(g,Strength::Moderate);guideExternal(g,main,side,Strength::Moderate,&cap->spectrum,cross,count);auto x=proposeCross(cap->spectrum,g,cross,count);auto plan=planFocus(cap->spectrum,g,x,count);adjustFocusStrength(plan,Strength::Moderate);auto old=plan;guideFocusPlan(plan,main,side);int focusCount=0;for(int b=0;b<count;++b){check(plan[b].hz==old[b].hz&&plan[b].q==old[b].q&&plan[b].width==old[b].width,"instrument priors don't relocate measured focus");if(plan[b].hz>0){++focusCount;check(plan[b].depth<old[b].depth,"shared guided budget");}}check(focusCount>0,"measured focus found");auto pass2=capturePair(48000,count,x,plan,high);g=recommend(pass2->d,&cap->spectrum,x,count);adjustStrength(g,Strength::Moderate);guideExternal(g,main,side,Strength::Moderate,&cap->spectrum,x,count);auto before=g;calibrateFocus(g,pass2->d,plan,count,true);int calibrated=0;for(int b=0;b<count;++b){check(g.bands[b].threshold==before.bands[b].threshold,"focus calibration never changes band threshold in guided mode");if(g.bands[b].focus.hz>0){++calibrated;check(g.bands[b].focus.threshold<=0.,"independent focus threshold");}}check(calibrated>0,"guided focus calibrated");auto extras=recommendMainExtras(pass2->d,count,Strength::Moderate,&cap->spectrum,x);coordinateGuidedExternal(g,extras,main,side,Strength::Moderate,count);coordinateExternalBudget(g,extras,count);recommendExternalMix(g,extras,main,side,Strength::Moderate,count);bool parallel=false;for(int b=0;b<count;++b)if(g.bands[b].selected){if(!high)check(g.bands[b].mix>=.80,"bass/kick recommendation retains substantial wet signal");parallel|=g.bands[b].mix<1.;}if(high)check(parallel,"piano/cymbals recommendation uses parallel blend");for(int b=0;b<count;++b)if(g.bands[b].selected&&extras.bands[b].selected)check(extras.bands[b].autoMakeup<=.30&&extras.bands[b].glue<=2.,"do not cancel ducking via automatic recovery or extra glue");std::cout<<instrumentName(main)<<" <- "<<instrumentName(side)<<": ";render(settingsOf(g,extras,x,count),high);
  }
  auto none=std::make_unique<LearnData>();for(int i=0;i<instrumentCount;++i){auto g=recommend(*none);guideExternal(g,instrument(i),Instrument::Kick,Strength::Heavy,nullptr,cross,4);check(g.status==GuessStatus::NoSignal,"hint cannot create signal");}auto displaced=capturePair(48000,4,cross,{},false,true);auto d=recommend(displaced->d,&displaced->spectrum,cross,4);check(d.status==GuessStatus::NoOverlap,"real non-overlap captured");guideExternal(d,Instrument::Bass,Instrument::Kick,Strength::Heavy,&displaced->spectrum,cross,4);check(d.status==GuessStatus::NoOverlap,"hint cannot create overlap");
  check(instrumentPair(Instrument::Bass,Instrument::Kick).attack!=instrumentPair(Instrument::Kick,Instrument::Bass).attack,"direction of pair matters");std::cout<<"PASS "<<matrix<<" role/strength combinations, Auto equivalence, directional pairs, real spectrum and output validation\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
