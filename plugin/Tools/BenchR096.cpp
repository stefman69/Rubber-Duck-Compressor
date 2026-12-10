#include "../DSP/Engine.h"
#include <string>
// Standalone diagnostic, not a native DAW benchmark. No timing assertions.
#include <chrono>
#include <iostream>
#include <memory>
#include <vector>
using namespace mb4;
int main(int argc,char** argv){const bool extras=argc<2||std::string(argv[1])!="--extras-off";constexpr int rate=48000,N=rate*2,block=256,instances=12;std::vector<std::array<double,4>> data(N);for(int i=0;i<N;++i){double t=double(i)/rate,a=2*pi*435*t+1.5*std::sin(2*pi*5.3*t),e=.55+.35*std::sin(2*pi*1.4*t);double x=e*(.31*std::sin(a)+.22*std::sin(2*a)+.16*std::sin(3*a)+.12*std::sin(4*a)+.08*std::sin(5*a)+.05*std::sin(9*a));double r=.8*x+.04*std::sin(2*pi*612*t);double sc=.5*(.5+.5*std::sin(2*pi*2*t))*std::sin(a);data[i]={x,r,sc,sc*.8};}
 std::array<Settings,instances> settings;std::vector<std::unique_ptr<Engine>> engines;for(int j=0;j<instances;++j){auto& s=settings[j];s.count=4;s.cross={120,800,2200};s.dynamicsResponse=FetResponse;s.sideDynamicsResponse=FetResponse;s.saturationCharacter=TransformerColor;for(int k=0;k<4;++k){auto& b=s.band[k];b.source=j>=8&&j<11?ExternalBand:InternalBand;b.spectral=j<11;b.ratio=20.;b.threshold=-64.;b.range=120.;b.knee=1.;b.attack=2.;b.release=150.;b.warmth=extras?.5:0.;b.detail=extras?.4:0.;if(j<7&&k==0){b.spectral=false;b.range=0.;b.ratio=1.;}if(j>=8&&j<11&&k==1){b.focus=true;b.manualFocus=true;b.focusHz=580.;b.focusDepth=12.;}}engines.emplace_back(std::make_unique<Engine>());engines.back()->reset(rate);engines.back()->set(s);}
 double checksum=0;auto start=std::chrono::steady_clock::now();for(int n=0;n<N;n+=block){for(int j=0;j<instances;++j){auto& eng=*engines[j];eng.set(settings[j]);for(int i=n;i<std::min(n+block,N);++i){auto x=data[i];auto y=eng.tick(x[0],x[1],x[2],x[3],j>=8&&j<11);checksum+=y[0]*y[0]+y[1]*y[1];}}}auto stop=std::chrono::steady_clock::now();std::cout<<std::chrono::duration<double>(stop-start).count()<<" s, checksum "<<checksum<<"\n";}
