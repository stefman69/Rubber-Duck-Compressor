#include "../DSP/Engine.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
void check(bool v,const char* s){if(!v)throw std::runtime_error(s);}
struct Result{double rms,alias,delta;};
Result run(double rate,int os,int color,double hz,double amount){auto e=std::make_unique<Engine>();e->reset(rate);Settings s;s.count=1;s.band[0].warmth=amount;s.saturationCharacter=color;s.saturationOversampling=os;e->set(s);double p=0,r=0,d=0,c=0,si=0;double alias=std::abs(rate-3*hz);for(int i=0;i<int(rate*1.25);++i){double x=.15*std::sin(2*pi*hz*i/rate);auto y=e->tick(x,x,0,0,false);check(std::isfinite(y[0])&&y[0]==y[1],"finite stereo");if(!amount)check(y[0]==x,"off exactly transparent");if(i<rate*.5)continue;p+=y[0]*y[0];r+=x*x;d+=(y[0]-x)*(y[0]-x);c+=y[0]*std::cos(2*pi*alias*i/rate);si+=y[0]*std::sin(2*pi*alias*i/rate);}return {10*std::log10(p/r),2*std::hypot(c,si)/(.75*rate*.15),std::sqrt(d/r)};}
int main(){try{for(double rate:{44100.,48000.,96000.,192000.}){for(int mode=0;mode<3;++mode){run(rate,mode,0,500,0);for(int c=0;c<4;++c){auto v=run(rate,mode,c,500,1);check(std::abs(v.rms)<4&&v.delta>.02,"preserve audible low frequency color");}}if(rate<=48000){for(int c=0;c<4;++c){auto a=run(rate,0,c,rate*.22,1),b=run(rate,1,c,rate*.22,1),d=run(rate,2,c,rate*.22,1);std::cout<<rate<<" color "<<c<<" alias 1x/2x/4x "<<a.alias<<" "<<b.alias<<" "<<d.alias<<"\n";check(b.alias<a.alias*.65&&d.alias<a.alias*.65,"2x and 4x reduce folded third harmonic");}}
  auto e=std::make_unique<Engine>();e->reset(rate);Settings s;s.count=1;s.band[0].warmth=1.;e->set(s);double prev=0.;for(int i=0;i<int(rate*2);++i){if(i%int(rate*.25)==0){s.saturationOversampling=(i/int(rate*.25))%3;s.saturationCharacter=(i/int(rate*.25))%4;e->set(s);}double x=.12*std::sin(2*pi*500*i/rate);auto y=e->tick(x,-x,0,0,false);check(std::isfinite(y[0])&&std::isfinite(y[1])&&std::abs(y[0])<.5&&std::abs(y[1])<.5,"live quality switching bounded");if(i>rate*.1)check(std::abs(y[0]-prev)<.10,"live quality switching no large discontinuity");prev=y[0];}
}std::cout<<"PASS R064 oversampled saturation\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
