// The deep sidechain route must preserve its cut depth while suppressing
// modulation products. The fixture contains only two integer-frequency tones
// and a steady trigger, so all other output energy is unwanted.
#include "../DSP/Engine.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
static void check(bool ok,const char* s){if(!ok)throw std::runtime_error(s);}
int main(){try{
 for(double rate:{44100.,48000.,96000.,192000.})for(double hz:{60.,85.,500.}){
  auto e=std::make_unique<Engine>();e->reset(rate);Settings s;s.count=1;auto& b=s.band[0];b.source=ExternalBand;b.spectral=true;b.threshold=-65.;b.ratio=20.;b.attack=.1;b.release=5.;b.range=60.;b.knee=0.;e->set(s);
  double re[2]{},im[2]{},p=0.,input=0.;int count=0;
  for(int n=0;n<int(3*rate);++n){const double t=n/rate,a=2*pi*hz*t,z=2*pi*1777*t,x=.25*std::sin(a)+.1*std::sin(z),sc=.5*std::sin(a);auto y=e->tick(x,-x,sc,-sc,true);check(std::isfinite(y[0])&&std::abs(y[0]+y[1])<1e-10,"finite stereo-linked output");if(n>=rate){++count;re[0]+=y[0]*std::cos(a);im[0]+=y[0]*std::sin(a);re[1]+=y[0]*std::cos(z);im[1]+=y[0]*std::sin(z);p+=y[0]*y[0];input+=x*x;}}
  const double fundamental=2.*(re[0]*re[0]+im[0]*im[0]+re[1]*re[1]+im[1]*im[1])/count;
  const double cut=db(2.*std::hypot(re[0],im[0])/count/.25),remote=db(2.*std::hypot(re[1],im[1])/count/.1),residual=10.*std::log10(std::max(p-fundamental,1e-20)/input);
  std::cout<<rate<<" Hz / "<<hz<<" Hz cut "<<cut<<" remote "<<remote<<" residual "<<residual<<" dB\n";
  check(cut<-30.&&cut>-45.&&std::abs(remote)<1.5,"retain deep local attenuation without broad band ducking");
  check(residual<(hz==60.?-50.:hz==85.?-55.:-65.),"limit unwanted steady-trigger modulation products");
 }
 std::cout<<"PASS R093 smoothed spectral sidechain"<<std::endl;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
