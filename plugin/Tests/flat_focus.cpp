#include "../DSP/Engine.h"
#include <iostream>
#include <stdexcept>
using namespace mb4;
void check(bool ok,const char* s){if(!ok)throw std::runtime_error(s);}
double measure(double f,double center,double q,double width,double depth,double sr){FlatFocus p;p.update(center,q,width,amp(-depth),sr);double a=0,b=0;for(int i=0;i<int(sr*1.5);++i){double x=std::sin(2*pi*f*i/sr),y=p.tick(0,x);if(i>sr){a+=x*x;b+=y*y;}}return db(std::sqrt(b/a));}
int main(){try{for(double sr:{44100.,48000.,96000.,192000.}){for(double depth:{12.,36.,60.,120.}){double center=1000,q=3,width=.5;for(double f:{100.,840.,1000.,1190.,8000.}){double y=measure(f,center,q,width,depth,sr),expected=shapedFocusResponse(f,center,q,width,-depth,sr,true);check(std::abs(y-expected)<.15,"measured plateau matches response");if(f>=840&&f<=1190)check(y<=-depth+3.1,"near flat floor");}check(std::abs(measure(center,center,q,width,depth,sr)+depth)<.15,"center depth");}
    for(double f:{74.,83.,93.}){const double v=measure(f,83,2,.35,60,sr),expected=shapedFocusResponse(f,83,2,.35,-60,sr,true);check(std::abs(v-expected)<.4&&v< -56.9,"bass flat-floor response");}
    const double bell=focusResponse(840,1000,3,-36,sr),flat=measure(840,1000,3,.5,36,sr);check(flat<bell-15,"new shape wider at floor");
    FlatFocus impulse;impulse.update(83,2,.5,amp(-36),sr);check(std::abs(impulse.tick(0,1.))>.001,"flat filter same-sample impulse, no fixed delay");
    Engine e;e.reset(sr);Settings p;p.count=1;auto& b=p.band[0];b.source=ExternalBand;b.focus=true;b.focusHz=1000;b.focusQ=3;b.focusWidth=.5;b.focusFlat=true;b.focusDepth=36;b.threshold=-70;b.ratio=20;b.focusThreshold=b.threshold;b.focusRatio=b.ratio;b.attack=1;b.release=50;b.range=0; e.set(p);double in=0,out=0;for(int i=0;i<sr*2;++i){double x=.25*std::sin(2*pi*900*i/sr),side=.5*std::sin(2*pi*1000*i/sr);auto y=e.tick(x,x,side,side,true);if(i>sr){in+=x*x;out+=y[0]*y[0];}}check(db(std::sqrt(out/in))<-32,"real engine flat sidechain cut");
    double dryIn=0,dryOut=0;for(int i=0;i<sr*2;++i){double x=.25*std::sin(2*pi*900*i/sr);auto y=e.tick(x,x,0,0,false);if(i>sr){dryIn+=x*x;dryOut+=y[0]*y[0];}}check(std::abs(db(std::sqrt(dryOut/dryIn)))<.05,"disconnected trigger releases to unity");
    p.masterMix=0;e.set(p);for(int i=0;i<sr;++i){double x=.25*std::sin(2*pi*900*i/sr),side=.5*std::sin(2*pi*1000*i/sr);auto y=e.tick(x,x,side,side,true);if(i>sr*.5)check(std::abs(x-y[0])<1e-6,"master dry remains exact");}p.masterMix=1;e.set(p);
    for(int i=0;i<sr;++i){if(i%128==0){b.focusWidth=2.*(i%4096)/4096.;b.focusHz=40+10000.*(i%8192)/8192.;b.focusDepth=120.*(i%2048)/2048.;e.set(p);}auto y=e.tick(.2*std::sin(i*.1),.2*std::cos(i*.11),.3*std::sin(i*.17),.3*std::sin(i*.17),true);check(std::isfinite(y[0])&&std::abs(y[0])<.35,"automation stable");}
    std::cout<<"PASS "<<sr<<" Hz: measured flat floor, 12-120 dB depth, real engine and automation\n";}
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
