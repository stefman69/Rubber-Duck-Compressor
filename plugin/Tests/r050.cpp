#include "../DSP/Engine.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
void check(bool v,const char* m){if(!v)throw std::runtime_error(m);}
int main(){try{
  constexpr double rate=48000.;Settings s;s.count=4;s.cross={217,330,2200};for(auto& b:s.band){b.source=ExternalBand;b.spectral=true;b.threshold=-120;b.ratio=1;}
  auto& lo=s.band[0];lo.threshold=-46.2;lo.ratio=6.6;lo.attack=3;lo.release=110;lo.range=17.6;lo.focus=true;lo.focusHz=85;lo.focusQ=2;lo.focusThreshold=-65;lo.focusRatio=8;lo.focusDepth=24.;
  // Exact reference starts at the same state, receives the same samples and
  // has just one effect removed. Live parameter changes do not reset DSP.
  for(int mode=1;mode<=3;++mode){auto actual=std::make_unique<Engine>(),off=std::make_unique<Engine>();auto audit=std::make_unique<EffectAudit>();audit->reset(rate);actual->reset(rate);actual->set(s);auto q=s;double before=0,after=0,err=0,refPower=0;int dbValue=0;
    for(int i=0;i<int(rate*5);++i){const double t=i/rate,env=.3+.7*std::exp(-std::fmod(t,.5)/.13),x=env*(.27*std::sin(2*pi*85*t)+.12*std::sin(2*pi*250*t)+.1*std::sin(2*pi*580*t)+.05*std::sin(2*pi*1500*t)),sc=.5*std::sin(2*pi*85*t);
      if(i==int(rate)){*off=*actual;off->set(s);for(auto& b:q.band){if(mode==1)b.glue=3.;if(mode==2)b.autoMakeup=1.;if(mode==3)b.warmth=1.;}actual->set(q);}
      const int active=i>=rate&&i<4*rate?mode:0;
      if(i%256==0||i==rate||i==4*rate)audit->begin(active,*actual,q);
      auto y=actual->tick(x,x,sc,sc,true),z=audit->tick(active,y,x,x,sc,sc,true);
      if(i<rate)check(z==y,"off path is exact");
      if(i>=rate){auto r=off->tick(x,x,sc,sc,true);if(t>=3&&t<4){double d=y[0]-r[0];err+=(z[0]-d)*(z[0]-d);refPower+=d*d;before+=r[0]*r[0];after+=y[0]*y[0];dbValue=audit->milliDb();}if(t>4.5)check(z==y,"normal output restored exactly");}
    }
    check(refPower/before>.003,"effect changes live audio after UI-style parameter update");check(err/std::max(refPower,1.e-24)<1.e-10,"audition equals independently computed final-output residual");check(dbValue>-40000,"live delta meter nonzero");std::cout<<"Live effect "<<mode<<" level "<<10*std::log10(after/before)<<" dB; difference "<<10*std::log10(refPower/before)<<" dB\n";
  }
  // A manually focused band at 1:1 loses energy, despite no ordinary GR.
  {auto a=std::make_unique<Engine>(),b=std::make_unique<Engine>();Settings q;q.count=1;q.band[0].source=ExternalBand;q.band[0].focus=true;q.band[0].focusHz=580;q.band[0].focusQ=4;q.band[0].focusDepth=18;q.band[0].focusThreshold=-80;q.band[0].focusRatio=8;q.band[0].ratio=1;a->reset(rate);b->reset(rate);a->set(q);q.band[0].autoMakeup=1;b->set(q);double e=0,f=0;for(int i=0;i<rate*3;++i){double x=.2*std::sin(2*pi*580*i/rate);auto y=a->tick(x,x,x,x,true),z=b->tick(x,x,x,x,true);if(i>2*rate){e+=y[0]*y[0];f+=z[0]*z[0];}}check(10*std::log10(f/e)>3.,"focus-only recovery works at unity ratio");check(b->focusReduction(0)==a->focusReduction(0),"recovery keeps intentional focus envelope");std::cout<<"Focus-only recovery "<<10*std::log10(f/e)<<" dB\n";}
  // No compression loss means no recovery. No selected effect means a null.
  {auto e=std::make_unique<Engine>();auto a=std::make_unique<EffectAudit>();Settings q;q.count=1;q.band[0].source=InternalFull;q.band[0].autoMakeup=1;e->reset(rate);e->set(q);a->reset(rate);a->begin(3,*e,q);for(int i=0;i<rate*2;++i){double x=.1*std::sin(2*pi*500*i/rate);auto y=e->tick(x,x,0,0,false),d=a->tick(3,y,x,x,0,0,false);if(i>rate*1.5)check(std::abs(d[0])<1.e-10&&e->makeupGains()[0]==0.,"null audition and unity recovery exact");}}
  std::cout<<"PASS live effect changes, same-sample output null, focus-only recovery and neutral gates\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
