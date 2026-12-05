#include "../DSP/Engine.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
void check(bool ok,const char* s){if(!ok)throw std::runtime_error(s);}
using Result=std::array<double,4>;
Result render(Settings p,double rate,bool aux=false,double mainPeak=500.){
  const std::array<double,4> hz{250,mainPeak,800,3000};const std::array<double,4> amplitude{.012,.45,.015,.012};
  auto e=std::make_unique<Engine>();e->reset(rate);e->set(p);Result a{},b{};int n=int(rate*2);
  for(int i=0;i<n;++i){const double t=i/rate;double x=0;for(int j=0;j<4;++j)x+=amplitude[j]*std::sin(2*pi*hz[j]*t);const double sc=.7*std::sin(2*pi*800*t);const auto y=e->tick(x,x,sc,sc,aux);check(std::isfinite(y[0]),"finite audio");if(i>=n/2)for(int j=0;j<4;++j){a[j]+=y[0]*std::sin(2*pi*hz[j]*t);b[j]+=y[0]*std::cos(2*pi*hz[j]*t);}}
  for(int j=0;j<4;++j)a[j]=std::hypot(a[j],b[j])*2/(n-n/2);return a;
}
Result cuts(const Result& a,const Result& b){Result c;for(int j=0;j<4;++j)c[j]=db(a[j]/b[j]);return c;}
void report(const char* s,const Result& a){std::cout<<s;for(auto x:a)std::cout<<" "<<x;std::cout<<" dB\n";}
int main(){try{for(double rate:{44100.,48000.,96000.,192000.}){
  Settings s;s.count=4;s.cross={120,1049,2200};auto& b=s.band[1];b.source=InternalBand;b.spectral=true;b.threshold=-30;b.ratio=8;b.knee=0;b.range=24;b.attack=5;b.release=80;
  auto ref=s;ref.band[1].ratio=1;auto dry=render(ref,rate);auto peaked=cuts(render(s,rate),dry);report("internal peaks 250/500/800/3000",peaked);
  auto full=s;full.band[1].source=InternalFull;auto broad=cuts(render(full,rate),dry);report("internal full",broad);
  check(peaked[1]<-10&&peaked[0]>-3&&peaked[2]>-3&&peaked[3]>-.4,"same-band dominant peak selective cut");
  check(broad[0]<-8&&broad[1]<-8&&broad[2]<-8,"full range remains broad");
  auto raised=s;raised.band[1].threshold=-12;auto mild=cuts(render(raised,rate),dry);report("raised threshold",mild);check(mild[1]>peaked[1]+5,"threshold responds at strong peak");
  auto aux=cuts(render(s,rate,true),dry);for(int j=0;j<4;++j)check(std::abs(aux[j]-peaked[j])<.01,"internal ignores unused sidechain");
  auto off=s;off.band[1].threshold=0;auto zero=cuts(render(off,rate),dry);for(auto v:zero)check(std::abs(v)<.02,"above-input threshold transparent");
  auto focus=s;focus.band[1].focus=true;focus.band[1].focusHz=500;focus.band[1].focusQ=6;focus.band[1].focusDepth=12;focus.band[1].focusRatio=12;focus.band[1].focusThreshold=-90;auto both=cuts(render(focus,rate),render(s,rate));report("stacked manual",both);check(both[1]<-10&&both[0]>-1,"manual independent and stacks");
  auto moving=cuts(render(s,rate,false,570),render(ref,rate,false,570));report("off-grid 570",moving);check(moving[1]<-9&&moving[0]>-3,"off-grid peak");
  if(rate==48000.){
    // Range is a combined internal cascade limit, not a per-cell limit.
    for(double limit:{3.,6.,13.4,24.}){auto bounded=s;bounded.band[1].range=limit;
      auto measured=cuts(render(bounded,rate),dry);report("range-limited internal",measured);check(measured[1]>=-limit-.1&&measured[1]<-limit*.55,"measured combined range");
      auto e=std::make_unique<Engine>();e->reset(rate);e->set(bounded);
      for(int i=0;i<48000;++i){double x=.45*std::sin(2*pi*500*i/rate)+.012*std::sin(2*pi*250*i/rate);e->tick(x,x,0,0,false);}
      const auto gains=e->spectralGains(),centers=e->internalCenters();double deepest=0.;for(int k=0;k<=2400;++k){const double hz=20*std::exp2(k/240.);double gain=0.;for(int j=0;j<spectralCells;++j)if(bandAt(spectralHz(j),s.cross,s.count)==1)gain+=spectralResponse(hz,centers[j],gains[j],rate,true);deepest=std::min(deepest,gain);}check(deepest>=-limit-.01,"combined static EQ cap across dense frequency grid");
    }
    for(int gate=0;gate<5;++gate){auto gated=s;switch(gate){case 0:gated.band[1].ratio=1;break;case 1:gated.band[1].range=0;break;case 2:gated.band[1].bypass=true;break;case 3:gated.band[1].mix=0;break;case 4:gated.masterMix=0;break;}auto result=cuts(render(gated,rate),dry);for(auto x:result)check(std::abs(x)<.02,"internal peak gates neutral");}
    auto broadFocus=full;broadFocus.band[1].focus=true;broadFocus.band[1].focusHz=500;broadFocus.band[1].focusQ=6;broadFocus.band[1].focusDepth=12;broadFocus.band[1].focusRatio=12;broadFocus.band[1].focusThreshold=-90;auto bf=cuts(render(broadFocus,rate),render(full,rate));check(bf[1]<-11.5&&bf[1]>-12.5,"manual focus in full range internal");
  }
 }
 std::cout<<"PASS R028 within-band internal peak suppression and combined range / bypass / mix / focus contracts\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
