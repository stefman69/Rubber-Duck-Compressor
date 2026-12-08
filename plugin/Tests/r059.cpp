#include "../DSP/Engine.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Envelope {double attack=0.,release=0.;};
Envelope timing(double rate,int stride,double duration){
 ExternalTiming e;e.prepare(5.,100.,rate,stride);double x=0.,history=0.;const double dt=1000.*stride/rate;
 for(int i=0;i<int(duration/dt);++i)x=e.step(-12.,x,history);
 Envelope r;r.attack=-x;const double crossing=-x/std::exp(1.);
 for(int i=1;i<int(1000./dt);++i){x=e.step(0.,x,history);if(-x<=crossing&&r.release==0.)r.release=i*dt;}
 check(std::abs(x)<.01,"settled recovery");return r;
}
struct Result{double initial=0.,at80=0.,release=0.,late=0.,loss=0.;};
Result render(double rate,bool spectral,double duration){
 Settings s;s.count=1;auto& b=s.band[0];b.source=ExternalFull;b.spectral=spectral;b.threshold=-26;b.ratio=6;b.range=12;b.attack=4;b.release=100;b.rms=true;
 auto e=std::make_unique<Engine>();e->reset(rate);e->set(s);const double f=spectralHz(80);Result r;double aa=0.,bb=0.;
 for(int i=0;i<int(rate*(duration+1.1));++i){const double t=i/rate,x=.2*std::sin(2*pi*f*t),trigger=t<duration?.45*std::sin(2*pi*f*t):0.;const auto y=e->tick(x,-x,trigger,-trigger,true);check(std::isfinite(y[0])&&y[0]==-y[1],"finite stereo-linked signal");const double gr=-e->effectiveReduction(0);
  if(t<duration&&t>=duration*.8){aa+=x*x;bb+=y[0]*y[0];r.initial=gr;}
  if(t>=duration+.08&&t<duration+.081)r.at80=gr;
  if(t>=duration&&r.release==0.&&gr<=r.initial/std::exp(1.))r.release=(t-duration)*1000.;
  if(t>=duration+1.)r.late=std::max(r.late,gr);
 }
 r.loss=10.*std::log10(bb/aa);return r;
}
int main(){try{for(double rate:{44100.,48000.,96000.,192000.}){
 for(int stride:{1,16}){ExternalTiming timer;timer.prepare(5.,100.,rate,stride);double fresh=0.,sustained=1.;const double a0=timer.step(-12.,0.,fresh),a1=timer.step(-12.,0.,sustained);check(a0<a1&&a1<0.,"sustained history softens attack without preventing it");auto a=timing(rate,stride,20.),b=timing(rate,stride,600.);check(a.attack>11.5,"short trigger still engages");check(a.release>65.&&a.release<85.,"brief release bounded");check(b.release>105.&&b.release<145.,"sustained release bounded");std::cout<<rate<<" stride "<<stride<<" brief/sustained release "<<a.release<<" / "<<b.release<<" ms\n";}
 for(bool spectral:{false,true}){auto a=render(rate,spectral,.06),b=render(rate,spectral,.65);std::cout<<rate<<" "<<(spectral?"spectral":"scalar")<<" short/long measured release "<<a.release<<" / "<<b.release<<" ms; output loss "<<a.loss<<" / "<<b.loss<<" dB\n";check(a.initial>3.&&b.initial>5.&&a.loss<-1.&&b.loss<-3.,"audible sidechain compression");check(b.release>a.release+10.,"actual long trigger recovers slower");check(a.late<.04&&b.late<.04,"silence releases both paths");}
 }std::cout<<"PASS R059 program-dependent external timing\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
