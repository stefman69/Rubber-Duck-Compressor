#include "../DSP/OutputReview.h"
#include <iostream>
#include <stdexcept>
using namespace mb4;
static void check(bool v,const char* reason){if(!v)throw std::runtime_error(reason);}
int main(){try{
 for(double sr:{8000.,44100.,48000.,96000.,192000.}){
  auto f=std::make_unique<SpectrumFrame>();f->rate=sr;f->routeGeneration=3;f->resetGeneration=4;ReviewCapture c;
  const int frames=int(std::ceil(sr*5/FFTSize));
  for(int k=0;k<frames;++k){f->sequence=k+1;for(int i=0;i<FFTSize;++i)f->l[i]=float(k*FFTSize+i);c.append(*f);}
  check(c.samples.size()==size_t(2*sr),"bounded rolling capture");c.linearize();
  const int start=frames*FFTSize-int(2*sr);for(size_t i=0;i<c.samples.size();++i)check(c.samples[i][0]==float(start+i),"recent samples chronological");
  f->sequence+=2;c.append(*f);check(c.samples.size()==FFTSize&&!c.usable(),"gap after full capture resets history");
  Settings ref;ref.count=1;ref.band[0].source=ExternalFull;auto candidate=ref;candidate.band[0].ratio=4.;candidate.band[0].threshold=-24.;candidate.band[0].range=8.;
  for(int kind=0;kind<3;++kind){ReviewCapture x;x.rate=sr;for(int n=0;n<int(sr*2);++n){double t=n/sr;float a=float(.3*std::sin(2*pi*440*t));float sc=float(.5*std::sin(2*pi*440*t));if(kind==0&&t>=.25)sc=0;if(kind==1){if(t<1.)a=0;else sc=0;}if(kind==2&&!(t>.85&&t<1.1))sc=0;x.samples.push_back({a,a,sc,sc});}
   OutputReview r(std::move(x),ref,candidate,candidate,true,Strength::Moderate,CompressionFlavor::VCA);check(r.usable()==(kind==2),"external review requires evaluated overlap");if(kind==2){while(!r.advance(16384,1000.)){}check(r.acceptable()&&r.chosen().finite,"sparse overlapping trigger accepted");}
  }
 }
 // A busy editor can miss a few display ticks at high sample rates. The
 // larger fixed SPSC queue retains seven whole frames without joining gaps.
 {auto t=std::make_unique<Telemetry>();auto f=std::make_unique<SpectrumFrame>();t->reset(192000.);t->observeRoute(3);for(int n=0;n<7*FFTSize;++n)t->push(.2,.2,.2,.2,{},.4,.4,3);for(unsigned k=1;k<=7;++k){check(t->popNext(*f)&&f->sequence==k,"seven contiguous high-rate frames retained");check(f->rate==192000.&&f->sl[0]==.4f,"paired sidechain preserved through backlog");}check(!t->popNext(*f),"queue fully drained");}
 std::cout<<"PASS R085 rolling capture, gap protection, warmup-only and disjoint sidechain rejection, sparse overlapping triggers at five sample rates\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
