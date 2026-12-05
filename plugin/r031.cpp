#include "../DSP/Engine.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
void check(bool v,const char* message){if(!v)throw std::runtime_error(message);}
struct ReleaseResult {double initial=0,after=0,time=0;};
ReleaseResult releaseTest(double sr,double durationMs,int stride,bool adaptive){
 const double rate=sr/stride; RecoveryTiming recovery;recovery.prepare(100.,sr,stride);
 const double attack=pole(5.,rate),release=pole(100.,rate);double state=0.,history=0.;
 auto tick=[&](double target){if(adaptive)state=recovery.step(target,state,attack,history);else state=target+(target<state?attack:release)*(state-target);};
 for(int i=0;i<int(durationMs*rate/1000.);++i)tick(-6.);
 ReleaseResult result;result.initial=-state;
 const double criterion=result.initial/std::exp(1.);bool crossed=false;
 for(int i=1;i<=int(rate);++i){tick(0.);if(i==int(rate*.100))result.after=-state;if(!crossed&&-state<=criterion){result.time=i/rate*1000.;crossed=true;}}
 check(crossed&&std::abs(state)<.01,"recovery reaches unity");return result;
}
struct AudioMetrics {double first=0.,tail=0.,body=0.,maxGR=0.,jump=0.;};
AudioMetrics rhythmic(double sr,bool spectral){
 auto e=std::make_unique<Engine>();e->reset(sr);Settings s;s.count=1;auto& b=s.band[0];b.source= spectral?InternalBand:InternalFull;b.spectral=spectral;b.threshold=-22.;b.ratio=3.;b.attack=26.;b.release=90.;b.range=8.;b.knee=6.;e->set(s);
 double input[3]{},output[3]{};AudioMetrics m;double last=0.;
 for(int i=0;i<int(sr*3.);++i){const double t=i/sr,phase=std::fmod(t,.25);const double env=.06+.68*std::exp(-phase/.028);const double x=env*std::sin(2*pi*580*t);const auto y=e->tick(x,x,0,0,false);check(std::isfinite(y[0])&&std::abs(y[0]-y[1])<1e-12,"finite stereo-linked output");if(t>=1.){const int j=phase<.008?0:phase>.20?2:1;input[j]+=x*x;output[j]+=y[0]*y[0];m.maxGR=std::max(m.maxGR,-e->effectiveReduction(0));m.jump=std::max(m.jump,std::abs(y[0]-last));}last=y[0];}
 m.first=-10*std::log10(output[0]/input[0]);m.body=-10*std::log10(output[1]/input[1]);m.tail=-10*std::log10(output[2]/input[2]);return m;
}
int main(){try{for(double sr:{44100.,48000.,96000.,192000.}){
  for(int stride:{1,std::max(16,int(sr*.001))}){auto brief=releaseTest(sr,20,stride,true),longHit=releaseTest(sr,600,stride,true),old=releaseTest(sr,20,stride,false);check(std::abs(brief.initial-old.initial)<1e-9,"attack unchanged");check(brief.time<old.time*.8,"brief hit recovers faster");check(longHit.time>brief.time*1.6&&longHit.time<150.,"sustained release is slower and bounded");std::cout<<sr<<" stride "<<stride<<" release time brief/sustained/old "<<brief.time<<" / "<<longHit.time<<" / "<<old.time<<" ms; residual after 100ms brief/sustained "<<brief.after<<" / "<<longHit.after<<" dB\n";}
  for(bool spectral:{false,true}){auto m=rhythmic(sr,spectral);std::cout<<sr<<" "<<(spectral?"internal peaks":"full range")<<" first/body/tail/maxGR "<<m.first<<" / "<<m.body<<" / "<<m.tail<<" / "<<m.maxGR<<" dB\n";check(m.first<1.2&&m.tail<1.2&&m.body>.1&&m.maxGR<=8.01,"musical internal signal preserves attack, compresses body, recovers tail");}
 }
 std::cout<<"PASS R031 program-dependent internal recovery and real audio\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
