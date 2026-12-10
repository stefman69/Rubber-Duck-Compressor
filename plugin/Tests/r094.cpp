#include "../DSP/Learn.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
static void check(bool ok,const char* m){if(!ok)throw std::runtime_error(m);}
struct Result{double cut,gr;};
static Result run(Settings s,double rate,double trigger,double hz,bool connected=true){
 auto e=std::make_unique<Engine>();e->reset(rate);e->set(s);double re=0.,im=0.;int n=0;
 for(int i=0;i<int(rate*1.4);++i){double t=i/rate,x=.15*std::sin(2*pi*580*t)+.06*std::sin(2*pi*1500*t),sc=trigger*std::sin(2*pi*hz*t);auto y=e->tick(x,-x,sc,-sc,connected);check(std::isfinite(y[0])&&std::abs(y[0]+y[1])<1e-9,"finite linked stereo");if(t>=1.){re+=y[0]*std::cos(2*pi*580*t);im+=y[0]*std::sin(2*pi*580*t);++n;}}
 return {db(2.*std::hypot(re,im)/n/.15),e->focusReduction(0)};
}
// One continuous render: collision attenuation must follow the live trigger,
// not persist between hits or when the sidechain route is disconnected.
static void liveCollision(double rate){
 Settings s;s.count=1;auto& b=s.band[0];b.source=ExternalBand;b.spectral=true;b.threshold=-32.;b.ratio=8.;b.knee=0.;b.range=18.;b.attack=8.;b.release=70.;
 auto e=std::make_unique<Engine>();e->reset(rate);e->set(s);std::array<double,6> local{},remote{};
 for(int phase=0;phase<6;++phase){double re[2]{},im[2]{};int count=0;
  for(int i=0;i<int(rate*1.5);++i){const double t=i/rate,a=2*pi*580*t,z=2*pi*1500*t,x=.15*std::sin(a)+.06*std::sin(z);const double trigger=phase==1?.5*std::sin(2*pi*80*t):(phase==2||phase==4||phase==5?.5*std::sin(a):0.);
   auto y=e->tick(x,-x,trigger,-trigger,phase!=5);check(std::isfinite(y[0])&&std::abs(y[0]+y[1])<1e-9,"live transition finite stereo");if(t>=1.){re[0]+=y[0]*std::cos(a);im[0]+=y[0]*std::sin(a);re[1]+=y[0]*std::cos(z);im[1]+=y[0]*std::sin(z);++count;}}
  local[phase]=db(2.*std::hypot(re[0],im[0])/count/.15);remote[phase]=db(2.*std::hypot(re[1],im[1])/count/.06);
 }
 check(std::abs(local[0])<.1&&std::abs(local[1])<.5,"silent or non-colliding trigger leaves local signal intact");check(local[2]<-5.&&local[4]<-5.,"collision engages and re-engages live spectral attenuation");check(std::abs(local[3])<.2&&std::abs(local[5])<.2,"live cut releases after silence and disconnect");for(double v:remote)check(std::abs(v)<1.5,"distant spectral content retained throughout transitions");
 std::cout<<rate<<" Hz live spectral collision: idle "<<local[0]<<", off-frequency "<<local[1]<<", hit "<<local[2]<<", release "<<local[3]<<", next hit "<<local[4]<<", disconnect "<<local[5]<<" dB\n";
}
// A dormant external bank must remain neutral, then respond when enabled,
// release on disconnection, and respond to a new collision after reconnect.
static void dormantExternal(double rate){
 Settings s;s.count=1;auto& b=s.band[0];b.source=ExternalBand;b.spectral=true;b.threshold=-32.;b.ratio=1.;b.range=18.;b.attack=8.;b.release=70.;
 auto e=std::make_unique<Engine>();e->reset(rate);e->set(s);
 std::array<double,5> levels{};for(int phase=0;phase<5;++phase){b.ratio=phase==0||phase==4?1.:8.;e->set(s);double re=0.,im=0.;int count=0;
   for(int i=0;i<int(rate*1.3);++i){const double t=i/rate,a=2*pi*580*t,x=.15*std::sin(a),sc=.5*std::sin(a);auto y=e->tick(x,-x,sc,-sc,phase!=2);check(std::isfinite(y[0])&&std::abs(y[0]+y[1])<1e-9,"dormant transition stereo");if(t>=1.){re+=y[0]*std::cos(a);im+=y[0]*std::sin(a);++count;}}
   levels[phase]=db(2.*std::hypot(re,im)/count/.15);}
 check(std::abs(levels[0])<.1&&std::abs(levels[2])<.2&&std::abs(levels[4])<.2,"neutral/disconnected bank returns to unity");check(levels[1]<-5.&&levels[3]<-5.,"bank wakes on active ratio and reconnect");
 std::cout<<rate<<" Hz R096 dormant ratio / enabled / disconnected / reconnect / neutral "<<levels[0]<<" / "<<levels[1]<<" / "<<levels[2]<<" / "<<levels[3]<<" / "<<levels[4]<<" dB\n";
}
int main(){try{
 for(double rate:{44100.,48000.,96000.,192000.})dormantExternal(rate);
 for(double rate:{44100.,48000.,96000.,192000.})liveCollision(rate);
 for(double rate:{44100.,48000.,96000.,192000.}){
  Settings s;s.count=1;auto& b=s.band[0];b.source=ExternalBand;b.spectral=true;b.threshold=-32.;b.ratio=6.;b.knee=0.;b.range=18.;b.attack=8.;b.release=70.;b.focus=true;b.manualFocus=true;b.focusHz=580.;b.focusQ=6.;b.focusDepth=12.;b.focusThreshold=-24.;b.focusRatio=8.;
  auto silent=run(s,rate,0.,80.),quiet=run(s,rate,.001,580.),absent=run(s,rate,.5,80.,false),off=run(s,rate,.5,80.),overlap=run(s,rate,.5,580.);
  check(std::abs(silent.gr)<.001&&std::abs(quiet.gr)<.001&&std::abs(absent.gr)<.001,"zero focus reduction on silent, subthreshold or disconnected trigger");
  check(std::abs(silent.cut)<.01&&std::abs(quiet.cut)<.01&&std::abs(absent.cut)<.01,"no static cut in sidechain mode");
  check(off.gr<-3.&&off.gr>-8.&&overlap.gr<-11.,"full-source nudge and stronger local collision");
  b.focus=false;auto offBase=run(s,rate,.5,80.),overlapBase=run(s,rate,.5,580.);check(off.cut<offBase.cut-3.&&overlap.cut<overlapBase.cut-8.,"focus adds real local attenuation");
  b.focus=true;b.manualFocus=false;b.focusDepth=2.;auto autoSilent=run(s,rate,0.,80.),autoOff=run(s,rate,.5,80.),autoOverlap=run(s,rate,.5,580.);check(std::abs(autoSilent.gr)<.001&&autoOverlap.gr<-1.5&&autoOverlap.gr>=-2.01,"learned focus small and only triggered");
  b.fixedFocus=true;b.source=InternalBand;b.spectral=false;b.ratio=1.;b.range=0.;b.focusDepth=12.;auto eq=run(s,rate,0.,80.,false);check(eq.gr<-11.9&&eq.cut<-11.,"internal manual EQ works without trigger");
  std::cout<<rate<<" Hz hybrid silent/quiet/off-frequency/collision focus GR "<<silent.gr<<" / "<<quiet.gr<<" / "<<off.gr<<" / "<<overlap.gr<<" dB; learned off/collision "<<autoOff.gr<<" / "<<autoOverlap.gr<<"; EQ "<<eq.cut<<std::endl;
 }
 for(int i=0;i<compressionStyleCount;++i){auto f=compressionFlavor(i);auto b=manualStyleReference(f);check(b.ratio>1.&&b.range>0.&&b.threshold<0.&&b.spectral==prefersInternalPeaks(f),"usable manual model reference");}
 for(int i=0;i<5;++i){FocusPlan p{};p[0].hz=580.;p[0].depth=60.;lightAutomaticFocus(p,Strength(i));check(std::abs(p[0].depth-45.)<1e-9,"75 percent of previous learned focus proposal");}
 std::cout<<"PASS R094 triggered hybrid focus, internal EQ, and model references\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
