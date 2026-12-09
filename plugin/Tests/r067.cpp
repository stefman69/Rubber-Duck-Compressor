#include "../DSP/Learn.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
static void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
struct Result {double loss,ripple;};
static Result moving(double rate,double range,bool spectral){
 auto e=std::make_unique<Engine>();Settings s;s.count=1;auto& b=s.band[0];b.source=spectral?InternalBand:InternalFull;b.spectral=spectral;b.ratio=10.;b.threshold=-48.;b.range=range;b.attack=3.;b.release=100.;b.knee=0.;e->reset(rate);e->set(s);
 double ph=0.,in=0.,out=0.,lo=100.,hi=-100.,sum=0.;int n=0,win=std::max(1,int(rate*.010)),samples=0;
 for(int i=0;i<int(rate*4.);++i){double t=i/rate;ph+=2*pi*440*std::exp2(.04*std::sin(2*pi*6*t))/rate;double x=.2*sin(ph)+.1*sin(2*ph)+.055*sin(3*ph)+.025*sin(4*ph);auto y=e->tick(x,-x,0,0,false);check(std::isfinite(y[0])&&std::abs(y[0]+y[1])<1e-12,"finite linked stereo");if(t<2.)continue;in+=x*x;out+=y[0]*y[0];if(++samples==win){double g=10.*std::log10(out/in);lo=std::min(lo,g);hi=std::max(hi,g);sum+=g;++n;samples=0;in=out=0.;}}
 return {-sum/n,hi-lo};
}
int main(){try{
 for(double rate:{44100.,48000.,96000.,192000.}){
   auto dry=moving(rate,0.,true),gentle=moving(rate,6.,true),deep=moving(rate,24.,true),extreme=moving(rate,60.,true),wide=moving(rate,24.,false);
   check(std::abs(dry.loss)<1e-9&&dry.ripple<1e-9,"range zero transparent");
   check(gentle.loss>4.&&gentle.ripple<1.5,"gentle moving cut stable");
   // Deep spectral mode no longer replaces the whole band with a flat gain.
   // Allow bounded residual modulation in the deliberately extreme settings;
   // R091 separately verifies that unrelated quiet frequencies remain intact.
   check(deep.loss>20.&&deep.loss<=24.1&&deep.ripple<4.5,"strong moving cut stable");
   check(extreme.loss>24.&&extreme.ripple<4.5,"extreme moving cut stable");
   check(wide.ripple<1.,"conventional comparator stable");
   std::cout<<rate<<" Hz: 6/24/60 dB range actual loss "<<gentle.loss<<" / "<<deep.loss<<" / "<<extreme.loss<<"; ripple "<<gentle.ripple<<" / "<<deep.ripple<<" / "<<extreme.ripple<<" dB\n";
 }
 for(int role=0;role<5;++role){double prev=0.;for(int m=0;m<4;++m){Guess g;g.status=GuessStatus::Ready;auto& b=g.bands[0];b.selected=true;b.source=InternalBand;b.peak=-18.;b.detectorCorrection=-3.;b.character.kind=static_cast<SignalKind>(role);b.ratio=2.+m;b.range=3.+m*2.;b.threshold=internalThreshold(-21.,1.+m,b.ratio,6.,b.range);b.autoMakeup=.7;b.mix=.8;const auto old=b;strengthenInternal(g,Strength(m));double target=-curve(-21.,b.threshold,b.ratio,b.knee,b.range);check(target>1.+m&&target>prev&&b.range>old.range&&b.attack==old.attack&&b.release==old.release&&b.mix>=old.mix&&b.autoMakeup<=old.autoMakeup,"stronger ordered internal target");prev=target;}}
 Guess g;g.status=GuessStatus::Ready;auto& b=g.bands[0];b.selected=true;b.source=ExternalBand;b.range=12.;b.ratio=4.;b.threshold=-24.;strengthenInternal(g,Strength::Heavy);check(b.range==12.&&b.ratio==4.&&b.threshold==-24.,"external strength untouched");
 std::cout<<"PASS R067 motion stability and internal strength\n";
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
