#pragma once
#include "SignalFixtures.h"
struct Metrics{double loss=0,crest=0,first=0,tail=0,maxGR=0;};
inline Metrics measure(double sr,int role,const GuessBand& q,bool extras=false){
  Settings s;s.count=1;auto& b=s.band[0];b.source=q.source;b.spectral=!q.wide;b.threshold=q.threshold;b.ratio=q.ratio;b.attack=q.attack;b.release=q.release;b.knee=q.knee;b.range=q.range;b.mix=q.mix;
  if(extras){b.glue=q.glue;b.autoMakeup=q.autoMakeup;b.warmth=q.warmth;}
  auto e=std::make_unique<Engine>();e->reset(sr);e->set(s);double in=0,out=0,pi=0,po=0,ei=0,eo=0,ti=0,to=0;Metrics m;
  for(int i=0;i<int(sr*3);++i){double t=i/sr,x=signal(role,t);auto y=e->tick(x,-.65*x,0,0,false);check(std::isfinite(y[0])&&std::isfinite(y[1])&&(extras||std::abs(y[1]+.65*y[0])<1e-8),"finite linked stereo");if(t<1)continue;
    in+=x*x;out+=y[0]*y[0];pi=std::max(pi,std::abs(x));po=std::max(po,std::abs(y[0]));double beat=std::fmod(t,.5);if(beat<.008){ei+=x*x;eo+=y[0]*y[0];}if(beat>.45){ti+=x*x;to+=y[0]*y[0];}m.maxGR=std::max(m.maxGR,-e->effectiveReduction(0));}
  m.loss=-10*std::log10(out/in);m.crest=20*std::log10(po/pi)+m.loss;m.first=-10*std::log10(eo/ei);m.tail=-10*std::log10(to/ti);check(std::isfinite(m.loss)&&m.maxGR<=q.range+.02,"gain reduction bound");return m;
}
