#include "../DSP/Learn.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
// A dry 8-second program, with a controllable groove and decaying attacks.
double signal(double t,double period){const double phase=std::fmod(t,period);const double env=.08+.65*std::exp(-phase/.045);return env*std::sin(2*pi*580*t);}
std::unique_ptr<LearnData> capture(double sr,double period){
 auto a=std::make_unique<Engine>();auto l=std::make_unique<Learner>();auto d=std::make_unique<LearnData>();Settings p;p.count=1;a->reset(sr);a->set(p);auto id=l->start(true);check(l->beginBlock(sr,p.cross,true,id),"capture begins");AnalysisSample sample;
 for(int i=0;i<int(sr*8);++i){double x=signal(i/sr,period);a->tick(x,x,x,x,true,&sample);l->push(sample);}check(l->take(*d),"capture complete");return d;
}
struct Metrics{double peak=0,tail=0,early=0,energy=0,maxGR=0;};
Metrics measure(double sr,double period,const GuessBand& q){auto e=std::make_unique<Engine>();Settings s;s.count=1;auto& b=s.band[0];b.source=q.source;b.spectral=true;b.threshold=q.threshold;b.ratio=q.ratio;b.knee=q.knee;b.attack=q.attack;b.release=q.release;b.range=q.range;e->reset(sr);e->set(s);
 double inEnergy=0,outEnergy=0,earlyIn=0,earlyOut=0,tailIn=0,tailOut=0,maxGR=0;
 for(int i=0;i<int(sr*4);++i){double t=i/sr,x=signal(t,period),y=e->tick(x,x,0,0,false)[0];check(std::isfinite(y),"finite output");if(t<1)continue;double phase=std::fmod(t,period);inEnergy+=x*x;outEnergy+=y*y;maxGR=std::max(maxGR,-e->effectiveReduction(0));if(phase<.008){earlyIn+=x*x;earlyOut+=y*y;}if(phase>period-.05){tailIn+=x*x;tailOut+=y*y;}}
 Metrics m;m.energy=-10*std::log10(outEnergy/inEnergy);m.early=-10*std::log10(earlyOut/earlyIn);m.tail=-10*std::log10(tailOut/tailIn);m.maxGR=maxGR;return m;}
int main(){try{
 for(double sr:{44100.,48000.,96000.,192000.}){
  auto fast=capture(sr,.25),slow=capture(sr,.50);auto fp=internalDynamics(*fast,0),sp=internalDynamics(*slow,0);check(fp.transient&&sp.transient,"transients recognized");check(std::abs(fp.intervalMs-250)<25&&std::abs(sp.intervalMs-500)<25,"recurring onset interval estimated");
  double previous=-1;
  for(auto strength:{Strength::Light,Strength::Moderate,Strength::Aggressive,Strength::Heavy}){
   auto g=recommendInternal(*slow,1,strength),gf=recommendInternal(*fast,1,strength);check(g.status==GuessStatus::Ready&&gf.status==GuessStatus::Ready,"recommendations ready");auto q=g.bands[0],f=gf.bands[0];check(q.release>f.release+40,"slower groove gets slower release");check(q.attack>=12&&q.ratio<=5&&q.range<=9,"bounded musical settings");auto m=measure(sr,.5,q);check(m.maxGR<=q.range+.01,"actual GR obeys range");check(m.early<1.8,"initial transient preserved");check(m.tail<.5,"release recovers before next hit");check(m.energy>previous+.02,"actual reduction ordered by strength");previous=m.energy;
   std::cout<<sr<<" mode "<<int(strength)<<" target "<<-curve(q.peak,q.threshold,q.ratio,q.knee,q.range)<<" dB, range "<<q.range<<", ratio "<<q.ratio<<", attack "<<q.attack<<", release fast/slow "<<f.release<<"/"<<q.release<<" ms; measured average/first 8ms/tail/max GR "<<m.energy<<"/"<<m.early<<"/"<<m.tail<<"/"<<m.maxGR<<" dB\n";
  }
 }
 std::cout<<"PASS R030 musical internal calibration and groove-aware timing\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
