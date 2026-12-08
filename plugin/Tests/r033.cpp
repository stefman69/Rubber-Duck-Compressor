#include "../DSP/Learn.h"
#include <iostream>
#include <stdexcept>
#include <memory>
using namespace mb4;
void check(bool v,const char* m){if(!v)throw std::runtime_error(m);}
struct Result {double energy=0.,first=0.,tail=0.,makeup=0.,peakGR=0.;};
Result render(double rate,Settings s,bool pulse=false,bool aux=false){
 auto e=std::make_unique<Engine>();e->reset(rate);e->set(s);double in=0.,out=0.,ei=0.,eo=0.,ti=0.,to=0.;Result res;
 for(int i=0;i<int(rate*6);++i){double t=i/rate,ph=std::fmod(t,.5);double x=(pulse?(.08+.65*std::exp(-ph/.045)):.45)*std::sin(2*pi*580*t)+.012*std::sin(2*pi*900*t);auto y=e->tick(x,x,.5*std::sin(2*pi*580*t),.5*std::sin(2*pi*580*t),aux);check(std::isfinite(y[0])&&std::abs(y[0]-y[1])<1e-12,"finite stereo");if(t<4.)continue;in+=x*x;out+=y[0]*y[0];if(ph<.008){ei+=x*x;eo+=y[0]*y[0];}if(ph>.45){ti+=x*x;to+=y[0]*y[0];}res.peakGR=std::max(res.peakGR,-e->effectiveReduction(0));}
 res.energy=10*std::log10(out/in);res.first=10*std::log10(eo/ei);res.tail=10*std::log10(to/ti);res.makeup=e->makeupGains()[0];return res;
}
int main(){try{
 for(double rate:{44100.,48000.,96000.,192000.}){
  AutoMakeupState m;m.prepare(rate);double g=1.;for(int i=0;i<int(rate*5);++i){double x=.2*std::sin(2*pi*580*i/rate);g=m.tick(x,x,x*amp(-4.),x*amp(-4.),0.,.75,true);}check(std::abs(db(g)-3.)<.01,"75 percent energy loss restores 3 dB");
  for(int i=0;i<int(rate*2);++i)g=m.tick(0,0,0,0,0,.75,true);check(std::abs(db(g)-3.)<.01,"silence retains stable estimate");
  for(int i=0;i<int(rate);++i)g=m.tick(0,0,0,0,0,.75,false);check(g==1.,"disable ramps to exact unity");
  // The full knob travel remains useful even when loss exceeds the cap.
  for(double cap:{3.,6.})for(double amount:{.25,.5,1.}){AutoMakeupState capped;capped.prepare(rate);double g=1.;for(int i=0;i<int(rate*7);++i){const double x=.2*std::sin(2*pi*580*i/rate);g=capped.tick(x,x,x*amp(-12.),x*amp(-12.),0.,amount,true,cap);}check(std::abs(db(g)-cap*amount)<.005,"capped recovery scales across the entire knob range");}
  Settings s;s.count=1;auto& b=s.band[0];b.source=InternalFull;b.threshold=-20;b.ratio=3;b.range=4;b.knee=0;b.rms=true;b.attack=15;b.release=100;
  auto base=render(rate,s);b.autoMakeup=.75;auto match=render(rate,s);check(base.energy<-3.5&&match.energy>base.energy+2.8&&match.energy<-.8&&match.makeup<=3.001,"real full range partial compensation");
  check(std::abs(match.peakGR-base.peakGR)<1e-10,"GR meter independent of makeup");
  std::cout<<rate<<" Hz full range loss "<<base.energy<<" dB -> "<<match.energy<<" dB, makeup "<<match.makeup<<" dB\n";
 }
 constexpr double rate=48000.;Settings s;s.count=1;auto& b=s.band[0];b.source=InternalBand;b.spectral=true;b.threshold=-18;b.ratio=2.4;b.range=4;b.knee=8;b.attack=26;b.release=100;b.glue=1.;
 auto base=render(rate,s,true);b.autoMakeup=.75;auto match=render(rate,s,true);std::cout<<"hybrid rhythm energy "<<base.energy<<" -> "<<match.energy<<" dB; makeup "<<match.makeup<<"; first "<<match.first<<" tail "<<match.tail<<"; peak GR "<<match.peakGR<<"\n";
 check(base.energy<-.3&&match.energy>base.energy+.2&&match.energy<.3&&match.makeup<2.,"rhythmic hybrid compensation");check(std::abs(match.peakGR-base.peakGR)<1e-10,"spectral gain reduction unaffected");
 auto exact=s;exact.band[0].autoMakeup=1.;auto full=render(rate,exact,true);std::cout<<"100 percent energy match "<<full.energy<<" dB\n";check(std::abs(full.energy)<.35,"near energy match within cap");
 auto trim=s;trim.band[0].makeup=2.;auto withTrim=render(rate,trim,true);check(std::abs(withTrim.makeup-match.makeup)<.01&&std::abs(withTrim.energy-match.energy-2.)<.01,"manual makeup retained and excluded from estimate");
 auto focus=s;focus.band[0].focus=true;focus.band[0].focusHz=580;focus.band[0].focusQ=8;focus.band[0].focusDepth=12;focus.band[0].focusThreshold=-90;focus.band[0].focusRatio=8;auto duck=render(rate,focus,true);std::cout<<"manual focus energy "<<duck.energy<<" makeup "<<duck.makeup<<" baseline "<<match.makeup<<"\n";focus.band[0].autoMakeup=0.;auto duckWithout=render(rate,focus,true);check(std::abs(duck.makeup-match.makeup)<.01&&duck.energy<match.energy-8.&&std::abs((duck.energy-match.energy)-(duckWithout.energy-base.energy))<.1,"manual focus attenuation unchanged by matching");
 for(int gate=0;gate<5;++gate){auto q=s;switch(gate){case 0:q.band[0].ratio=1;q.band[0].glue=0;break;case 1:q.band[0].range=0;q.band[0].glue=0;break;case 2:q.band[0].bypass=true;break;case 3:q.band[0].mix=0;break;case 4:q.masterMix=0;break;case 5:q.band[0].source=ExternalBand;break;case 6:q.band[0].source=ExternalFull;break;}auto on=render(rate,q,false,true);q.band[0].autoMakeup=0;auto off=render(rate,q,false,true);check(on.makeup==0.&&on.energy==off.energy,"neutral and dry gates unchanged");}
 for(auto source:{ExternalBand,ExternalFull}){auto q=s;q.band[0].source=source;q.band[0].spectral=false;auto on=render(rate,q,false,true);q.band[0].autoMakeup=0;auto off=render(rate,q,false,true);check(on.makeup>.5&&on.makeup<=6.001&&on.energy>off.energy+.5,"explicit recovery works for external modes with 6 dB cap");}
 auto below=s;below.band[0].threshold=0;below.band[0].knee=0;below.band[0].glue=0.;auto quiet=render(rate,below);check(std::abs(quiet.energy)<.01&&quiet.makeup<.01,"no boost when no compression");
 auto e=std::make_unique<Engine>();e->reset(rate);e->set(s);for(int i=0;i<int(rate*4);++i){double x=.45*std::sin(2*pi*580*i/rate);e->tick(x,x,0,0,false);}check(e->makeupGains()[0]>.5,"makeup active before switch");s.band[0].source=ExternalBand;e->set(s);e->tick(.1,.1,.5,.5,true);check(e->makeupGains()[0]==0.,"external switch clears automatic makeup");
 std::cout<<"PASS R033 real ordinary energy compensation, manual trims/focus, no boost at unity, independent sidechain and silence gates\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
