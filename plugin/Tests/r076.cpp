#include "../DSP/Learn.h"
#include <memory>
#include <iostream>
#include <stdexcept>
using namespace mb4;
static void check(bool c,const char* msg){if(!c)throw std::runtime_error(msg);}
static Settings settings(int response=VcaResponse){Settings s;s.count=1;s.dynamicsResponse=response;auto& b=s.band[0];b.source=InternalFull;b.spectral=false;b.threshold=-24.;b.ratio=4.;b.knee=6.;b.range=12.;b.attack=20.;b.release=120.;return s;}
static double tail(double sr,double hold){auto e=std::make_unique<Engine>();e->reset(sr);e->set(settings());for(int n=0;n<int(sr*hold);++n)e->tick(.5,-.5,0.,0.,false);const double initial=e->reduction(0);check(initial<-5.,"engaged gain reduction");double last=initial;for(int n=0;n<int(sr*.12);++n){e->tick(0,0,0,0,false);const double gr=e->reduction(0);check(gr>=last-1e-9&&gr<=1e-9,"monotonic release");last=gr;}return last/initial;}
static double attack(double sr,double ms){auto e=std::make_unique<Engine>();e->reset(sr);auto s=settings();s.band[0].attack=ms;e->set(s);for(int n=0;n<int(sr*.004);++n)e->tick(.5,-.5,0.,0.,false);return -e->reduction(0);}
static Guess fixture(double interval,double run){Guess g;g.status=GuessStatus::Ready;auto& q=g.bands[0];q.selected=q.wide=true;q.source=InternalFull;q.peak=-10.;q.threshold=-18.;q.ratio=3.;q.range=12.;q.attack=12.;q.release=150.;q.character.kind=SignalKind::ShortHits;q.character.crest=13.;q.character.spread=10.;q.character.intervalMs=interval;q.character.medianRunMs=run;return g;}
int main(){try{
 for(double sr:{44100.,48000.,96000.,192000.}){
  auto e=std::make_unique<Engine>();e->reset(sr);auto s=settings();e->set(s);
  for(double l:{-48.,-28.,-24.,-20.,-12.,0.}){double x=amp(l);for(int n=0;n<int(sr*.9);++n){auto y=e->tick(x,-x*.5,0.,0.,false);check(std::isfinite(y[0])&&std::abs(y[0]+2*y[1])<1e-12,"linked stereo gain");}check(std::abs(e->reduction(0)-curve(l,-24.,4.,6.,12.))<.025,"static calibrated gain");}
  double a=tail(sr,.07),b=tail(sr,.8);check(b>a+.09,"programme-dependent reservoir");
  double fast=attack(sr,3.),slow=attack(sr,25.);check(slow<fast*.35,"slow attack preserves first transient");
  // Changing response does not inherit an obsolete reservoir or jump on first sample.
  auto t=std::make_unique<Engine>();t->reset(sr);t->set(s);for(int n=0;n<int(sr*.8);++n)t->tick(.5,.5,0.,0.,false);s.dynamicsResponse=StandardResponse;t->set(s);for(int n=0;n<int(sr*.1);++n)t->tick(0.,0.,0.,0.,false);double before=t->reduction(0);s.dynamicsResponse=VcaResponse;t->set(s);t->tick(0.,0.,0.,0.,false);check(std::abs(t->reduction(0)-before)<.03,"response switch continuity");
  // R091 intentionally gives internal peaks a model response. External routes remain isolated.
  for(int source:{ExternalFull,ExternalBand}){auto u=std::make_unique<Engine>(),v=std::make_unique<Engine>();u->reset(sr);v->reset(sr);s.band[0].source=source;s.band[0].spectral=source==ExternalBand;s.dynamicsResponse=VcaResponse;u->set(s);s.dynamicsResponse=StandardResponse;v->set(s);for(int n=0;n<int(sr*.12);++n){double x=.3*std::sin(2*pi*440*n/sr),sc=.6*std::sin(2*pi*90*n/sr);check(u->tick(x,-x,sc,-sc,true)==v->tick(x,-x,sc,-sc,true),"internal response does not change external route");}}
  std::cout<<sr<<" Hz: remaining GR at 120ms short="<<a<<" sustained="<<b<<"; first 4ms GR fast="<<fast<<" slow="<<slow<<'\n';
 }
 auto a=fixture(160.,40.),b=fixture(700.,40.);applyCompressionFlavor(a,Strength::Moderate,CompressionFlavor::VCA,false);applyCompressionFlavor(b,Strength::Moderate,CompressionFlavor::VCA,false);check(b.bands[0].release>a.bands[0].release+50.,"release adapts to spacing at same intensity");check(a.bands[0].attack>=12.,"transient preservation in learned bus setting");std::cout<<"Learned release: rapid="<<a.bands[0].release<<" ms, spaced="<<b.bands[0].release<<" ms\n";
 std::cout<<"PASS R076 VCA bus control and rhythmic adaptation\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
