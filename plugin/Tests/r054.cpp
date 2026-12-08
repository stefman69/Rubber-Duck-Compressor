#include "../DSP/Engine.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
static void check(bool b,const char* why){if(!b)throw std::runtime_error(why);}
struct Result {double center,edge,far,gr,band;};
static Result measure(Settings s,double rate,double trigger,bool connected){
 auto e=std::make_unique<Engine>();e->reset(rate);e->set(s);const double hz[]={580.,650.,1500.};double si[3]{},co[3]{};int n=int(rate*.8),start=int(rate*.5);
 for(int i=0;i<n;++i){double t=i/rate,x=0.;for(double f:hz)x+=.06*std::sin(2*pi*f*t);const double sc=trigger*std::sin(2*pi*80*t);auto y=e->tick(x,-x,sc,-sc,connected);check(std::isfinite(y[0])&&std::abs(y[0]+y[1])<1e-9,"finite linked output");if(i>=start)for(int j=0;j<3;++j){si[j]+=y[0]*std::sin(2*pi*hz[j]*t);co[j]+=y[0]*std::cos(2*pi*hz[j]*t);}}
 return {std::hypot(si[0],co[0]),std::hypot(si[1],co[1]),std::hypot(si[2],co[2]),e->focusReduction(1),e->effectiveReduction(1)};
}
int main(int argc,char** argv){try{double rate=argc>1?std::stod(argv[1]):48000.;Settings s;s.count=4;auto& b=s.band[1];b.source=ExternalBand;b.spectral=true;b.ratio=1.;b.range=0.;b.focusHz=580.;b.focusQ=2.;b.focusDepth=60.;b.focusWidth=.6;b.focusFlat=true;b.focusThreshold=-48.;b.focusRatio=8.;b.attack=5.;b.release=80.;
 const auto dry=measure(s,rate,0.,false);b.focus=true;b.fixedFocus=true;const auto fixed=measure(s,rate,0.,false),triggered=measure(s,rate,.4,true);
 check(db(fixed.center/dry.center)<-58.,"fixed depth without sidechain");check(db(fixed.edge/dry.edge)<-45.,"fixed wide shape");check(std::abs(db(fixed.center/triggered.center))<.001,"fixed cut independent of sidechain");check(std::abs(fixed.gr+60.)<.001,"fixed attenuation metered");
 b.focusRatio=1.;b.focusThreshold=0.;auto ratio=measure(s,rate,.4,true);check(std::abs(db(ratio.center/fixed.center))<.001,"fixed cut ignores focus threshold/ratio");b.source=InternalFull;auto internal=measure(s,rate,0.,false);check(std::abs(db(internal.center/fixed.center))<.001,"fixed cut works internal");
 b.autoMakeup=1.;auto rec=measure(s,rate,0.,false);check(std::abs(db(rec.center/fixed.center))<.01,"recovery does not undo fixed cut");b.autoMakeup=0.;b.mix=0.;auto dryBand=measure(s,rate,0.,false);check(std::abs(db(dryBand.center/dry.center))<.01,"band mix respected");b.mix=1.;s.masterMix=0.;auto masterDry=measure(s,rate,0.,false);check(std::abs(db(masterDry.center/dry.center))<.01,"master mix respected");s.masterMix=1.;b.bypass=true;auto bypass=measure(s,rate,0.,false);check(std::abs(db(bypass.center/dry.center))<.01,"bypass respected");b.bypass=false;
 b.source=ExternalBand;b.focusThreshold=-48.;b.focusRatio=8.;b.fixedFocus=false;b.manualFocus=true;auto dynamic=measure(s,rate,.4,true),silent=measure(s,rate,0.,true);check(db(dynamic.center/dry.center)<-58.&&std::abs(db(silent.center/dry.center))<.01,"dynamic mode responds and releases");
 auto e=std::make_unique<Engine>();e->reset(rate);e->set(s);double peak=0.;for(int i=0;i<int(rate*1.5);++i){double t=i/rate;if(i==int(rate*.25)){b.fixedFocus=true;b.focusDepth=120.;e->set(s);}if(i==int(rate*.75)){b.fixedFocus=false;e->set(s);}double x=.1*std::sin(2*pi*580*t)+.04*std::sin(2*pi*1500*t);auto y=e->tick(x,-x,0.,0.,true);check(std::isfinite(y[0])&&std::abs(y[0]+y[1])<1e-9,"live switch finite stereo");peak=std::max(peak,std::abs(y[0]));}check(peak<.3&&std::abs(e->focusReduction(1))<.03,"live switch stable, dynamic mode releases");
 std::cout<<rate<<" Hz fixed center "<<db(fixed.center/dry.center)<<" dB, edge "<<db(fixed.edge/dry.edge)<<" dB; dynamic silent "<<db(silent.center/dry.center)<<" dB\nPASS R054 fixed and dynamic focus modes\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
