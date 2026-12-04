#include "../DSP/Engine.h"
#include <iostream>
#include <stdexcept>
#include <memory>
using namespace mb4;
void check(bool c,const char* m){if(!c)throw std::runtime_error(m);}
using Result=std::array<double,7>;
Result render(Settings p,double rate,const Result& hz,const Result& amps){
 auto e=std::make_unique<Engine>();e->reset(rate);e->set(p);Result a{},b{};const int n=int(rate*3),start=int(rate);
 for(int i=0;i<n;++i){double t=i/rate,x=0;for(int j=0;j<7;++j)x+=amps[j]*std::sin(2*pi*hz[j]*t);auto y=e->tick(x,x,0,0,false);check(std::isfinite(y[0]),"finite audio");if(i>=start)for(int j=0;j<7;++j){a[j]+=y[0]*std::sin(2*pi*hz[j]*t);b[j]+=y[0]*std::cos(2*pi*hz[j]*t);}}
 for(int j=0;j<7;++j)a[j]=std::hypot(a[j],b[j])*2/(n-start);return a;
}
Result cuts(const Result& a,const Result& b){Result r{};for(int j=0;j<7;++j)r[j]=db(a[j]/b[j]);return r;}
void show(const char* label,const Result& r){std::cout<<label;for(auto v:r)std::cout<<" "<<v;std::cout<<" dB\n";}
int main(){try{
 for(double sr:{44100.,48000.,96000.,192000.}){
  Settings s;s.count=4;s.cross={120,927,4000};auto& v=s.band[1];v.source=InternalBand;v.spectral=true;v.threshold=-39;v.ratio=20;v.range=103.9;v.attack=38.3;v.release=100;v.knee=6;
  const Result hz{464,510,545,580,615,650,696},amp{.003,.003,.003,.45,.003,.003,.003};auto ref=s;ref.band[1].ratio=1;auto dry=render(ref,sr,hz,amp),r=cuts(render(s,sr,hz,amp),dry);show("580 Hz and close valleys",r);
  check(r[3]<-12,"dominant off-grid peak reduced");for(int j:{0,1,2,4,5,6})check(std::abs(r[j])<2.5,"quiet neighboring frequencies preserved even at deep range");
  auto broad=s;broad.band[1].source=InternalFull;auto full=cuts(render(broad,sr,hz,amp),dry);check(full[1]<-10&&full[5]<-10,"conventional option remains broad");
  if(sr==48000.){
   const Result h2{400,465,500,580,650,740,810},a2{.003,.003,.003,.35,.003,.30,.003};auto d2=render(ref,sr,h2,a2);auto r2=cuts(render(s,sr,h2,a2),d2);show("two peaks and valleys",r2);check(r2[3]<-10&&r2[5]<-6,"two independent strong peaks");for(int j:{0,1,2,4,6})check(std::abs(r2[j])<3,"multiple peak valleys preserved");
   auto raised=s;raised.band[1].threshold=0;auto quiet=cuts(render(raised,sr,hz,amp),dry);for(auto x:quiet)check(std::abs(x)<.025,"threshold above peak preserves original audio");
  }
 }
 std::cout<<"PASS R029 fixed-width interpolated internal peaks preserve close valleys\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
