#include "../DSP/Engine.h"
#include <iostream>
#include <stdexcept>
#include <memory>
using namespace mb4;
static void check(bool b,const char* msg){if(!b)throw std::runtime_error(msg);}
int main(){try{
  for(double rate:{44100.,48000.,96000.,192000.}){
    AutoMakeupState m;m.prepare(rate);double prev=0.,maxSpeed=0.,low=100.,high=0.;
    // An alternating sidechain must not induce rapid inverse gain modulation.
    // Use a constant carrier and a sample-aligned, known compression envelope.
    for(int i=0;i<int(12*rate);++i){double t=i/rate,x=.05*std::sin(2*pi*500*t);double loss=t<4?18.:t<10?(std::fmod(t,.4)<.2?18.:0.):0.;double g=m.tick(x,x,x*amp(-loss),x*amp(-loss),0.,1.,true,18.);double d=db(g);maxSpeed=std::max(maxSpeed,std::abs(d-prev)*rate);prev=d;
      check(std::isfinite(g)&&d>=-1e-8&&d<=18.00001,"finite bounded recovery gain");
      if(t>3.9&&t<4.)check(d>17.8,"strong sustained loss recovered");
      if(t>=8&&t<10){low=std::min(low,d);high=std::max(high,d);}
    }
    check(maxSpeed<=12.00001,"sample-rate-independent active recovery slew limit");check(high-low<1.,"rhythmic loss does not cause audible rapid recovery swings");check(prev<1.,"gain returns toward unity after compression stops");
    // Release the amount from a fully settled high gain without a step.
    m.clearMeasurement();m.resetGain();for(int i=0;i<int(rate*5);++i)m.tick(.05,.05,.05*amp(-18.),.05*amp(-18.),0.,1.,true,18.);
    prev=db(m.gain);for(int i=0;i<int(rate*2);++i){double d=db(m.tick(.05,.05,.05,.05,0.,0.,false,18.));check(std::abs(d-prev)*rate<=36.1,"disable slew limited");prev=d;}check(m.gain==1.,"off reaches exact unity");
    std::cout<<rate<<" Hz max recovery slope "<<maxSpeed<<" dB/s; rhythmic ripple "<<high-low<<" dB\n";
  }
  // Same engine input, stereo linked; enabling recovery must not change
  // detector, glue, phase or saturation drive. In the single broad band
  // without focus the recovered result is exactly the colored wet signal
  // times the slowly moving recovery gain, even under heavy compression.
  constexpr double rate=48000.;Settings s;s.count=1;auto& b=s.band[0];b.source=ExternalFull;b.threshold=-45;b.ratio=8;b.range=18;b.attack=5;b.release=80;b.glue=2.;b.warmth=1.;
  auto a=std::make_unique<Engine>(),c=std::make_unique<Engine>();a->reset(rate);c->reset(rate);a->set(s);b.autoMakeup=1.;c->set(s);double err=0.,energy=0.,peak=0.;
  for(int i=0;i<int(rate*8);++i){double t=i/rate,x=.06*(.6+.4*std::sin(2*pi*2*t))*std::sin(2*pi*500*t),sc=.4*(.5+.5*std::sin(2*pi*2*t))*std::sin(2*pi*80*t);auto y=a->tick(x,-x,sc,sc,true),z=c->tick(x,-x,sc,sc,true);double g=amp(c->makeupGains()[0]);check(a->effectiveReduction(0)==c->effectiveReduction(0)&&a->glueGains()[0]==c->glueGains()[0],"recovery leaves detector and glue unchanged");check(std::abs(z[0]+z[1])<1e-10,"linked stereo phase preserved");if(t>3){err+=(z[0]-g*y[0])*(z[0]-g*y[0]);energy+=z[0]*z[0];peak=std::max(peak,std::abs(z[0]));}}
  check(energy>1e-6&&err/energy<1e-20,"recovery is only gain, not new saturation distortion");check(peak<1.,"controlled rhythmic fixture has headroom");
  std::cout<<"PASS R052 smooth recovery, rhythmic stability, unchanged coloration and stereo phase\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
