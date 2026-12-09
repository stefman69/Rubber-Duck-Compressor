#include "SignalFixtures.h"
#include "../DSP/OutputReview.h"
#include <iomanip>
static double slope(double a,double b,double ratio){return ((b+muCurve(b,-30.,ratio,0.,120.))-(a+muCurve(a,-30.,ratio,0.,120.)))/(b-a);}
static std::array<double,4> optical(double sr,int response,double duration){
  auto e=std::make_unique<Engine>();e->reset(sr);Settings s;s.count=1;s.dynamicsResponse=response;auto& b=s.band[0];b.source=InternalFull;b.spectral=false;b.threshold=-30.;b.ratio=4.;b.attack=10.;b.release=400.;b.knee=0.;b.range=24.;e->set(s);
  for(int n=0;n<int(duration*sr);++n)e->tick(.5,-.5,0,0,false);
  const double start=e->reduction(0);check(start<-8.,"pulse produces gain reduction");std::array<double,4> out{start,0,0,0};
  for(int n=0;n<=int(2.*sr);++n){e->tick(0,0,0,0,false);if(n==int(.060*sr))out[1]=e->reduction(0);if(n==int(.5*sr))out[2]=e->reduction(0);if(n==int(2.*sr))out[3]=e->reduction(0);}
  return out;
}
int main(){try{
  std::cout<<std::fixed<<std::setprecision(3);
  check(slope(-29.,-28.,6.)>slope(0.,1.,6.)+.3,"variable mu ratio increases with drive");
  check(muCurve(-10.,-30.,1.,20.,24.)==0.,"mu unity");
  for(double ratio:{1.,1.5,3.,6.,20.})for(double knee:{0.,8.,22.}){double last=-1000.;for(int n=0;n<=1000;++n){double x=-100.+.12*n;double y=x+muCurve(x,-30.,ratio,knee,24.);check(y>=last-1e-10,"mu monotone transfer");last=y;}}
  for(double sr:{44100.,48000.,96000.,192000.}){
    const auto shortHit=optical(sr,OpticalResponse,.10),hold=optical(sr,OpticalResponse,2.),normal=optical(sr,StandardResponse,2.);
    check(hold[1]/hold[0]<normal[1]/normal[0]-.10,"optical initial release faster than long standard release");
    check(hold[3]/hold[0]>normal[3]/normal[0]+.06,"optical long tail distinct from standard");
    check(hold[3]/hold[0]>shortHit[3]/shortHit[0]+.03,"optical memory follows previous duration");
    std::cout<<sr<<" optical release dB initial / 60ms / .5s / 2s: ";for(double x:hold)std::cout<<x<<" ";std::cout<<" standard: ";for(double x:normal)std::cout<<x<<" ";std::cout<<"\n";
    auto e=std::make_unique<Engine>();e->reset(sr);Settings s;s.count=1;s.dynamicsResponse=MuResponse;s.band[0].source=InternalFull;s.band[0].threshold=-30.;s.band[0].ratio=6.;s.band[0].range=24.;s.band[0].knee=12.;s.band[0].attack=5.;s.band[0].release=100.;e->set(s);
    for(double level:{-40.,-28.,-16.,-4.}){const double x=amp(level);std::array<double,2> y{};for(int n=0;n<int(sr*1.5);++n)y=e->tick(x,-x,0,0,false);check(std::abs(db(std::abs(y[0])/x)-muCurve(level,-30.,6.,12.,24.))<.02,"actual variable mu gain matches curve");}
    // External routes must not inherit internal model response. R091 intentionally
    // uses model-dependent envelopes for internal spectral peaks.
    for(int source:{ExternalBand,ExternalFull}){auto a=std::make_unique<Engine>(),b=std::make_unique<Engine>();a->reset(sr);b->reset(sr);s.band[0].source=source;s.band[0].spectral=source==ExternalBand;s.dynamicsResponse=StandardResponse;a->set(s);s.dynamicsResponse=OpticalResponse;b->set(s);for(int n=0;n<int(.15*sr);++n){double x=.3*std::sin(2*pi*500*n/sr);check(a->tick(x,-x,x,-x,true)==b->tick(x,-x,x,-x,true),"internal style does not leak into external DSP");}}
  }
  for(int m=0;m<strengthCount;++m){for(int i=0;i<compressionStyleCount;++i){auto f=compressionFlavor(i);Guess g;g.status=GuessStatus::Ready;auto& q=g.bands[0];q.selected=true;q.source=InternalBand;q.peak=-12.;q.threshold=-35.;q.ratio=5.;q.range=30.;q.character.crest=7.;q.wide=true;applyCompressionFlavor(g,Strength(m),f,false);check(q.threshold>=minThreshold&&q.threshold<=0.&&q.ratio>=1.&&q.ratio<=20.,"valid style ranges");if(f==CompressionFlavor::Upward)check(q.ratio==1.&&q.range==0.&&styledDetail(q,Strength(m),f)>0.,"pure upward");if(f==CompressionFlavor::Downward||f==CompressionFlavor::Limiting||f==CompressionFlavor::Parallel)check(styledDetail(q,Strength(m),f)==0.,"no accidental upward processing");if(f==CompressionFlavor::VariableMu)check(q.range<=10.,"variable mu bounded range");if(f==CompressionFlavor::VCA)check(q.mix==1.&&q.glue==0.,"no competing second compressor in bus style");}}
  Guess limited,extras;limited.status=GuessStatus::Ready;auto& lim=limited.bands[0];lim.selected=true;lim.source=InternalBand;lim.peak=-10.;lim.threshold=-30.;lim.ratio=20.;lim.range=24.;softenRecommendation(limited,extras,1,CompressionFlavor::Limiting);check(lim.ratio==20.&&lim.range<24.&&lim.threshold>-30.,"limiter refinement preserves ratio");
  check(styleColor(CompressionFlavor::VCA,TapeColor)==OriginalColor&&styleColor(CompressionFlavor::Optical,TapeColor)==TubeColor,"named style resets coloration");
  std::cout<<"PASS R071 optical two-stage release, progressive mu curve, external route isolation, all style/intensity contracts\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}
