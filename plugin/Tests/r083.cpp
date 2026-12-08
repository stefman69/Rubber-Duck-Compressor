#include "SignalFixtures.h"
#include "../DSP/OutputReview.h"
#include <iomanip>
static Settings convert(const Guess& g,Strength strength,CompressionFlavor flavor,int count,double detailScale=1.){
 Settings s;s.count=count;s.dynamicsResponse=styleResponse(flavor);s.saturationCharacter=styleColor(flavor,OriginalColor);s.peakProtection=limitingStyle(flavor)?2:0;s.peakAlgorithm=flavor==CompressionFlavor::TrueLimiting?1:0;
 for(int i=0;i<count;++i){auto& b=s.band[i];auto& q=g.bands[i];if(!q.selected)continue;b.source=q.source;b.spectral=!q.wide;b.rms=styleRms(flavor);b.threshold=q.threshold;b.ratio=q.ratio;b.knee=q.knee;b.range=q.range;b.attack=q.attack;b.release=q.release;b.mix=q.mix;b.glue=q.glue;b.autoMakeup=q.autoMakeup;b.warmth=q.warmth;b.detail=detailScale*styledDetail(q,strength,flavor);}
 return s;
}
static Settings neutral(Settings s){s.peakProtection=0;for(auto& b:s.band){b.ratio=1.;b.range=b.glue=b.autoMakeup=b.warmth=b.detail=0.;}return s;}
static ReviewCapture phrase(int role,double sr){ReviewCapture c;c.rate=sr;for(int i=0;i<int(2*sr);++i){float x=float(signal(role,i/sr));c.samples.push_back({x,-x,0,0});}return c;}
static void run(OutputReview& r){while(!r.advance(16384,1000.)){} }
static std::array<double,3> harmonic(double sr,int response,int color,double amplitude,int os){
 auto e=std::make_unique<Engine>();e->reset(sr);Settings s;s.count=1;s.dynamicsResponse=response;s.saturationCharacter=color;s.saturationOversampling=os;s.band[0].source=InternalFull;s.band[0].warmth=.4;e->set(s);
 std::array<double,4> re{},im{};double mean=0.;int N=int(sr*.4);
 for(int n=0;n<2*N;++n){double ph=2*pi*250*n/sr,x=amplitude*std::sin(ph);auto y=e->tick(x,x,0,0,false);check(std::isfinite(y[0])&&y[0]==y[1],"color finite stereo");if(n>=N){mean+=y[0];for(int k=1;k<=3;++k){re[k]+=y[0]*std::cos(k*ph);im[k]+=y[0]*std::sin(k*ph);}}}
 const double fund=std::hypot(re[1],im[1]);return {std::hypot(re[2],im[2])/fund,std::hypot(re[3],im[3])/fund,std::abs(mean/N)};
}
int main(){try{std::cout<<std::fixed<<std::setprecision(3);
 // A sparse capture has valid post-warmup audio even when 75% of its
 // windows are silent. Review latency modes using the same source samples.
 for(double sr:{44100.,48000.,96000.,192000.}){
  ReviewCapture sparse;sparse.rate=sr;for(int n=0;n<int(2*sr);++n){double t=n/sr;float x=float(t>.85&&t<1.07?.4*std::sin(2*pi*500*t):0.);sparse.samples.push_back({x,x,0,0});}
  Settings a;a.count=1;auto b=a;b.peakAlgorithm=1;OutputReview r(sparse,a,b,b,false,Strength::Moderate,CompressionFlavor::Downward);run(r);check(r.usable()&&r.acceptable(),"sparse signal and delay matched");check(r.reference().n==r.original().n&&std::abs(r.reference().rmsDb()-r.original().rmsDb())<1e-9,"same source-time samples");
 }
 // A recurrent large lift on quieter active windows can hide in overall RMS.
 ReviewCapture c;c.rate=48000.;for(int n=0;n<96000;++n){double t=n/c.rate;double env=t<.4?0.:t<1.35?.008:.55;float x=float(env*std::sin(2*pi*500*t));c.samples.push_back({x,x,0,0});}
 Settings a;a.count=1;a.band[0].source=InternalFull;auto b=a;b.dynamicsResponse=UpwardResponse;b.band[0].threshold=-12.;b.band[0].detail=1.;b.band[0].release=35.;auto softer=b;softer.band[0].detail=.25;
 OutputReview r(c,a,b,softer,false,Strength::Moderate,CompressionFlavor::Upward);run(r);std::cout<<"hidden lift global/local90 "<<r.original().rmsDb()-r.reference().rmsDb()<<" / "<<r.original().activeBoost90<<" dB; softened "<<r.softened()<<" accepted "<<r.acceptable()<<'\n';check(std::abs(r.original().rmsDb()-r.reference().rmsDb())<1.&&r.original().activeBoost90>6.&&r.softened(),"hidden overboost invokes fallback");
 for(int os=0;os<=2;++os){auto fl=harmonic(48000.,FetResponse,TransformerColor,.04,os),fh=harmonic(48000.,FetResponse,TransformerColor,.8,os),ol=harmonic(48000.,OpticalResponse,TubeColor,.04,os),oh=harmonic(48000.,OpticalResponse,TubeColor,.8,os);check(fh[1]>fl[1]*10.&&oh[1]>ol[1]*10.&&oh[0]>fh[0]*3.&&fh[2]<.0001&&oh[2]<.0001,"fixed headroom and distinct asymmetry");std::cout<<"color OS "<<os<<" FET H3 quiet/hot "<<100*fl[1]<<" / "<<100*fh[1]<<" optical H3 quiet/hot "<<100*ol[1]<<" / "<<100*oh[1]<<" hot H2 FET/optical "<<100*fh[0]<<" / "<<100*oh[0]<<" percent\n";}

 int total=0,accepted=0,softened=0;double worstLoss=0.;
 for(int role:{0,1,2,3,8})for(int count:{1,4}){
  auto c=capture(role,48000.,count,1.,true);auto rc=phrase(role,48000.);
  for(int id=1;id<compressionStyleCount;++id){auto f=compressionFlavor(id);for(int k=0;k<strengthCount;++k){auto s=Strength(k);auto g=recommendProfiledInternal(c->d,count,Strength::Moderate,&c->spectrum,cross);check(g.status==GuessStatus::Ready,"matrix capture ready");guideInternal(g,Instrument::Auto,Strength::Moderate);applyCompressionFlavor(g,s,f,false);calibrateNamedModel(g,c->d,s,f);auto p=convert(g,s,f,count);auto ref=neutral(p);Guess soft=g,extras;softenRecommendation(soft,extras,count,f);auto softer=convert(soft,s,f,count,.65);OutputReview r(rc,ref,p,softer,false,s,f);run(r);check(r.usable()&&r.chosen().finite,"matrix finite");++total;accepted+=r.acceptable();softened+=r.softened();double delta=r.chosen().rmsDb()-r.reference().rmsDb();worstLoss=std::min(worstLoss,delta);std::cout<<"matrix "<<role<<' '<<count<<' '<<id<<' '<<k<<' '<<delta<<' '<<r.reference().contrast()-r.chosen().contrast()<<' '<<r.acceptable()<<' '<<r.softened()<<' '<<r.chosen().activeLoss90<<' '<<r.chosen().activeBoost90<<'\n';}
  }
 }
 std::cout<<"matrix total "<<total<<" accepted "<<accepted<<" softened "<<softened<<" worst RMS "<<worstLoss<<'\n';check(total==500&&accepted>=400,"matrix coverage and usable learning");
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
