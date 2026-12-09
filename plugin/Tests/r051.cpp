#include "../DSP/Engine.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
int main(){try{for(double rate:{44100.,48000.,96000.,192000.}){
  // Quiet and loud sections at the same frequency, and every detector mode.
  for(int source=0;source<4;++source){Settings s;s.count=1;s.band[0].source=source;s.band[0].spectral=source==InternalBand||source==ExternalBand;s.band[0].ratio=1.;
    auto dry=std::make_unique<Engine>(),mild=std::make_unique<Engine>(),strong=std::make_unique<Engine>();for(auto* e:{dry.get(),mild.get(),strong.get()})e->reset(rate);dry->set(s);s.band[0].glue=1.;mild->set(s);s.band[0].glue=3.;strong->set(s);
    double energy[3][2]{};for(int i=0;i<int(rate*4);++i){double t=i/rate;int loud=std::fmod(t,1.)<.5;double x=(loud?.08:.012)*std::sin(2*pi*500*t);auto a=dry->tick(x,x,0,0,false),b=mild->tick(x,x,0,0,false),c=strong->tick(x,x,0,0,false);if(t<2.||std::fmod(t,.5)<.15)continue;energy[0][loud]+=a[0]*a[0];energy[1][loud]+=b[0]*b[0];energy[2][loud]+=c[0]*c[0];}
    double loud=10*std::log10(energy[2][1]/energy[0][1]),quiet=10*std::log10(energy[2][0]/energy[0][0]);std::cout<<rate<<" source "<<source<<" measured maximum glue loud/quiet "<<loud<<" / "<<quiet<<" dB\n";check(loud<-1.&&loud>=-4.01,"maximum glue gently reduces peaks within 4 dB");check(quiet-loud>1.,"glue reduces dynamic contrast, not just fixed gain");check(10*std::log10(energy[1][1]/energy[0][1])>=-1.01,"gentle glue unchanged");std::cout<<rate<<" source "<<source<<" strong glue loud/quiet "<<loud<<" / "<<quiet<<" dB\n";
  }
  for(bool external:{false,true}){Settings s;s.count=1;auto& b=s.band[0];b.source=external?ExternalFull:InternalFull;b.threshold=-65;b.ratio=8;b.range=18;b.attack=3;b.release=80;b.knee=0.;
    auto off=std::make_unique<Engine>(),half=std::make_unique<Engine>(),full=std::make_unique<Engine>();for(auto* e:{off.get(),half.get(),full.get()})e->reset(rate);off->set(s);b.autoMakeup=.5;half->set(s);b.autoMakeup=1.;full->set(s);double a=0,h=0,f=0;
    for(int i=0;i<int(rate*7);++i){double x=.025*std::sin(2*pi*500*i/rate);auto y=off->tick(x,x,x,x,external),z=half->tick(x,x,x,x,external),w=full->tick(x,x,x,x,external);if(i>rate*6){a+=y[0]*y[0];h+=z[0]*z[0];f+=w[0]*w[0];}}
    const double halfGain=10*std::log10(h/a),fullGain=10*std::log10(f/a);check(halfGain>2.9&&halfGain<3.01,"old half recovery cap");check(fullGain>(external?11.5:17.5)&&fullGain<=(external?12.01:18.01),"maximum recovers measurable heavy loss");check(off->effectiveReduction(0)==full->effectiveReduction(0),"recovery does not change detector or GR");
    std::cout<<rate<<" external "<<external<<" recovery half/full "<<halfGain<<" / "<<fullGain<<" dB\n";
    b.ratio=1.;b.makeup=3.;full->set(s);for(int i=0;i<int(rate*8);++i){double x=.025*std::sin(2*pi*500*i/rate);full->tick(x,x,x,x,external);}check(full->makeupGains()[0]<.05,"recovery returns to unity when compression ceases, fixed makeup remains");
  }
}std::cout<<"PASS R051 adaptive glue and recovery final audio\n";}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
