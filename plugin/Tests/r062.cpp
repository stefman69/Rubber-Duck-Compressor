#include "../DSP/OutputReview.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
static void check(bool x,const char* why){if(!x)throw std::runtime_error(why);}
struct Result{double dbOut=0.;double tone=0.;};
static Result render(double rate,double hp,double lp,double trigger,bool external,bool spectral=false,bool focus=false,bool neutral=false){
 auto e=std::make_unique<Engine>();e->reset(rate);Settings s;s.count=1;s.detectorHP=hp;s.detectorLP=lp;auto& b=s.band[0];b.source=external?ExternalFull:InternalFull;b.spectral=spectral;b.threshold=-27;b.ratio=neutral?1.:8.;b.attack=2;b.release=80;b.range=12;b.knee=0;b.rms=true;b.focus=focus;b.manualFocus=focus;b.focusHz=580;b.focusQ=2;b.focusDepth=24;b.focusThreshold=-48;b.focusRatio=8;e->set(s);double out=0,in=0,tone=0;int n=0;
 for(int i=0;i<int(rate*1.3);++i){double t=i/rate,sc=.5*std::sin(2*pi*trigger*t),x=external?.2*std::sin(2*pi*580*t):sc;auto y=e->tick(x,-x,sc,-sc,external);check(std::isfinite(y[0])&&std::abs(y[0]+y[1])<1e-10,"finite stereo");if(neutral&&!focus)check(y[0]==x,"detector cannot filter audible audio");if(t>.9){out+=y[0]*y[0];in+=x*x;tone+=y[0]*std::sin(2*pi*580*t);++n;}}
 return {10*std::log10(out/in),tone/n};
}
int main(){try{
 for(double rate:{44100.,48000.,96000.,192000.}){
  const auto low=render(rate,0,0,50,true),lowHP=render(rate,250,0,50,true),highHP=render(rate,250,0,1600,true);
  const auto high=render(rate,0,0,8000,true),highLP=render(rate,0,1000,8000,true),lowLP=render(rate,0,1000,80,true);
  check(low.dbOut<-11.9&&lowHP.dbOut>-.05&&highHP.dbOut<-11.8,"external HP selectivity");check(high.dbOut<-11.9&&highLP.dbOut>-.05&&lowLP.dbOut<-11.8,"external LP selectivity");
  check(render(rate,250,0,50,false).dbOut>-.05&&render(rate,0,0,50,false).dbOut<-11.9,"internal detector only");render(rate,250,1000,580,false,false,false,true);render(rate,250,1000,580,true,false,false,true);
  auto a=render(rate,0,0,580,true,true),b=render(rate,500,1000,580,true,true);check(a.dbOut==b.dbOut&&a.tone==b.tone,"spectral unchanged");
  a=render(rate,0,0,50,true,false,true,true);b=render(rate,500,1000,50,true,false,true,true);check(a.dbOut==b.dbOut&&a.tone==b.tone&&a.dbOut<-23.9,"manual focus unchanged");
  // Live filter enable, cutoff change and bypass; no discontinuous coefficient step.
  auto e=std::make_unique<Engine>();e->reset(rate);Settings s;s.count=1;s.band[0].source=ExternalFull;s.band[0].rms=true;s.band[0].threshold=-27;s.band[0].ratio=8.;s.band[0].range=12;e->set(s);double prev=0,maxDelta=0;
  for(int i=0;i<int(rate*2);++i){if(i==int(rate*.5)){s.detectorHP=250;e->set(s);}if(i==int(rate)){s.detectorHP=500;e->set(s);}if(i==int(rate*1.5)){s.detectorHP=0;e->set(s);}const double t=i/rate;auto y=e->tick(.1,.1,.5*std::sin(2*pi*50*t),0,true);if(i>rate*.4)maxDelta=std::max(maxDelta,std::abs(y[0]-prev));prev=y[0];}check(maxDelta<.001,"smooth detector automation");
  std::cout<<rate<<" HP 50 Hz "<<low.dbOut<<" -> "<<lowHP.dbOut<<" dB; LP 8 kHz "<<high.dbOut<<" -> "<<highLP.dbOut<<" dB; live delta "<<maxDelta<<'\n';
 }
 check(recommendedDetectorHP(true,Instrument::MixBus,Instrument::Auto)==40.&&recommendedDetectorHP(false,Instrument::Bass,Instrument::Kick)==0.&&recommendedDetectorHP(false,Instrument::Piano,Instrument::Cymbals)==150.&&recommendedDetectorHP(true,Instrument::Auto,Instrument::Auto)==0.,"guided filtering policy");
 std::cout<<"PASS R062 detector EQ selectivity, transparency, manual/spectral isolation and automation\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
