#include "../DSP/Engine.h"
#include <memory>
#include <iostream>
#include <stdexcept>
using namespace mb4;
static void check(bool c,const char* msg){if(!c)throw std::runtime_error(msg);}
static Settings settings(int response){Settings s;s.count=1;s.dynamicsResponse=response;auto& b=s.band[0];b.source=InternalFull;b.spectral=false;b.threshold=-24.;b.ratio=8.;b.knee=3.;b.range=18.;b.attack=.3;b.release=100.;return s;}
static double recovery(double sr,double hold){auto e=std::make_unique<Engine>();e->reset(sr);e->set(settings(FetResponse));for(int n=0;n<int(sr*hold);++n)e->tick(.5,-.5,0,0,false);const double initial=e->reduction(0);for(int n=0;n<int(sr*.080);++n)e->tick(0,0,0,0,false);return e->reduction(0)/initial;}
int main(){try{
 // At equilibrium the detector law must not change the learned ratio, knee or range.
 for(double r:{1.,2.,4.,8.,20.})for(double k:{0.,1.,6.,24.})for(double range:{0.,1.,8.,64.})for(double l=-90.;l<=12.;l+=.125){double ref=curve(l,-24.,r,k,range);check(std::abs(fetFeedbackTarget(l,ref,-24.,r,k,range)-ref)<1e-9,"feedback law preserves static calibration");}
 for(double sr:{44100.,48000.,96000.,192000.}){
   auto e=std::make_unique<Engine>();e->reset(sr);auto s=settings(FetResponse);e->set(s);
   for(double l:{-36.,-24.,-20.,-10.,0.}){double x=amp(l);for(int n=0;n<int(sr*.9);++n){auto y=e->tick(x,-x,0,0,false);check(std::isfinite(y[0])&&std::abs(y[0]+y[1])<1e-12,"finite linked stereo");}check(std::abs(e->reduction(0)-curve(l,-24.,8.,3.,18.))<.06,"rendered static curve");}
   const double shortTail=recovery(sr,.015),longTail=recovery(sr,.5);check(longTail>shortTail+.06,"FET duration-dependent recovery");
   auto a=std::make_unique<Engine>(),b=std::make_unique<Engine>();a->reset(sr);b->reset(sr);s.band[0].source=ExternalFull;a->set(s);s.dynamicsResponse=StandardResponse;b->set(s);for(int n=0;n<int(sr*.1);++n){double x=.3*std::sin(2*pi*440*n/sr),sc=.5*std::sin(2*pi*80*n/sr);check(a->tick(x,-x,sc,-sc,true)==b->tick(x,-x,sc,-sc,true),"external route unaffected");}
   std::cout<<sr<<" Hz: short recovery fraction "<<shortTail<<", long "<<longTail<<'\n';
 }
 std::cout<<"PASS R075 FET feedback law and program-dependent recovery\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
