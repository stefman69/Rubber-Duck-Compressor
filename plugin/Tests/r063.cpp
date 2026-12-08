#include "../DSP/Engine.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
static void check(bool x,const char* msg){if(!x)throw std::runtime_error(msg);}
struct Result {double rms,dc,h2,h3,delta,peak;};
static Result render(double rate,int style,double amount,double amplitude=.14){
 auto e=std::make_unique<Engine>();e->reset(rate);Settings s;s.count=1;s.saturationCharacter=style;s.band[0].warmth=amount;e->set(s);
 double sum=0,power=0,ref=0,delta=0,peak=0;std::array<double,3> cs{},ss{};int n=0;
 for(int i=0;i<int(2*rate);++i){double ph=2*pi*500*i/rate,x=amplitude*std::sin(ph);auto y=e->tick(x,x,0,0,false);check(std::isfinite(y[0])&&y[0]==y[1],"finite stereo linked input");if(amount==0.)check(y[0]==x,"zero amount transparent");if(i<rate)continue;sum+=y[0];power+=y[0]*y[0];ref+=x*x;delta+=(y[0]-x)*(y[0]-x);peak=std::max(peak,std::abs(y[0]));for(int k=0;k<3;++k){cs[k]+=y[0]*std::cos((k+1)*ph);ss[k]+=y[0]*std::sin((k+1)*ph);}++n;}
 double f=std::hypot(cs[0],ss[0]);return {10*std::log10(power/ref),sum/n/amplitude,std::hypot(cs[1],ss[1])/f,std::hypot(cs[2],ss[2])/f,std::sqrt(delta/ref),peak};
}
int main(){try{for(double rate:{44100.,48000.,96000.,192000.}){
 for(int mode=0;mode<SaturationCharacterCount;++mode)render(rate,mode,0.);
 auto original=render(rate,0,1.),tube=render(rate,1,1.),tape=render(rate,2,1.),transformer=render(rate,3,1.);
 for(auto r:{original,tube,tape,transformer}){check(std::abs(r.rms)<3.,"no large RMS shift");check(std::abs(r.dc)<.012,"DC rejection");check(r.delta>.035&&r.peak<.4,"audible bounded color");}
 check(tube.h2>.08&&tube.h2>tape.h2*5.,"tube has even harmonic character");check(tape.h3>.04&&tape.h2<.005,"tape symmetric odd harmonics");check(transformer.h2>.008&&transformer.h2<tube.h2,"transformer mild asymmetry");
 for(int mode=1;mode<4;++mode){auto quiet=render(rate,mode,1.,.004);check(quiet.delta>.035&&std::abs(quiet.rms)<3.,"quiet material retains coloration");}
 std::cout<<rate<<" Hz: original / tube / tape / transformer\n";for(auto r:{original,tube,tape,transformer})std::cout<<" RMS "<<r.rms<<" dB H2 "<<100*r.h2<<"% H3 "<<100*r.h3<<"% DC "<<r.dc<<" delta "<<r.delta<<'\n';
 auto e=std::make_unique<Engine>();e->reset(rate);Settings s;s.count=1;s.band[0].warmth=1.;e->set(s);double maxJump=0.,prev=0.;for(int i=0;i<int(rate*3);++i){if(i%int(rate*.5)==0){s.saturationCharacter=(i/int(rate*.5))%4;e->set(s);}double x=.1*std::sin(2*pi*500*i/rate);auto y=e->tick(x,x,0,0,false);check(std::isfinite(y[0]),"live finite");if(i>rate*.3)maxJump=std::max(maxJump,std::abs(y[0]-prev));prev=y[0];}check(maxJump<.08,"smooth style switching");
 }std::cout<<"PASS R063 saturation character transfer, amount-off transparency, DC, quiet input and switching\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
