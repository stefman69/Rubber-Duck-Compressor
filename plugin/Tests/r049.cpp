// Final-output tests, not meter tests. Use the user's visible R048 sidechain
// configuration and a synthetic main/trigger pair (not the original recording).
#include "../DSP/Engine.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
Settings settings(){Settings s;s.count=4;s.cross={217,330,2200};s.output=5.4;for(auto& b:s.band){b.source=ExternalBand;b.spectral=true;b.threshold=-120;b.ratio=1;}auto& b=s.band[0];b.threshold=-46.2;b.ratio=6.6;b.attack=3;b.release=110;b.range=17.6;b.focus=true;b.focusHz=85;b.focusQ=2;b.focusThreshold=-65;b.focusRatio=8;b.focusDepth=24.;s.band[1].range=10.6;return s;}
struct Signal {double main,aux;};
Signal signal(double t){const double ph=std::fmod(t,.5),env=.30+.7*std::exp(-ph/.13);return {env*(.27*std::sin(2*pi*85*t)+.12*std::sin(2*pi*250*t)+.10*std::sin(2*pi*580*t)+.05*std::sin(2*pi*1500*t)+.025*std::sin(2*pi*3200*t)),(.2+.8*std::exp(-ph/.09))*.8*std::sin(2*pi*85*t)};}
struct Result{double level,delta;};
Result compare(double rate,int mask,double amount=1.,bool gate=false){auto a=std::make_unique<Engine>(),b=std::make_unique<Engine>();auto s=settings();if(gate)s.masterMix=0;a->reset(rate);b->reset(rate);a->set(s);for(auto& q:s.band){q.glue=mask&1?3*amount:0;q.autoMakeup=mask&2?amount:0;q.warmth=mask&4?amount:0;}b->set(s);double aa=0,bb=0,dd=0;for(int i=0;i<int(rate*5);++i){double t=i/rate;auto x=signal(t);auto y=a->tick(x.main,-x.main,x.aux,-x.aux,true),z=b->tick(x.main,-x.main,x.aux,-x.aux,true);check(std::isfinite(z[0])&&z[0]==-z[1],"finite symmetric final output");if(t>3){aa+=y[0]*y[0];bb+=z[0]*z[0];dd+=(z[0]-y[0])*(z[0]-y[0]);}}return {10*std::log10(bb/aa),dd/aa};}
int main(int argc,char** argv){try{for(double rate:{44100.,48000.,96000.,192000.}){if(argc>1&&rate!=std::stod(argv[1]))continue;for(int mask:{1,2,4,7}){auto half=compare(rate,mask,.5),full=compare(rate,mask);std::cout<<rate<<" mask "<<mask<<" half/full level "<<half.level<<" / "<<full.level<<" dB; full relative delta "<<10*std::log10(full.delta)<<" dB\n";check(full.delta>.003,"each knob and combination changes final output, not just meters");if(mask!=7)check(full.delta>half.delta,"increasing individual control increases final output difference");if(mask==1)check(full.level< -1.8,"max glue reduces audible-band energy");if(mask==2)check(full.level>.65,"max recovery restores main audio");}check(compare(rate,7,1.,true).delta==0.,"master dry remains exact");
// Glue must not manufacture a recovery boost when the ordinary compressor is idle.
{auto s=settings();s.count=1;s.band[0].source=ExternalFull;s.band[0].ratio=1;s.band[0].focus=false;s.band[0].glue=3;s.band[0].autoMakeup=1;auto e=std::make_unique<Engine>();e->reset(rate);e->set(s);for(int i=0;i<int(rate);++i){double t=i/rate;e->tick(.2*std::sin(2*pi*500*t),.2*std::sin(2*pi*500*t),0,0,false);}check(e->makeupGains()[0]==0.&&e->glueGains()[0]<-2.,"recovery does not undo independent glue");}}
std::cout<<"PASS R049 isolated final-output controls, combined external spectral/focus, dry and glue independence\n";}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
