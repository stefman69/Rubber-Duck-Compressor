#include "../DSP/OutputReview.h"
#include <iostream>
#include <stdexcept>
using namespace mb4;
static void check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
int main(){try{for(double rate:{44100.,48000.,96000.,192000.}){
  auto e=std::make_unique<Engine>();e->reset(rate);Settings s;s.count=1;s.output=12.;e->set(s);
  for(int i=0;i<int(rate*.1);++i)e->tick(.5,-.25,0,0,false);
  auto y=e->tick(.5,-.25,0,0,false);check(y[0]>1.,"guard default off");
  for(int mode=1;mode<=3;++mode){s.peakProtection=mode;e->set(s);const double ceiling=amp(std::array<double,4>{0.,-3.,-1.,-.3}[mode]);for(int i=0;i<int(rate*.02);++i){auto z=e->tick(.5,-.25,0,0,false);check(std::abs(z[0])<=ceiling+1e-12&&std::abs(z[0]+2*z[1])<1e-12,"stereo sample ceiling");}}
  s.peakProtection=0;e->set(s);check(e->tick(.5,-.25,0,0,false)[0]>1.,"guard disabled");
  auto audit=std::make_unique<EffectAudit>();audit->reset(rate);s.output=6.;e->reset(rate);e->set(s);double powers[3]={};
  for(int pass=0;pass<3;++pass){const int mode=pass==0?5:pass==1?6:0;audit->begin(mode,*e,s);for(int i=0;i<int(rate*2);++i){double x=.15*std::sin(2*pi*500*i/rate);auto raw=e->tick(x,-x,0,0,false);auto z=audit->tick(mode,raw,x,-x,0,0,false);check(std::isfinite(z[0])&&std::abs(z[0]+z[1])<1e-12,"audition stereo");if(i>=rate*1.5)powers[pass]+=z[0]*z[0];}}
  double match=10*std::log10(powers[0]/powers[1]),normal=10*std::log10(powers[2]/powers[1]);std::cout<<rate<<" matched difference "<<match<<" dB; normal difference "<<normal<<" dB\n";check(std::abs(match)<.05&&std::abs(normal-6.)<.05,"level matched and restored");
  ReviewCapture capture;capture.rate=rate;capture.samples.resize(size_t(rate*1.6));for(size_t i=0;i<capture.samples.size();++i){float x=float(.6*std::sin(2*pi*440*i/rate));capture.samples[i]={x,x,0,0};}
  Settings ref;ref.count=1;auto candidate=ref;candidate.output=18;candidate.peakProtection=2;
  OutputReview review(std::move(capture),ref,candidate,candidate,false,Strength::Moderate);while(!review.advance(65536,1000.)){}check(review.usable()&&!review.acceptable()&&review.chosen().guardReduction>3.,"review detects hidden peak guard overload");
}std::cout<<"PASS R065 output protection and matched A/B\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
