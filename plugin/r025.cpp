#include "../DSP/Engine.h"
#include <iostream>
#include <stdexcept>
using namespace mb4;
void check(bool x,const char* msg){if(!x)throw std::runtime_error(msg);}
struct Measurement{double center,away,band,focus;};
Measurement measure(double rate,int count,bool enable,double threshold,double ratio,double range,double ft=defaultFocusThreshold,double fr=defaultFocusRatio,bool connected=true,double mix=1,bool bypass=false,double width=0,bool flat=false){
  Engine e;e.reset(rate);Settings s;s.count=count;s.masterMix=mix;auto& b=s.band[0];b.source=ExternalFull;b.threshold=threshold;b.ratio=ratio;b.range=range;b.focus=enable;b.focusHz=83;b.focusQ=4;b.focusDepth=24;b.focusThreshold=ft;b.focusRatio=fr;b.focusWidth=width;b.focusFlat=flat;b.attack=1;b.release=80;b.knee=0;b.rms=true;b.bypass=bypass;e.set(s);
  double si=0,co=0,ai=0,ac=0;const int n=int(rate*2);for(int i=0;i<n;++i){const double t=i/rate,p=2*pi*83*t,q=2*pi*2500*t;const double x=.2*std::sin(p)+.2*std::sin(q),trigger=.7*std::sin(p);auto y=e.tick(x,x,trigger,trigger,connected);check(std::isfinite(y[0]),"finite output");if(i>=n/2){si+=y[0]*std::sin(p);co+=y[0]*std::cos(p);ai+=y[0]*std::sin(q);ac+=y[0]*std::cos(q);}}
  return {std::hypot(si,co)*2/(n-n/2),std::hypot(ai,ac)*2/(n-n/2),e.effectiveReduction(0),e.focusReduction(0)};
}
int main(){try{for(double rate:{44100.,48000.,96000.,192000.}){for(int n=1;n<=4;++n){const auto ref=measure(rate,n,false,0,8,24);const auto raised=measure(rate,n,true,0,8,24);const auto unity=measure(rate,n,true,-60,1,24);const auto zero=measure(rate,n,true,-60,8,0);for(auto m:{raised,unity,zero}){check(std::abs(m.band)<1e-8,"ordinary compressor is inactive");check(db(m.center/ref.center)<-23.8&&db(m.center/ref.center)>-24.2,"independent focus attenuates actual center audio");check(std::abs(db(m.away/ref.away))<.01,"remote tone preserved");check(std::abs(m.focus+24)<.01,"focus telemetry reports independent reduction");}check(std::abs(raised.center-unity.center)<1e-9&&std::abs(raised.center-zero.center)<1e-9,"all three methods of disabling base compression yield identical focus audio");
  auto ft=measure(rate,n,true,0,8,24,0,8);auto fr=measure(rate,n,true,0,8,24,-48,1);for(auto m:{ft,fr})check(std::abs(db(m.center/ref.center))<.01&&std::abs(m.focus)<1e-8,"independent focus threshold and ratio can neutralize focus");
  for(auto m:{measure(rate,n,true,0,8,24,-48,8,false),measure(rate,n,true,0,8,24,-48,8,true,0),measure(rate,n,true,0,8,24,-48,8,true,1,true)})check(std::abs(db(m.center/ref.center))<.01,"disconnect, dry mix and bypass remain effective");
  std::cout<<"PASS "<<rate<<" Hz "<<n<<" bands, ordinary GR "<<raised.band<<" dB, focus "<<db(raised.center/ref.center)<<" dB, 2.5 kHz "<<db(raised.away/ref.away)<<" dB\n";}
  for(bool flat:{false,true}){auto ref=measure(rate,4,false,0,8,24);auto m=measure(rate,4,true,0,8,24,-48,8,true,1,false,.7,flat);check(std::abs(m.band)<1e-8&&db(m.center/ref.center)<-23.5,"both wide focus shapes work independently");}
  Engine e;e.reset(rate);Settings s;s.count=1;auto& b=s.band[0];b.focus=true;b.focusHz=83;b.focusDepth=24;b.threshold=-30;b.ratio=8;b.source=ExternalFull;b.rms=true;b.knee=0;b.attack=1;b.release=50;e.set(s);
  for(int i=0;i<int(rate);++i){if(i==int(rate*.5)){b.threshold=0;b.ratio=1;e.set(s);}double x=.7*std::sin(2*pi*83*i/rate);e.tick(x,x,x,x,true);if(i>rate*.4)check(e.focusReduction(0)<-23.9,"raising regular threshold cannot release focus envelope");}check(e.effectiveReduction(0)>-.01,"ordinary compressor releases");
}std::cout<<"PASS independent focus dynamics, all topologies, shapes, gates and automation\n";}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
