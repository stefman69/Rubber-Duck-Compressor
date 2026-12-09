#include "../DSP/Engine.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
Settings settings(bool peak){Settings s;s.count=2;s.cross={120,800,4000};for(auto& b:s.band){b.source=InternalBand;b.spectral=peak;b.ratio=peak?2.:1.;b.threshold=-24;b.range=12;b.glue=2.;b.attack=10;b.release=100;}return s;}
struct Result{double lo=0,hi=0,gap=0,loEnergy=0,hiEnergy=0;};
Result render(double rate,bool peak,double link,bool second=true,bool bypass=false){auto s=settings(peak);s.glueLink=link;if(!second)s.band[1].glue=0.;if(bypass)s.band[1].bypass=true;auto e=std::make_unique<Engine>();e->reset(rate);e->set(s);Result result;int n=0;for(int i=0;i<int(rate*1.5);++i){const double t=i/rate,x=(std::fmod(t,.5)<.10?.45:.002)*std::sin(2*pi*90*t)+.04*std::sin(2*pi*2400*t);auto y=e->tick(x,-x,0,0,false);check(std::isfinite(y[0])&&y[0]==-y[1],"finite stereo-linked output");if(t<1.)continue;auto g=e->glueGains();result.lo+=g[0];result.hi+=g[1];result.gap+=std::abs(g[0]-g[1]);result.loEnergy+=y[0]*std::sin(2*pi*90*t);result.hiEnergy+=y[0]*std::sin(2*pi*2400*t);++n;}
 result.lo/=n;result.hi/=n;result.gap/=n;return result;}
int main(){try{for(double rate:{44100.,48000.,96000.,192000.}){for(bool peak:{false,true}){auto a=render(rate,peak,0.),b=render(rate,peak,.5),c=render(rate,peak,1.);std::cout<<rate<<" "<<(peak?"Peak":"Wide")<<" independent "<<a.lo<<" / "<<a.hi<<" dB, 50% gap "<<b.gap<<", linked "<<c.lo<<" / "<<c.hi<<" dB\n";check(a.gap>.35,"independent envelopes differ");check(b.gap<a.gap*.65&&b.gap>a.gap*.35,"partial link interpolates");check(c.gap<.001&&c.lo<-.3,"full link shares envelope");check(c.lo>=-2.001&&c.hi>=-2.001,"glue limits respected");check(std::abs(c.hiEnergy-a.hiEnergy)>std::abs(a.hiEnergy)*.025,"link changes actual output");auto off=render(rate,peak,0.,false),on=render(rate,peak,1.,false);check(off.lo==on.lo&&off.hi==on.hi&&off.loEnergy==on.loEnergy&&off.hiEnergy==on.hiEnergy,"one participant exact identity");auto dry=render(rate,peak,0.,true,true),linked=render(rate,peak,1.,true,true);check(dry.loEnergy==linked.loEnergy&&dry.hiEnergy==linked.hiEnergy,"bypass excluded from link");}
 // External sidechain remains independent: ordinary gain reduction on the
 // low band cannot trigger linked glue when the main input is quiet.
 auto s=settings(false);s.glueLink=1.;for(auto& b:s.band){b.source=ExternalFull;b.glue=1.;b.ratio=1.;}s.band[0].ratio=8.;s.band[0].threshold=-40.;auto e=std::make_unique<Engine>();e->reset(rate);e->set(s);for(int i=0;i<int(rate);++i){const double t=i/rate,x=.0001*std::sin(2*pi*2400*t),sc=.5*std::sin(2*pi*80*t);e->tick(x,-x,sc,sc,true);}check(e->reduction(0)<-10.&&std::abs(e->glueGains()[1])<.00001,"ordinary external GR does not drive glue link");
 // No zippering when linking two existing local envelopes mid-playback.
 s=settings(false);s.glueLink=0.;e->reset(rate);e->set(s);double prev=0.,largest=0.;for(int i=0;i<int(rate*1.5);++i){const double t=i/rate,x=.45*std::sin(2*pi*90*t)+.04*std::sin(2*pi*2400*t);if(i==int(rate*.75)){s.glueLink=1.;e->set(s);}if(i==int(rate*1.1)){s.glueLink=0.;e->set(s);}e->tick(x,x,0.,0.,false);double g=e->glueGains()[1];largest=std::max(largest,std::abs(g-prev));prev=g;}check(largest<.02,"smooth link automation");}
 std::cout<<"PASS R060 linked multiband glue\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
