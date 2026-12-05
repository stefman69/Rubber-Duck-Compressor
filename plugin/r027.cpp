#include "../DSP/Engine.h"
#include <iostream>
#include <stdexcept>
#include <memory>
using namespace mb4;
void check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
struct Result{std::array<double,4> a{};double focus=0,band=0;};
Result render(double rate,Settings s,double triggerHz=60,bool connected=true){
 auto e=std::make_unique<Engine>();e->reset(rate);e->set(s);constexpr std::array<double,4> hz{30,60,75,250};std::array<double,4> sn{},cs{};int n=int(rate*2);
 for(int i=0;i<n;++i){double t=i/rate,x=0;for(double f:hz)x+=.08*std::sin(2*pi*f*t);double sc=.5*std::sin(2*pi*triggerHz*t);auto y=e->tick(x,x,sc,sc,connected);check(std::isfinite(y[0])&&std::abs(y[0])<4,"finite spectral output");if(i<n/2)continue;for(int j=0;j<4;++j){double w=2*pi*hz[j]*t;sn[j]+=y[0]*std::sin(w);cs[j]+=y[0]*std::cos(w);}}
 Result r;for(int j=0;j<4;++j)r.a[j]=std::hypot(sn[j],cs[j])*2/(n-n/2);r.focus=e->focusReduction(0);r.band=e->effectiveReduction(0);return r;}
double cut(const Result& a,const Result& b,int i){return db(a.a[i]/b.a[i]);}
int main(){try{for(double rate:{44100.,48000.,96000.,192000.}){
 Settings p;p.count=1;auto& b=p.band[0];b.source=ExternalBand;b.threshold=-30;b.ratio=8;b.range=24;b.attack=5;b.release=80;b.knee=0;
 auto neutral=p;neutral.band[0].ratio=1;auto ref=render(rate,neutral),whole=render(rate,p);b.spectral=true;auto local=render(rate,p);
 check(cut(local,ref,1)<-9&&cut(local,ref,0)>-2&&cut(local,ref,3)>-.3,"spectral conflict and remote preservation");check(cut(whole,ref,0)<-10&&cut(whole,ref,3)<-10,"whole band broad");auto shifted=render(rate,p,75);check(cut(shifted,ref,2)<-9&&cut(shifted,ref,0)>-2,"spectral follows new peak");
 for(int gate=0;gate<7;++gate){auto off=p;switch(gate){case 0:off.band[0].threshold=0;break;case 1:off.band[0].ratio=1;break;case 2:off.band[0].range=0;break;case 3:off.masterMix=0;break;case 4:off.band[0].mix=0;break;case 5:off.band[0].bypass=true;break;}check(std::abs(cut(render(rate,off,60,gate!=6),ref,1))<.01,"spectral gate unity");}
 for(int mode=0;mode<3;++mode){Settings a=p;auto& v=a.band[0];v.source=mode==0?InternalBand:ExternalBand;v.spectral=mode!=1;v.threshold=0;v.ratio=1;v.focusHz=60;v.focusQ=6;v.focusThreshold=-90;v.focusRatio=12;v.focusDepth=18;v.focusWidth=0;v.attack=1;v.release=80;v.knee=0;v.rms=true;bool conn=mode!=0;
 auto before=render(rate,a,60,conn);v.focus=true;auto after=render(rate,a,60,conn);check(cut(after,before,1)<-16&&cut(after,before,1)>-20,"manual focus all modes");check(std::abs(after.band)<.001&&after.focus<-17,"base off focus on");check(cut(after,before,3)>-.05,"remote retained");if(mode==0)check(std::abs(cut(render(rate,a,250,true),after,1))<.01,"internal ignores unused aux");else check(std::abs(cut(render(rate,a,60,false),before,1))<.01,"external disconnect releases");
 v.threshold=-30;v.ratio=4;auto both=render(rate,a,60,conn);v.focus=false;auto base=render(rate,a,60,conn);check(cut(both,base,1)<-12,"manual stacks on compression");std::cout<<rate<<" mode "<<mode<<" manual "<<cut(after,before,1)<<" dB stacked "<<cut(both,base,1)<<" dB\n";
 }
 std::cout<<rate<<" Hz spectral 30/60/75/250 "<<cut(local,ref,0)<<" / "<<cut(local,ref,1)<<" / "<<cut(local,ref,2)<<" / "<<cut(local,ref,3)<<" dB; whole 30/60 "<<cut(whole,ref,0)<<" / "<<cut(whole,ref,1)<<" dB\n";
 {auto e=std::make_unique<Engine>();e->reset(rate);Settings s;s.count=1;auto& v=s.band[0];v.spectral=true;v.source=InternalFull;v.threshold=-20;v.ratio=4;v.knee=0;v.rms=true;v.attack=3;v.release=40;e->set(s);double q1=0,loud=0,q2=0;for(int i=0;i<int(rate*3);++i){double t=i/rate,am=t>=1&&t<2?.5:.025,x=am*std::sin(2*pi*1000*t);auto y=e->tick(x,x,.99,.99,false);if(t>.75&&t<1)q1+=y[0]*y[0];if(t>1.75&&t<2)loud+=y[0]*y[0];if(t>2.75)q2+=y[0]*y[0];}double target=curve(db(.5/std::sqrt(2.)),-20,4,0,24),actual=10*std::log10(loud/q1)-20*std::log10(.5/.025);check(std::abs(actual-target)<.25&&std::abs(10*std::log10(q2/q1))<.05,"internal threshold law and quiet recovery");std::cout<<"internal "<<actual<<" dB expected "<<target<<" dB\n";}
 }
 for(int n:{2,3,4}){Settings p;p.count=n;auto& b=p.band[0];b.source=ExternalBand;b.spectral=true;b.threshold=-30;b.ratio=8;b.knee=0;auto ref=p;ref.band[0].ratio=1;auto a=render(48000,p),r=render(48000,ref);check(cut(a,r,1)<-8&&cut(a,r,0)>-2&&cut(a,r,3)>-.5,"all crossover topologies");}
 std::cout<<"PASS R027 three modes and manual focus at four sample rates\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
