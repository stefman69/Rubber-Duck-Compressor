#include "../DSP/Engine.h"
#include <iostream>
#include <stdexcept>
#include <memory>
#include <iomanip>
using namespace mb4;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
struct Measure {double fundamental=0,third=0,alias=0,change=0,dc=0;};
Measure tone(double rate,double hz,double amplitude,double amount){
 auto a=std::make_unique<Engine>(),b=std::make_unique<Engine>();Settings s;s.count=1;s.band[0].source=InternalFull;a->reset(rate);b->reset(rate);a->set(s);s.band[0].warmth=amount;b->set(s);
 double input=0,output=0,dc=0;std::complex<double> f{},h{},alias{};int n=0;
 double folded=std::abs(std::remainder(3*hz,rate));
 for(int i=0;i<int(rate*1.2);++i){double t=i/rate,x=amplitude*std::sin(2*pi*hz*t);auto y=a->tick(x,x,0,0,false),z=b->tick(x,x,0,0,false);check(z[0]==z[1]&&std::isfinite(z[0]),"stereo mono symmetry and finite");if(t<1.)continue;++n;input+=y[0]*y[0];output+=z[0]*z[0];dc+=z[0];f+=z[0]*std::polar(1.,-2*pi*hz*t);h+=z[0]*std::polar(1.,-2*pi*3*hz*t);alias+=z[0]*std::polar(1.,-2*pi*folded*t);}
 return {2*std::abs(f)/n,2*std::abs(h)/n,2*std::abs(alias)/n,10*std::log10(output/input),dc/n};
}
void gates(double rate){
 for(int gate=2;gate<6;++gate){Settings s;s.count=gate==5?4:1;auto& v=s.band[0];v.source=InternalFull;v.ratio=3;v.threshold=-24;v.range=4;v.autoMakeup=.75;
 switch(gate){case 0:v.source=ExternalBand;v.spectral=true;break;case 1:v.source=ExternalFull;break;case 2:v.bypass=true;break;case 3:v.mix=0;break;case 4:s.masterMix=0;break;case 5:s.audition=0;break;}
 auto a=std::make_unique<Engine>(),b=std::make_unique<Engine>();a->reset(rate);b->reset(rate);a->set(s);s.band[0].warmth=1;b->set(s);
 for(int i=0;i<int(rate*.05);++i){double x=.8*std::sin(2*pi*580*i/rate);auto y=a->tick(x,-x,.3,.3,true),z=b->tick(x,-x,.3,.3,true);check(y==z,"bypass, dry, audition exact");}}
 // Parallel and master mix still gate the added residual, independent of gain detection.
 auto a=std::make_unique<Engine>(),b=std::make_unique<Engine>(),c=std::make_unique<Engine>();Settings s;s.count=1;s.band[0].source=InternalFull;s.band[0].ratio=2;s.band[0].threshold=-20;s.band[0].autoMakeup=.75;for(auto* e:{a.get(),b.get(),c.get()})e->reset(rate);a->set(s);s.band[0].warmth=1;b->set(s);s.band[0].mix=.5;s.masterMix=.5;c->set(s);
 for(int i=0;i<int(rate*.4);++i){double x=.7*std::sin(2*pi*500*i/rate);auto y=a->tick(x,-x,0,0,false),z=b->tick(x,-x,0,0,false),w=c->tick(x,-x,0,0,false);check(std::abs(w[0]-(x+.25*(z[0]-x)))<1e-10,"parallel/master composition");check(z[0]==-z[1]&&a->reduction(0)==b->reduction(0)&&a->makeupGains()==b->makeupGains(),"odd symmetry, exact GR and makeup invariance");check(std::isfinite(y[0]),"base finite");}
 s.band[0].mix=1;s.masterMix=1;s.band[0].warmth=0;b->set(s);for(int i=0;i<int(rate*.3);++i){double x=.7*std::sin(2*pi*500*i/rate);auto y=a->tick(x,-x,0,0,false),z=b->tick(x,-x,0,0,false);if(i>rate*.25)check(y==z,"off returns exact clean path");}
}
int main(int argc,char**argv){try{for(double rate:{44100.,48000.,96000.,192000.}){if(argc>1&&rate!=std::stod(argv[1]))continue;
 auto off=tone(rate,500,.5,0),half=tone(rate,500,.5,.5),full=tone(rate,500,.5,1),quiet=tone(rate,500,.1,1),hot=tone(rate,500,.9,1);
 // Integer cycles in the measurement interval, including high-frequency test.
 auto high=tone(rate,rate*.4,.9,1);
 std::cout<<rate<<" H3 half/full/quiet "<<half.third/half.fundamental<<" / "<<full.third/full.fundamental<<" / "<<quiet.third/quiet.fundamental<<" level "<<full.change<<" hot "<<hot.change<<" alias "<<high.alias/high.fundamental<<std::endl;check(off.third<1e-10&&off.change==0,"clean is transparent");check(full.third/full.fundamental>.15&&full.third/full.fundamental<.45,"audible but bounded third harmonic");check(half.third>off.third&&half.third<full.third*.65,"linear strength control");check(quiet.third/quiet.fundamental>.15&&quiet.third/quiet.fundamental<.45,"ordinary track level produces useful harmonics");check(std::abs(hot.change)<.4&&std::abs(full.change)<.4,"small loudness change");check(std::abs(full.dc)<1e-10,"no DC on symmetric signal");check(high.alias/high.fundamental<.0001,"high tone folded third below -80 dBc");
 gates(rate);std::cout<<std::setprecision(8)<<rate<<" Hz: 50% H3 "<<db(half.third/half.fundamental)<<" dBc, 100% H3 "<<db(full.third/full.fundamental)<<" dBc; 50/100% energy delta "<<half.change<<" / "<<full.change<<" dB; quiet H3 "<<db(quiet.third/quiet.fundamental)<<" dBc; hot delta "<<hot.change<<" dB; high tone folded third "<<db(high.alias/high.fundamental)<<" dBc\n";
 }
 std::cout<<"PASS R035 warmth, harmonic strength, high tone alias, stereo symmetry, gates and parallel/makeup invariance\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
