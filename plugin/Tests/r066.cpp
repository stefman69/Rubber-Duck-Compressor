#include "../DSP/Learn.h"
#include <iostream>
#include <stdexcept>
#include <memory>
using namespace mb4;
static void check(bool v,const char* msg){if(!v)throw std::runtime_error(msg);}
struct Result {double gain,gr;};
static Result render(double rate, double amount, int mode){
  auto a=std::make_unique<Engine>(), b=std::make_unique<Engine>();
  Settings s;s.count=1;auto& v=s.band[0];v.source=mode>=2?ExternalFull:InternalFull;
  v.threshold=mode==1?-55.:-32.;v.ratio=mode==0?1.:8.;v.range=18.;v.attack=5.;v.release=100.;v.knee=0.;
  // Quiet main input never has a preceding loud reference, exposing R065's
  // silent upper control. Active auxiliary can be below threshold or loud.
  a->reset(rate);b->reset(rate);b->set(s);v.detail=amount;a->set(s);
  double p=0,q=0,gr=0;for(int n=0;n<int(rate*3);++n){double t=n/rate,x=.025*std::sin(2*pi*230*t),aux=mode==2?.001*std::sin(2*pi*80*t):mode==3?.5*std::sin(2*pi*80*t):0.;auto y=a->tick(x,-x,aux,-aux,mode>=2),z=b->tick(x,-x,aux,-aux,mode>=2);check(std::isfinite(y[0])&&std::abs(y[0]+y[1])<1e-12,"finite stereo-linked detail");if(t>2.){p+=y[0]*y[0];q+=z[0]*z[0];gr=std::min(gr,a->effectiveReduction(0));}}
  return {10.*std::log10(p/q),gr};
}
int main(){try{
 for(double rate:{44100.,48000.,96000.,192000.}){
  auto off=render(rate,0,0),half=render(rate,.5,0),full=render(rate,1,0),down=render(rate,1,1),idle=render(rate,1,2),active=render(rate,1,3);
  check(std::abs(off.gain)<1e-10&&half.gain>=0.&&full.gain>3.&&full.gain<=24.001&&full.gain>half.gain+2.,"Detail knob useful even on sustained quiet material");
  check(down.gr<-3.&&down.gain>3.,"ordinary compression does not disable Detail");
  check(idle.gain>3.&&std::abs(active.gain)<.01&&active.gr<-3.,"active but non-ducking auxiliary does not suppress Detail; actual attenuation protected");
  std::cout<<rate<<" Hz steady quiet: "<<half.gain<<" / "<<full.gain<<" dB; downward + detail: "<<down.gain<<" dB (GR "<<down.gr<<"); non-ducking aux: "<<idle.gain<<" dB; ducking aux: "<<active.gain<<" dB\n";
 }
 GuessBand main;main.selected=true;main.source=InternalFull;main.character.kind=SignalKind::MidrangePhrases;check(externalDetailRecommendation(main,Strength::Moderate)>0.&&externalDetailRecommendation(main,Strength::Moderate)<detailRecommendation(main,Strength::Moderate),"conservative sidechain Detail recommendation uses measured main");main.selected=false;check(externalDetailRecommendation(main,Strength::Heavy)==0.,"no invented material");
 std::cout<<"PASS R066 upward compression range and external isolation\n";
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
