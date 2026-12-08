#include "../DSP/Learn.h"
#include <iostream>
#include <stdexcept>
#include <memory>
using namespace mb4;
void check(bool b,const char* msg){if(!b)throw std::runtime_error(msg);}
int main(){try{
 for(double rate:{44100.,48000.,96000.,192000.}){
  Settings s;s.count=1;auto& b=s.band[0];b.source=ExternalBand;b.spectral=true;b.threshold=-90.;b.ratio=10.;b.range=12.;b.attack=3.;b.release=100.;
  auto e=std::make_unique<Engine>();e->reset(rate);e->set(s);
  const double f=spectralHz(80);double in=0,out=0;
  for(int i=0;i<int(rate*2.);++i){double t=i/rate,x=.2*std::sin(2*pi*f*t),sc=0.;for(int j=76;j<=84;j+=4)sc+=.2*std::sin(2*pi*spectralHz(j)*t);auto y=e->tick(x,x,sc,sc,true);check(std::isfinite(y[0]),"finite spectral output");if(t>1.5){in+=x*x;out+=y[0]*y[0];}}
  auto gains=e->spectralGains();double deepest=0.;
  for(int j=0;j<1200;++j){double hz=20.*std::exp2(j/120.);if(hz>=rate*.45)break;double sum=0.;for(int k=0;k<spectralCells;k+=4)sum+=spectralResponse(hz,spectralHz(k),gains[k],rate);deepest=std::min(deepest,sum);}
  const double loss=10.*std::log10(out/in);std::cout<<rate<<" Hz cascade "<<deepest<<" dB; actual tone "<<loss<<" dB\n";
  check(deepest>=-12.01&&deepest<-6.,"bounded useful external cascade");check(loss>=-12.1&&loss<-5.,"measured external tone bounded");
 }
 for(double r:{0.,4.,12.,24.,60.})for(double f:{0.,4.,12.,60.,120.})for(double g:{0.,.5,2.}){Guess core{},extra{};auto& b=core.bands[0];auto& e=extra.bands[0];b.selected=e.selected=true;b.source=ExternalBand;e.source=InternalBand;b.range=r;b.focus.hz=f>0?500.:0.;b.focus.depth=f;e.glue=g;e.autoMakeup=.75;coordinateExternalBudget(core,extra,1);check(b.range+b.focus.depth+glueLimit(e.glue)<=std::max({r,f,g})+1e-8,"automatic budget sum");check(e.autoMakeup<=.3,"automatic recovery restrained");}
 std::cout<<"PASS R057 external spectral and learned stage budgets\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
