#include "../DSP/Engine.h"
#include <iostream>
#include <stdexcept>
#include <memory>
using namespace mb4;
static void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Result {double center=0,edge=0,far=0,gr=0,band=0;};
static Result measure(Settings s,double rate,double trigger=0.4,bool connected=true,double scHz=80.){
 auto e=std::make_unique<Engine>();e->reset(rate);e->set(s);double si[3]{},co[3]{};const double hz[]={580.,650.,1500.};const int n=int(rate*1.5),start=int(rate*.9);
 for(int i=0;i<n;++i){double t=i/rate,x=0.;for(double f:hz)x+=.06*std::sin(2*pi*f*t);double sc=trigger*std::sin(2*pi*scHz*t);auto y=e->tick(x,-x,sc,-sc,connected);check(std::isfinite(y[0])&&std::abs(y[0]+y[1])<1e-9,"finite linked stereo output");if(i>=start)for(int j=0;j<3;++j){si[j]+=y[0]*std::sin(2*pi*hz[j]*t);co[j]+=y[0]*std::cos(2*pi*hz[j]*t);}}
 return {std::hypot(si[0],co[0]),std::hypot(si[1],co[1]),std::hypot(si[2],co[2]),e->focusReduction(1),e->effectiveReduction(1)};
}
int main(){try{
 for(double rate:{44100.,48000.,96000.,192000.}){
  Settings s;s.count=4;auto& v=s.band[1];v.source=ExternalBand;v.spectral=true;v.ratio=1.;v.range=0.;v.threshold=0.;v.focus=true;v.manualFocus=true;v.focusHz=580.;v.focusQ=2.;v.focusThreshold=-48.;v.focusRatio=8.;v.attack=5.;v.release=80.;v.focusDepth=0.;v.focusWidth=.6;v.focusFlat=true;
  auto dry=measure(s,rate);v.focusDepth=24.;auto mid=measure(s,rate);v.focusDepth=60.;auto deep=measure(s,rate);v.focusDepth=120.;auto max=measure(s,rate);
  double md=db(mid.center/dry.center),dd=db(deep.center/dry.center),xd=db(max.center/dry.center);
  std::cout<<rate<<" Hz depth 24/60/120 actual center: "<<md<<" / "<<dd<<" / "<<xd<<" dB; 60 dB neighboring tone: "<<db(deep.edge/dry.edge)<<" dB\n";
  check(md<-23.5&&md>-24.5,"manual 24 dB target");check(dd<-58.,"manual depth beyond conventional curve ceiling");check(xd<-100.,"manual full depth");check(db(deep.edge/dry.edge)<-45.,"wide focus also cuts neighboring frequency");
  v.focusDepth=60.;auto weak=measure(s,rate,.01),silent=measure(s,rate,0.),disconnected=measure(s,rate,.4,false);
  check(weak.gr< -5.&&weak.gr> -55.,"manual focus reacts progressively to weak sidechain");check(std::abs(silent.center/dry.center-1.)<1e-6&&std::abs(disconnected.center/dry.center-1.)<1e-6,"no trigger releases manual focus");
  v.focusRatio=1.;auto neutral=measure(s,rate);check(std::abs(neutral.gr)<1e-7,"independent focus ratio unity");v.focusRatio=8.;
  v.spectral=false;v.source=ExternalFull;auto full=measure(s,rate);check(std::abs(full.gr-deep.gr)<1e-6&&db(full.center/dry.center)<-58.,"full band detector retains manual cut");
  v.source=InternalFull;auto internal=measure(s,rate,0.,false);check(internal.gr<-59.9,"manual internal focus responds to main audio");
  v.source=ExternalBand;v.spectral=true;v.ratio=5.;v.range=12.;v.threshold=-42.;auto combined=measure(s,rate,.4,true,580.);v.focus=false;auto spectralOnly=measure(s,rate,.4,true,580.);check(std::abs(combined.band-spectralOnly.band)<1e-10,"manual focus leaves ordinary spectral detector and reduction unchanged");check(db(combined.center/spectralOnly.center)<-55.,"independent manual cut stacks on spectral compression");
  // A maximum-depth pulse train must release, stay finite and avoid runaway
  // gain with bell, rounded and flat-bottom filters at short time constants.
  for(int shape=0;shape<3;++shape){auto e=std::make_unique<Engine>();e->reset(rate);Settings k;k.count=1;auto& f=k.band[0];f.source=ExternalFull;f.ratio=1.;f.range=0.;f.focus=true;f.manualFocus=true;f.focusHz=580.;f.focusQ=.35;f.focusDepth=120.;f.focusWidth=shape==0?0.:2.;f.focusFlat=shape==2;f.attack=.1;f.release=5.;f.focusThreshold=-48.;f.focusRatio=20.;e->set(k);double peak=0.,minGR=0.,released=0.;
    for(int i=0;i<int(rate*2);++i){const double t=i/rate,x=.1*std::sin(2*pi*580*t)+.07*std::sin(2*pi*300*t)+.05*std::sin(2*pi*1500*t),sc=(t<1.5&&std::fmod(t,.2)<.1?.8:0.)*std::sin(2*pi*80*t);auto y=e->tick(x,-x,sc,-sc,true);check(std::isfinite(y[0])&&std::abs(y[0]+y[1])<1e-9,"deep dynamic focus finite linked stereo");peak=std::max(peak,std::abs(y[0]));minGR=std::min(minGR,e->focusReduction(0));if(t>1.95)released=std::min(released,e->focusReduction(0));}
    check(peak<.44&&minGR<-100.&&released>-.01,"deep pulse train stable and releases");}
  if(rate==48000.){v.focus=true;v.ratio=1.;v.range=0.;v.threshold=0.;v.focusDepth=60.;v.autoMakeup=1.;auto rec=measure(s,rate);check(std::abs(db(rec.center/deep.center))<.1,"recovery does not undo deliberate manual focus");v.autoMakeup=0.;v.mix=0.;auto bypass=measure(s,rate);check(std::abs(db(bypass.center/dry.center))<.01,"band dry removes manual cut");v.mix=1.;s.masterMix=0.;auto masterDry=measure(s,rate);check(std::abs(db(masterDry.center/dry.center))<.01,"master dry removes manual cut");}
 }
 std::cout<<"PASS R053 independent dynamic focus, all sources, depth, width, trigger, spectral stacking and recovery isolation\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
