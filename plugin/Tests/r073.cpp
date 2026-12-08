#include "../DSP/OutputReview.h"
#include <iostream>
#include <stdexcept>
#include <vector>
#include <memory>
using namespace mb4;
static void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
// Independently reconstruct at 16x using a substantially longer Hann
// cosine window; distinct from the limiter's 8x, 128-tap detector.
static double measuredPeak(const std::vector<double>& s){
  constexpr int half=80, phases=16;std::array<std::array<double,2*half>,phases-1> kernel{};
  for(int p=1;p<phases;++p){double sum=0.;for(int k=0;k<2*half;++k){double x=k-half+1.-double(p)/phases;double w=.5+.5*std::cos(pi*x/half);double v=std::sin(pi*x)/(pi*x)*w;kernel[p-1][k]=v;sum+=v;}for(auto& v:kernel[p-1])v/=sum;}
  double peak=0.;for(double x:s)peak=std::max(peak,std::abs(x));
  for(size_t i=half;i+half<s.size();++i)for(const auto& c:kernel){double v=0.;for(int k=0;k<2*half;++k)v+=s[i-half+1+k]*c[k];peak=std::max(peak,std::abs(v));}return peak;
}
int main(){try{for(double rate:{44100.,48000.,96000.,192000.}){
  auto sample=std::make_unique<Engine>(),tp=std::make_unique<Engine>();sample->reset(rate);tp->reset(rate);Settings s;s.count=1;s.peakProtection=2;sample->set(s);s.peakAlgorithm=1;tp->set(s);
  const int delay=TruePeakGuard::latencySamples(rate);check(delay==int(std::ceil(rate*.005)),"lookahead samples");
  std::vector<double> a,b;double sr=0.;
  for(int i=0;i<int(rate*.13);++i){double x=.8*std::sqrt(2.)*std::sin(.5*pi*i+pi*.25);auto y=sample->tick(x,-x*.5,0,0,false),z=tp->tick(x,-x*.5,0,0,false);check(std::abs(z[0]+2*z[1])<1.e-12,"linked stereo");if(i>=delay+64){a.push_back(y[0]);b.push_back(z[0]);}sr=std::max(sr,std::abs(y[0]));}
  const double pa=measuredPeak(a),pb=measuredPeak(b);std::cout<<rate<<" Hz: sample="<<db(sr)<<" dBFS, reconstructed sample limiter="<<db(pa)<<" dBTP, true limiter="<<db(pb)<<" dBTP, latency="<<delay<<" samples\n";
  check(sr<amp(-1.)&&pa>1.05&&pb<=amp(-1.)&&pb>.65,"inter-sample peak correction");
  // No limiting: delay must be exact; the same pre-gain graph remains undelayed.
  tp->reset(rate);s.peakProtection=0;tp->set(s);for(int i=0;i<delay+5;++i){auto y=tp->tick(i==0?.25:0.,0.,0.,0.,false);check(std::abs(y[0]-(i==delay?.25:0.))<1e-14,"exact latency with guard off");}
  s.peakAlgorithm=0;tp->set(s);check(tp->tick(.25,0,0,0,false)[0]==.25,"zero latency restored");
  // Signal-dependent limiting including changing HF, impulses, silence and overdrive.
  tp->reset(rate);s.peakAlgorithm=1;s.peakProtection=3;tp->set(s);std::vector<double> mixed;
  for(int i=0;i<int(rate*.10)+delay;++i){const double t=i/rate;const double f=.37+.07*std::sin(2*pi*31*t);double x=(t<.10?(.32+1.7*(i%997<65))*std::sin(2*pi*f*i)+.30*std::sin(2*pi*.123*i):0.);if(i==1000)x=3.5;auto y=tp->tick(x,-x,0,0,false);check(std::isfinite(y[0])&&std::abs(y[0]+y[1])<1e-12,"finite stereo");mixed.push_back(y[0]);}
  const double pm=measuredPeak(mixed);std::cout<<"  burst/stress "<<db(pm)<<" dBTP at -0.3 ceiling\n";check(pm<=amp(-.3),"burst true peak ceiling");
  // Matched reference must be aligned with delayed processed path.
  s.peakProtection=0;tp->reset(rate);tp->set(s);auto audit=std::make_unique<EffectAudit>();audit->reset(rate);audit->begin(5,*tp,s);
  for(int i=0;i<int(rate*.8);++i){double x=.1*std::sin(2*pi*440*i/rate);auto y=tp->tick(x,x,0,0,false);auto z=audit->tick(5,y,x,x,0,0,false);check(std::abs(z[0]-y[0])<1e-12,"matched audition time aligned");}
}Guess g;g.status=GuessStatus::Ready;g.bands[0].selected=true;g.bands[0].source=InternalBand;g.bands[0].peak=-10.;g.bands[0].threshold=-24.;g.bands[0].ratio=4;g.bands[0].range=18.;applyCompressionFlavor(g,Strength::Heavy,CompressionFlavor::TrueLimiting,false);check(g.bands[0].ratio==20.&&preferredStyleBands(CompressionFlavor::TrueLimiting)==1&&styledDetail(g.bands[0],Strength::Heavy,CompressionFlavor::TrueLimiting)==0.,"true limiter learned style");
std::cout<<"PASS R073 true peak limiter\n";}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
