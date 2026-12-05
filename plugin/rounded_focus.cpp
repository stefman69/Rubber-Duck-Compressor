#include "../DSP/Engine.h"
#include <iostream>
#include <stdexcept>
using namespace mb4;
void check(bool v,const char* s){if(!v)throw std::runtime_error(s);}
double measure(double f,double center,double q,double width,double depth,double sr){FlatFocus p;p.update(center,q,width,amp(-depth),sr,false);double a=0,b=0;for(int i=0;i<int(sr*2);++i){double x=std::sin(2*pi*f*i/sr),y=p.tick(0,x);if(i>sr){a+=x*x;b+=y*y;}}return db(std::sqrt(b/a));}
int main(){try{for(double sr:{44100.,48000.,96000.,192000.}){
 for(double depth:{12.,36.,60.,120.})for(double center:{83.,1000.}){double q=2,w=.5;auto response=[&](double x,double width){return shapedFocusResponse(center*std::exp2(x),center,q,width,-depth,sr);};
 check(response(.25,w)<-.79*depth,"deep edge width");check(response(-.25,w)<-.79*depth,"other deep edge width");check(response(.125,w)>response(0,w)+.1,"rounded valley not flat");check(response(.5,1)>response(0,1)+.1,"wide valley not flat");check(response(.5,1)<response(.5,w),"deep region widens");check(response(1.,1)<response(1.,w),"shoulders widen");check(response(.25,w)<focusResponse(center*std::exp2(.25),center,q,-depth,sr),"wider than legacy bell");
 for(double x:{-.25,0.,.125,.25,1.}){double f=center*std::exp2(x),v=measure(f,center,q,w,depth,sr);check(std::abs(v-response(x,w))<.6,"real rounded response agrees with graph");}
 check(shapedFocusResponse(center*1.1,center,q,0,-depth,sr)==focusResponse(center*1.1,center,q,-depth,sr),"legacy exact at zero width");}
 Engine e;e.reset(sr);Settings p;p.count=1;auto& b=p.band[0];b.source=ExternalBand;b.focus=true;b.focusHz=1000;b.focusQ=3;b.focusWidth=.5;b.focusDepth=36;b.threshold=-70;b.ratio=20;b.focusThreshold=b.threshold;b.focusRatio=b.ratio;b.attack=1;b.release=50;b.range=0;e.set(p);double in=0,out=0;for(int i=0;i<sr*2;++i){double x=.25*std::sin(2*pi*900*i/sr),side=.5*std::sin(2*pi*1000*i/sr);auto y=e.tick(x,x,side,side,true);if(i>sr){in+=x*x;out+=y[0]*y[0];}}check(db(std::sqrt(out/in))<-29,"real engine rounded sidechain cut");
 for(int i=0;i<sr;++i){if(i%256==0){b.focusFlat=(i/256)%2;b.focusWidth=.1+1.9*(i%4096)/4096.;e.set(p);}auto y=e.tick(.2*std::sin(i*.1),.2*std::cos(i*.11),.3*std::sin(i*.17),.3*std::sin(i*.17),true);check(std::isfinite(y[0])&&std::abs(y[0])<.5,"shape changes stable");}
 std::cout<<"PASS "<<sr<<" Hz: rounded valley, both-side deep/shoulder widening, real response, shape switching\n";}
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
