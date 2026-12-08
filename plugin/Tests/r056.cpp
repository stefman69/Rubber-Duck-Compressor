#include "../DSP/Learn.h"
#include <iostream>
#include <stdexcept>
#include <memory>
using namespace mb4;
void check(bool v,const char* msg){if(!v)throw std::runtime_error(msg);}
int main(){try{
 for(double rate:{44100.,48000.,96000.,192000.}){
  auto on=std::make_unique<Engine>(),off=std::make_unique<Engine>();Settings p;p.count=1;p.band[0].source=InternalFull;on->reset(rate);off->reset(rate);off->set(p);p.band[0].detail=1.;on->set(p);
  double loud=0,loudBase=0,quiet=0,quietBase=0,noise=0,noiseBase=0;double maxGain=0.;
  for(int i=0;i<int(10*rate);++i){double t=i/rate,level=t<3?.4:t<7?.012:1e-6,x=level*std::sin(2*pi*230*t);auto y=on->tick(x,-x,0,0,false),z=off->tick(x,-x,0,0,false);check(std::isfinite(y[0])&&std::abs(y[0]+y[1])<1e-12,"finite stereo-linked output");if(t>2&&t<3){loud+=y[0]*y[0];loudBase+=z[0]*z[0];}if(t>4&&t<5){quiet+=y[0]*y[0];quietBase+=z[0]*z[0];}if(t>9){noise+=y[0]*y[0];noiseBase+=z[0]*z[0];}if(std::abs(z[0])>1e-9)maxGain=std::max(maxGain,db(std::abs(y[0]/z[0])));}
  const double q=10*std::log10(quiet/quietBase),l=10*std::log10(loud/loudBase),n=10*std::log10(noise/noiseBase);std::cout<<rate<<" Hz: loud "<<l<<" dB, quiet "<<q<<" dB, noise "<<n<<" dB, maximum "<<maxGain<<" dB\n";
  check(q>5.&&q<=24.001,"quiet details lifted");check(std::abs(l)<.1,"loud signal preserved");check(n<.1,"noise not boosted");check(maxGain<=24.001,"bounded gain");
  p.band[0].source=ExternalFull;p.band[0].ratio=8;p.band[0].threshold=-30;p.band[0].range=18.;on->reset(rate);off->reset(rate);on->set(p);p.band[0].detail=0.;off->set(p);double e=0.,err=0.;
  for(int i=0;i<int(5*rate);++i){double t=i/rate,x=(t<2?.4:.012)*std::sin(2*pi*230*t),sc=t<3?0.:.5*std::sin(2*pi*80*t);auto a=on->tick(x,x,sc,sc,true),b=off->tick(x,x,sc,sc,true);if(t>4){e+=b[0]*b[0];err+=(a[0]-b[0])*(a[0]-b[0]);}}
  check(e>0&&err/e<1e-12,"settled sidechain cut preserved");
 }
 GuessBand g;g.selected=true;g.source=InternalFull;g.character.kind=SignalKind::MidrangePhrases;check(detailRecommendation(g,Strength::Moderate)>.3,"phrase learning enables detail");g.source=ExternalFull;check(detailRecommendation(g,Strength::Heavy)==0.,"automatic external detail disabled");
 std::cout<<"PASS R056 true upward compression\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
