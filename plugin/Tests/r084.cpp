#include "../DSP/Engine.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
static void check(bool v,const char* reason){if(!v)throw std::runtime_error(reason);}
int main(){try{
  int cases=0;double maxDifference=0.;
  for(double sr:{44100.,48000.,96000.,192000.})for(int model=StandardResponse;model<=UpwardResponse;++model){
    auto one=std::make_unique<Engine>(),blocks=std::make_unique<Engine>();one->reset(sr);blocks->reset(sr);
    Settings p;p.count=4;p.dynamicsResponse=model;p.sideDynamicsResponse=model==UpwardResponse?StandardResponse:model;
    p.saturationCharacter=model==FetResponse?TransformerColor:model==TapeResponse?TapeColor:TubeColor;
    p.saturationOversampling=1;p.detectorHP=35.;p.detectorLP=12000.;
    for(int k=0;k<4;++k){auto& b=p.band[k];b.source=k==0?InternalBand:k==1?InternalFull:ExternalBand;b.spectral=k==3;b.threshold=-26.;b.ratio=model==UpwardResponse&&k<2?1.:4.;b.attack=8.;b.release=120.;b.range=12.;b.knee=5.;b.rms=k%2==0;b.mix=.68;b.warmth=k<2?.12:0.;b.detail=model==UpwardResponse&&k<2?.4:0.;}
    one->set(p);blocks->set(p);
    for(int n=0;n<int(.52*sr);++n){
      if(n%127==0)blocks->set(p);
      const double t=n/sr,env=t<.28?.4:.015;
      const double x=env*(.5*std::sin(2*pi*85*t)+.3*std::sin(2*pi*500*t)+.2*std::sin(2*pi*3500*t));
      const double trigger=t<.28?.6*std::sin(2*pi*500*t):0.;const bool connected=t<.4;
      const auto y=one->tick(x,-.6*x,trigger,trigger,connected),z=blocks->tick(x,-.6*x,trigger,trigger,connected);
      for(int ch=0;ch<2;++ch){check(std::isfinite(y[ch])&&std::isfinite(z[ch]),"nonfinite mixed-model block output");maxDifference=std::max(maxDifference,std::abs(y[ch]-z[ch]));check(std::abs(y[ch]-z[ch])<1e-11,"resending settings changes output or resets memory");}
    }++cases;
  }
  std::cout<<"PASS R084 "<<cases<<" mixed-route model/rate combinations; maximum sample difference "<<maxDifference<<"\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
