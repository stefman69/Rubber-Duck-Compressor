#include "../DSP/Engine.h"
#include <iostream>
#include <stdexcept>
#include <random>
#include <iomanip>
#include <memory>
using namespace mb4;
void check(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
void near(double a,double b,double tol,const char* what){if(std::abs(a-b)>tol||!std::isfinite(a)){std::cerr<<what<<": "<<a<<" expected "<<b<<"\n";throw std::runtime_error(what);}}
int main(){try{
  std::cout<<std::fixed<<std::setprecision(6);
  near(curve(0,-20,4,0,60),-15,1e-9,"ratio");near(curve(-20,-20,4,8,60),-.75,1e-9,"knee");near(curve(0,-20,4,0,5),-5,1e-9,"range");std::cout<<"PASS static curve, soft knee, range\n";
  double worst=0;int points=0;
  for(double rate:{44100.,48000.,96000.,192000.})for(auto cross:{std::array<double,3>{120,800,4000},std::array<double,3>{40,330,16000},std::array<double,3>{300,2000,2200}})for(double hz:{20.,40.,80.,120.,300.,330.,800.,2000.,2200.,4000.,10000.,16000.,20000.}){
    Engine e;Settings p;p.cross=cross;e.reset(rate);e.set(p);double a=0,b=0;int n=int(rate*.5);
    for(int i=0;i<n;++i){double x=.4*std::sin(2*pi*hz*i/rate);auto y=e.tick(x,x,0,0,false);if(i>=n/2){a+=x*x;b+=y[0]*y[0];near(y[0],y[1],1e-12,"stereo symmetry");}}
    double error=std::abs(10*std::log10(b/a));worst=std::max(worst,error);++points;
  }
  check(worst<.1,"flat crossover magnitude");std::cout<<"PASS crossover magnitude "<<points<<" measurements; worst dB="<<worst<<"\n";
  Engine e;Settings p;e.reset(48000);auto& low=p.band[0];low.source=ExternalFull;low.threshold=-20;low.ratio=4;low.knee=0;low.attack=10;low.release=100;e.set(p);
  // R059 changed the external envelope from fixed poles to program-dependent
  // attack/release. Independently integrate the documented adaptive recurrence
  // and keep the exact engine-vs-reference check, including disconnect behavior.
  double expected=0.,history=0.;auto oracle=[&](double target){
    const double activity=std::clamp(-target,0.,1.);
    history=activity+(history-activity)*std::exp(-1./(48000.*(activity>history?.100:.220)));
    const double a=std::exp(-1./(48000.*.010)),b=std::exp(-1./(48000.*.0125));
    const double fast=std::exp(-1./(48000.*.065)),slow=std::exp(-1./(48000.*.145));
    const double t=target<expected?a+(b-a)*history:fast+(slow-fast)*history;
    expected=target+t*(expected-target);
  };
  for(int i=0;i<480;++i){e.tick(0,0,1,1,true);oracle(-15.);}near(e.reduction(0),expected,1e-8,"adaptive attack 10ms");
  for(int i=0;i<48000;++i){oracle(-15.);auto y=e.tick(0,0,1,1,true);near(y[0],0,1e-15,"no sidechain leakage");near(y[1],0,1e-15,"no sidechain leakage R");}
  near(e.reduction(0),-15,1e-7,"steady gain");for(int b=1;b<4;++b)near(e.reduction(b),0,1e-12,"band isolation");
  history=0.;for(int i=0;i<4800;++i){e.tick(0,0,1,1,false);oracle(0.);}near(e.reduction(0),expected,1e-8,"adaptive release disconnected");std::cout<<"PASS adaptive 10ms attack, nominal 100ms release, -15dB external gain, isolation, no leakage\n";
  e.reset(48000);low.source=ExternalBand;low.rms=true;low.attack=1;e.set(p);for(int i=0;i<48000;++i){double x=.8*std::sin(2*pi*50*i/48000.);e.tick(.2,.1,x,x,true);}double lowReduction=e.reduction(0);check(lowReduction<-8,"external band low trigger");
  for(int i=0;i<96000;++i){double x=.8*std::sin(2*pi*8000*i/48000.);e.tick(.2,.1,x,x,true);}near(e.reduction(0),0,.001,"high frequency rejected by low detector");std::cout<<"PASS frequency selective external RMS detector; 50Hz GR="<<lowReduction<<" dB\n";
  e.reset(48000);p=Settings{};p.band[0].source=ExternalFull;p.band[0].ratio=4;p.band[0].threshold=-20;p.band[0].knee=0;p.band[0].bypass=true;Engine ref;ref.reset(48000);ref.set(Settings{});e.set(p);for(int i=0;i<24000;++i){double x=.3*std::sin(2*pi*50*i/48000.);auto a=e.tick(x,x,1,1,true);auto b=ref.tick(x,x,0,0,false);near(a[0],b[0],1e-12,"bypass");}std::cout<<"PASS band bypass preserves crossover reconstruction\n";
  p=Settings{};p.band[0].ratio=4;p.band[0].source=ExternalFull;p.band[0].threshold=-20;p.band[0].knee=0;p.band[0].mix=.5;for(int b=1;b<4;++b)p.band[b].bypass=true;p.band[0].solo=true;Settings dry=p;dry.band[0].mix=0;e.reset(48000);ref.reset(48000);e.set(p);ref.set(dry);double a=0,b=0;for(int i=0;i<48000;++i){double x=.3*std::sin(2*pi*50*i/48000.);auto y=e.tick(x,x,1,1,true),z=ref.tick(x,x,1,1,true);if(i>24000){a+=y[0]*y[0];b+=z[0]*z[0];}}near(std::sqrt(a/b),.5+.5*amp(-15),.00001,"linear mix");std::cout<<"PASS solo and 50 percent amplitude-domain wet/dry\n";
  // Sample-by-sample reference proves phase alignment and post-mix gain.
  for(double rate:{44100.,48000.,96000.,192000.}){
    Settings wet; for(int j=0;j<4;++j){auto& v=wet.band[j];v.source=ExternalFull;v.ratio=2+j;v.threshold=-30+j*3;v.knee=3;v.makeup=2+j;v.mix=.3+j*.2;}
    Settings zero=wet;zero.masterMix=0;Settings clean=wet;for(auto& v:clean.band){v.ratio=1;v.makeup=0;}
    Settings half=wet;half.masterMix=.5;Settings trimmed=half;trimmed.output=-6;
    auto ww=std::make_unique<Engine>(),zz=std::make_unique<Engine>(),cc=std::make_unique<Engine>(),hh=std::make_unique<Engine>(),tt=std::make_unique<Engine>();
    auto& w=*ww;auto& z=*zz;auto& c=*cc;auto& h=*hh;auto& t=*tt;for(auto* q:{&w,&z,&c,&h,&t})q->reset(rate);
    w.set(wet);z.set(zero);c.set(clean);h.set(half);t.set(trimmed);
    for(int i=0;i<int(rate*.15);++i){double l=.25*std::sin(2*pi*120*i/rate)+.2*std::sin(2*pi*3000*i/rate),r=.21*std::sin(2*pi*800*i/rate);double sc=.8*std::sin(2*pi*70*i/rate);
      auto a=w.tick(l,r,sc,sc,true),b=z.tick(l,r,sc,sc,true),d=c.tick(l,r,sc,sc,true),m=h.tick(l,r,sc,sc,true),g=t.tick(l,r,sc,sc,true);
      for(int ch=0;ch<2;++ch){near(b[ch],d[ch],1e-12,"master 0% excludes all dynamics and makeup");near(m[ch],.5*(a[ch]+b[ch]),1e-12,"master 50% phase aligned");near(g[ch],m[ch]*amp(-6),1e-12,"post-mix output trim");}
    }
    Settings target=zero;target.masterMix=1;target.output=6;z.set(target);
    for(int i=0;i<int(rate*.1);++i){double l=.2*std::sin(2*pi*400*i/rate),r=.1*std::sin(2*pi*5000*i/rate);auto a=w.tick(l,r,1,1,true),b=c.tick(l,r,1,1,true),m=z.tick(l,r,1,1,true);double progress=1-std::pow(pole(10,rate),i+1);for(int ch=0;ch<2;++ch)near(m[ch],(b[ch]+progress*(a[ch]-b[ch]))*amp(6*progress),1e-10,"smoothed master automation");}
  }
  std::cout<<"PASS master 0/50/100 percent mix, phase alignment, +/- output trim, and 10ms automation smoothing at four sample rates\n";
  p=Settings{};p.masterMix=0;p.band[2].solo=true;p.band[2].makeup=12;p.band[2].ratio=8;Settings soloDry=p;soloDry.masterMix=1;soloDry.band[2].mix=0;e.reset(48000);ref.reset(48000);e.set(p);ref.set(soloDry);
  for(int i=0;i<4800;++i){double x=.3*std::sin(2*pi*1500*i/48000.);auto y=e.tick(x,x,0,0,false),z=ref.tick(x,x,0,0,false);near(y[0],z[0],1e-12,"solo with master dry");}
  std::cout<<"PASS solo audition retained at master 0 percent\n";
  e.reset(48000);p=Settings{};std::mt19937 rng(23);std::uniform_real_distribution<double> noise(-.8,.8);double peak=0;for(int i=0;i<240000;++i){if(i%137==0){p.cross=(i%2)?std::array<double,3>{40,330,2200}:std::array<double,3>{300,2000,16000};p.band[0].ratio=10;p.band[0].source=ExternalFull;p.band[0].attack=.1;e.set(p);}auto y=e.tick(noise(rng),noise(rng),noise(rng),noise(rng),i%2000<1000);for(auto v:y){check(std::isfinite(v),"nonfinite");peak=std::max(peak,std::abs(v));}}check(peak<10,"automation unstable");std::cout<<"PASS randomized signal, crossover and sidechain switching; peak="<<peak<<"\n";
  std::cout<<"PASS ALL DSP TESTS\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}
