#include "../DSP/Learn.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
void check(bool v,const char* m){if(!v)throw std::runtime_error(m);}
struct Result{std::array<double,3> amp{};double glue=0.,gr=0.;};
Result steady(double rate,Settings s,bool aux=false){
  auto e=std::make_unique<Engine>();e->reset(rate);e->set(s);Result r;std::array<double,3> sn{},cs{};const double hz[]={250,580,900};const double a[]={.02,.45,.02};const int n=int(rate*2);
  for(int i=0;i<n;++i){const double t=i/rate;double x=0.;for(int j=0;j<3;++j)x+=a[j]*std::sin(2*pi*hz[j]*t);auto y=e->tick(x,x,.5*std::sin(2*pi*250*t),0.,aux);check(std::isfinite(y[0])&&std::abs(y[0]-y[1])<1e-12,"finite linked stereo");if(i<n/2)continue;for(int j=0;j<3;++j){sn[j]+=y[0]*std::sin(2*pi*hz[j]*t);cs[j]+=y[0]*std::cos(2*pi*hz[j]*t);}r.glue=std::max(r.glue,-e->glueGains()[0]);r.gr=std::max(r.gr,-e->effectiveReduction(0));}
  for(int j=0;j<3;++j)r.amp[j]=std::hypot(sn[j],cs[j])*2/(n-n/2);return r;
}
double cut(const Result& a,const Result& b,int i){return -db(a.amp[i]/b.amp[i]);}
int main(){try{for(double rate:{44100.,48000.,96000.,192000.}){
  Settings s;s.count=1;auto& b=s.band[0];b.source=InternalBand;b.spectral=true;b.threshold=-18;b.ratio=2.4;b.range=4;b.knee=8;b.attack=26;b.release=100;
  auto neutral=s;neutral.band[0].ratio=1;auto ref=steady(rate,neutral);auto peaks=steady(rate,s);b.glue=1.;auto hybrid=steady(rate,s);
  std::cout<<rate<<" peaks 250/580/900 "<<cut(peaks,ref,0)<<" / "<<cut(peaks,ref,1)<<" / "<<cut(peaks,ref,2)<<" dB; glue "<<hybrid.glue<<"; hybrid "<<cut(hybrid,ref,0)<<" / "<<cut(hybrid,ref,1)<<" / "<<cut(hybrid,ref,2)<<" dB\n";
  check(hybrid.glue>.5&&hybrid.glue<=1.0001,"subtle band glue");check(cut(hybrid,ref,0)>.4&&cut(hybrid,ref,0)<1.2&&cut(hybrid,ref,2)<1.2,"valleys gently controlled");check(cut(hybrid,ref,1)>1.5&&cut(hybrid,ref,1)<=4.1&&cut(hybrid,ref,1)<cut(peaks,ref,1)+.5,"glue shares rather than doubles reduction budget");check(hybrid.gr<=4.01,"meter within combined budget");
  auto ignore=steady(rate,s,true);for(int j=0;j<3;++j)check(std::abs(cut(ignore,hybrid,j))<.001,"internal ignores external audio");
  for(int gate=2;gate<5;++gate){auto off=s;switch(gate){case 0:off.band[0].ratio=1;break;case 1:off.band[0].range=0;break;case 2:off.band[0].bypass=true;break;case 3:off.band[0].mix=0;break;case 4:off.masterMix=0;break;}auto v=steady(rate,off);for(int j=0;j<3;++j)check(std::abs(cut(v,ref,j))<.01,"glue respects bypass/mix");}
  auto ext=s;ext.band[0].source=ExternalBand;auto on=steady(rate,ext,true);ext.band[0].glue=0;auto off=steady(rate,ext,true);for(int j=0;j<3;++j)check(cut(on,off,j)>.5&&cut(on,off,j)<1.1,"external main glue works independently");
  auto full=s;full.band[0].source=InternalFull;auto f1=steady(rate,full);full.band[0].glue=0;auto f2=steady(rate,full);for(int j=0;j<3;++j)check(cut(f1,f2,j)>.5&&cut(f1,f2,j)<1.1,"full-range glue active");
  for(bool spectral:{false,true}){auto q=neutral;q.band[0].spectral=spectral;q.band[0].glue=3.;auto v=steady(rate,q);check(cut(v,ref,1)>1.&&cut(v,ref,1)<=4.05,"gentle bus glue is active and bounded at unity ratio");}
  {auto high=s;high.band[0].threshold=0.;high.band[0].glue=3.;auto on=steady(rate,high);high.band[0].glue=0.;auto off=steady(rate,high);check(cut(on,off,1)>1.5,"manual maximum glue works with peak threshold raised");}
  auto focus=s;auto& f=focus.band[0];f.focus=true;f.focusHz=580;f.focusQ=8;f.focusDepth=12;f.focusThreshold=-90;f.focusRatio=8;auto withFocus=steady(rate,focus);check(cut(withFocus,hybrid,1)>11.8&&cut(withFocus,hybrid,1)<12.2,"manual focus stacks independently");
  // A small range keeps the broadband reserve subordinate.
  auto limited=s;limited.band[0].range=.8;limited.band[0].glue=3;auto cap=steady(rate,limited);check(cap.glue<=.4001&&cut(cap,ref,1)<=.85,"small range shares budget");
  // Repeated hits: transient and recovery, no accidental continuous squeeze.
  auto e=std::make_unique<Engine>();e->reset(rate);e->set(s);double firstIn=0,firstOut=0,tailIn=0,tailOut=0;
  for(int i=0;i<int(rate*2);++i){double t=i/rate,p=std::fmod(t,.25);double x=(.04+.7*std::exp(-p/.025))*std::sin(2*pi*580*t);auto y=e->tick(x,x,0,0,false);if(t>1){if(p<.008){firstIn+=x*x;firstOut+=y[0]*y[0];}if(p>.20){tailIn+=x*x;tailOut+=y[0]*y[0];}}}
  double first=-10*std::log10(firstOut/firstIn),tail=-10*std::log10(tailOut/tailIn);std::cout<<"  rhythmic first/tail "<<first<<" / "<<tail<<" dB\n";check(first<.8&&tail<.8,"glue preserves rhythmic transient and recovery");
 }
 // Run real captured rhythmic audio through the new automatic policy AND glue.
 {constexpr double rate=48000.;auto analyzer=std::make_unique<Engine>();auto learner=std::make_unique<Learner>();auto data=std::make_unique<LearnData>();Settings capture;capture.count=1;analyzer->reset(rate);analyzer->set(capture);auto token=learner->start(true);check(learner->beginBlock(rate,capture.cross,true,token),"auto capture starts");AnalysisSample analysis;
  auto signal=[](double t){double phase=std::fmod(t,.5);return (.08+.65*std::exp(-phase/.045))*std::sin(2*pi*580*t);};
  for(int i=0;i<int(rate*8);++i){double x=signal(i/rate);analyzer->tick(x,x,x,x,true,&analysis);learner->push(analysis);}check(learner->take(*data),"auto capture complete");double prior=0.;
  for(auto strength:{Strength::Light,Strength::Moderate,Strength::Aggressive,Strength::Heavy}){auto guess=recommendInternal(*data,1,strength);auto q=guess.bands[0];check(guess.status==GuessStatus::Ready&&q.glue>0.&&q.glue<=2.&&q.glue<=q.range*.5,"learned glue budget");Settings s;s.count=1;auto& b=s.band[0];b.source=q.source;b.spectral=true;b.threshold=q.threshold;b.ratio=q.ratio;b.attack=q.attack;b.release=q.release;b.knee=q.knee;b.range=q.range;b.glue=q.glue;auto e=std::make_unique<Engine>();e->reset(rate);e->set(s);double in=0.,out=0.,peak=0.,glue=0.,earlyIn=0.,earlyOut=0.,tailIn=0.,tailOut=0.;for(int i=0;i<int(rate*3);++i){double t=i/rate,x=signal(t),y=e->tick(x,x,0,0,false)[0];if(t<1)continue;in+=x*x;out+=y*y;peak=std::max(peak,-e->effectiveReduction(0));glue=std::max(glue,-e->glueGains()[0]);double phase=std::fmod(t,.5);if(phase<.008){earlyIn+=x*x;earlyOut+=y*y;}if(phase>.45){tailIn+=x*x;tailOut+=y*y;}}double energy=-10*std::log10(out/in),early=-10*std::log10(earlyOut/earlyIn),tail=-10*std::log10(tailOut/tailIn);std::cout<<"auto mode "<<int(strength)<<" energy "<<energy<<" peak "<<peak<<" glue "<<glue<<" initial/tail "<<early<<" / "<<tail<<" dB\n";check(peak<=q.range+.02&&glue<=q.glue+.001&&early<1.5&&tail<.7&&energy>prior+.02,"automatic hybrid remains musical and ordered");prior=energy;}}
 std::cout<<"PASS R032 shared glue budget, true output, bypass, sidechain, focus and recovery\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
