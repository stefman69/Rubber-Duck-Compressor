#include "../DSP/Engine.h"
#include <iostream>
#include <iomanip>
#include <memory>
#include <stdexcept>
using namespace mb4;
void check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
using Stereo=std::array<double,2>;
Stereo sampleAt(double t){return {.2*std::sin(2*pi*73*t)+.2*std::sin(2*pi*580*t)+.2*std::sin(2*pi*5200*t),.16*std::sin(2*pi*73*t)-.13*std::sin(2*pi*580*t)+.12*std::sin(2*pi*5200*t)};}
Settings extreme(){Settings s;for(int j=0;j<4;++j){auto& b=s.band[j];b.source=Source(j);b.spectral=true;b.threshold=-90;b.ratio=20;b.range=120;b.attack=.1;b.release=1;b.autoMakeup=1;b.glue=3;b.warmth=1;b.focus=true;b.focusDepth=120;b.focusWidth=2;b.focusQ=12;b.focusThreshold=-120;b.focusRatio=20;b.focusFlat=true;b.focusHz=std::array<double,4>{60,400,2000,8000}[j];}return s;}
void sourceSwitch(double sr){
 auto e=std::make_unique<Engine>(),ref=std::make_unique<Engine>();Settings s;s.count=1;auto& b=s.band[0];b.source=InternalBand;b.threshold=-48;b.ratio=8;b.range=30;b.release=2000;b.attack=1;b.spectral=false;e->reset(sr);ref->reset(sr);e->set(s);ref->set(s);
 const int warm=int(sr*.5),fade=int(sr*.015);
 for(int i=0;i<warm;++i){double x=.5*std::sin(2*pi*440*i/sr);check(e->tick(x,x,0,0,false)==ref->tick(x,x,0,0,false),"identical pre-switch");}
 const double initial=e->reduction(0);check(initial< -29.,"strong initial compression");b.source=ExternalFull;e->set(s);double err=0.;for(int k=0;k<int(sr*.05);++k){double x=.5*std::sin(2*pi*440*(warm+k)/sr);auto y=e->tick(x,x,0,0,false);auto old=ref->tick(x,x,0,0,false);if(k==0)check(y==old,"first transition sample unchanged");if(k>=fade)err=std::max(err,std::abs(y[0]-x));}check(e->reduction(0)==0.,"no stale scalar compression");check(err<1e-12,"unity after 15 ms with no external input");std::cout<<"Source transition: initial "<<initial<<" dB, after 50 ms "<<e->reduction(0)<<" dB, post-fade error "<<err<<'\n';
 // An active external spectral bank must not bleed into a different detector.
 s.count=2;s.band[0].source=ExternalBand;s.band[0].spectral=true;s.band[0].focus=true;s.band[0].focusHz=440;s.band[0].focusDepth=12;s.band[1]=s.band[0];s.band[1].focus=false;e->reset(sr);e->set(s);
 for(int i=0;i<int(sr*.45);++i){const double t=i/sr;double x=.3*std::sin(2*pi*440*t)+.2*std::sin(2*pi*3000*t);e->tick(x,x,x,x,true);}
 check(e->effectiveReduction(0)<-.1&&e->effectiveReduction(1)<-.1,"both external bands engaged");
 s.band[0].source=InternalFull;s.band[0].ratio=1;s.band[0].focus=false;e->set(s);double stale=0;for(int i=0;i<fade+int(sr*.025);++i){const double t=(i+int(sr*.45))/sr;double x=.3*std::sin(2*pi*440*t)+.2*std::sin(2*pi*3000*t);e->tick(x,x,x,x,true);if(i>=fade){auto g=e->spectralGains();for(int j=0;j<spectralCells;++j)if(bandAt(spectralHz(j),s.cross,2)==0)stale=std::max(stale,std::abs(double(g[j])));check(e->focusReduction(0)==0.,"obsolete focus cleared");}}
 check(stale==0.,"obsolete external spectral gain cleared");check(e->effectiveReduction(1)<-.1,"adjacent external band stays compressed");std::cout<<"Mixed source transition: residual spectral "<<stale<<" dB, adjacent "<<e->effectiveReduction(1)<<" dB\n";
 // Same-source spectral toggles must not reset independent manual focus.
 s.count=1;s.band[0].source=ExternalFull;s.band[0].ratio=8;s.band[0].focus=true;s.band[0].spectral=true;e->reset(sr);e->set(s);
 for(int i=0;i<int(sr*.2);++i){double x=.5*std::sin(2*pi*440*i/sr);e->tick(x,x,x,x,true);}check(e->focusReduction(0)<-1.,"focus engaged before spectral toggle");double gr=e->focusReduction(0);s.band[0].spectral=false;e->set(s);check(e->focusReduction(0)==gr,"independent focus survives spectral toggle");
 for(int i=0;i<fade+16;++i){double x=.5*std::sin(2*pi*440*i/sr);e->tick(x,x,x,x,true);}for(float g:e->spectralGains())check(g==0.,"external spectral off cleared");check(e->focusReduction(0)<-1.,"focus stays engaged");
}
void gates(double sr){
 // Neutral compressor shares the same all-pass reconstruction, not raw input.
 auto e=std::make_unique<Engine>(),ref=std::make_unique<Engine>();for(int count=1;count<=4;++count){auto s=extreme();s.count=count;s.masterMix=0.;auto dry=s;for(auto& b:dry.band)b=Band{};dry.masterMix=1.;e->reset(sr);ref->reset(sr);e->set(s);ref->set(dry);double err=0.;
 for(int i=0;i<int(sr*.025);++i){auto x=sampleAt(i/sr);auto y=e->tick(x[0],x[1],x[0],x[1],true),z=ref->tick(x[0],x[1],x[0],x[1],true);for(int ch=0;ch<2;++ch)err=std::max(err,std::abs(y[ch]-z[ch]));}check(err<1e-12,"master dry matches neutral same topology");
 s.masterMix=1.;for(auto& b:s.band)b.bypass=true;e->reset(sr);ref->reset(sr);e->set(s);ref->set(dry);for(int i=0;i<int(sr*.025);++i){auto x=sampleAt(i/sr);auto y=e->tick(x[0],x[1],x[0],x[1],true),z=ref->tick(x[0],x[1],x[0],x[1],true);for(int ch=0;ch<2;++ch)err=std::max(err,std::abs(y[ch]-z[ch]));}check(err<1e-12,"all bypass matches neutral same topology");
 s.band[count-1].solo=dry.band[count-1].solo=true;e->reset(sr);ref->reset(sr);e->set(s);ref->set(dry);for(int i=0;i<int(sr*.025);++i){auto x=sampleAt(i/sr);auto y=e->tick(x[0],x[1],x[0],x[1],true),z=ref->tick(x[0],x[1],x[0],x[1],true);for(int ch=0;ch<2;++ch)err=std::max(err,std::abs(y[ch]-z[ch]));}check(err<1e-12,"solo with bypass matches neutral solo");std::cout<<"Gates "<<count<<" bands: maximum sample error "<<err<<'\n';
 }
}
void stress(double sr){auto e=std::make_unique<Engine>();auto s=extreme();e->reset(sr);e->set(s);double peak=0,peakIn=0;int pos=0;for(int i=0;i<int(sr*.6);++i){const double t=i/sr;if(i%int(sr*.02)==0){s.cross=pos%2?std::array<double,3>{40,330,2200}:std::array<double,3>{300,2000,16000};for(auto& b:s.band){b.focusFlat=pos%2;b.focusQ=pos%2?.35:12;b.focusWidth=pos%2?0:2;}if(pos>=25){s.count=1+pos%4;for(auto& b:s.band)b.spectral=pos%2;}e->set(s);++pos;}const double x=.2*std::sin(2*pi*73*t)+.2*std::sin(2*pi*580*t)+.2*std::sin(2*pi*5200*t);auto y=e->tick(x,-x,.7*std::sin(2*pi*1400*t),.7*std::sin(2*pi*7000*t),true);peakIn=std::max(peakIn,std::abs(x));check(std::isfinite(y[0])&&std::isfinite(y[1]),"extreme automation stays finite");check(std::abs(y[0]+y[1])<1e-10,"opposite-polarity stereo stays opposite");peak=std::max({peak,std::abs(y[0]),std::abs(y[1])});}check(peak<2.*peakIn,"no runaway gain on stress fixture");std::cout<<"Extreme crossover/focus/topology stress: input peak "<<peakIn<<", output peak "<<peak<<'\n';}
int main(int argc,char** argv){try{const double sr=argc>1?std::stod(argv[1]):48000.;std::cout<<std::setprecision(10)<<"R045 "<<sr<<" Hz\n";sourceSwitch(sr);gates(sr);stress(sr);std::cout<<"PASS R045\n";}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
