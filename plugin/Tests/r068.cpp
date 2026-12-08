#include "SignalFixtures.h"
#include "../DSP/OutputReview.h"
#include <iomanip>
static Settings makeSettings(const Guess& g,Strength strength,int count,double liftScale=1.){
 Settings s;s.count=count;s.cross=cross;int glueBands=0;
 for(int b=0;b<count;++b){auto& v=s.band[b];const auto& q=g.bands[b];if(!q.selected)continue;v.source=q.source;v.spectral=q.source==InternalBand&&!q.wide;v.threshold=q.threshold;v.ratio=q.ratio;v.range=q.range;v.attack=q.attack;v.release=q.release;v.knee=q.knee;v.mix=q.mix;v.glue=q.glue;v.autoMakeup=q.autoMakeup;v.warmth=q.warmth;v.detail=liftScale*detailRecommendation(q,strength);glueBands+=q.glue>0.;}
 s.glueLink=glueBands>=2?.5:0.;return s;
}
static double reviewedOutput(const Guess& g,Strength mode,int role){
 ReviewCapture capture;capture.rate=48000.;capture.samples.reserve(96000);
 for(int i=0;i<96000;++i){float x=float(signal(role,i/48000.));capture.samples.push_back({x,-x,0,0});}
 auto candidate=makeSettings(g,mode,4),ref=candidate;for(auto& b:ref.band){b.ratio=1.;b.range=0.;b.glue=b.autoMakeup=b.warmth=b.detail=0.;}
 Guess softer=g,extras;softenRecommendation(softer,extras,4);OutputReview review(std::move(capture),ref,candidate,makeSettings(softer,mode,4,.65),false,mode);
 while(!review.advance(4096,100.)){}check(review.acceptable(),"learned recommendation accepted by actual output reviewer");return review.chosen().rmsDb()-review.reference().rmsDb();
}
static double output(const Settings& s,int role,double sr){auto e=std::make_unique<Engine>(),ref=std::make_unique<Engine>();auto dry=s;dry.masterMix=0.;ref->reset(sr);ref->set(dry);e->reset(sr);e->set(s);double in=0,out=0;for(int i=0;i<int(5*sr);++i){double t=i/sr,x=signal(role,t);auto y=e->tick(x,-x,0,0,false),z=ref->tick(x,-x,0,0,false);check(std::isfinite(y[0])&&std::abs(y[0]+y[1])<1e-9,"finite stereo linked output");if(t>1.5){in+=z[0]*z[0];out+=y[0]*y[0];}}return 10.*std::log10(out/in);}
int main(){try{
 // Exact lower-range compatibility of the transfer function, and a smooth
 // upper range with genuine 24 dB capability on quiet active material.
 for(double level:{-100.,-78.,-70.,-60.,-50.,-40.,-30.,-15.})for(double threshold:{-55.,-32.,-18.})for(double a:{0.,.1,.3,.5,.65}){double x=std::max(0.,threshold-level),knee=x<6.?x*x/12.:x-3.;double noise=std::clamp((level+78.)/18.,0.,1.);double old=std::min(12.,.5*knee)*a*noise*noise*(3.-2.*noise);check(std::abs(DetailState::requested(level,threshold,a)-old)<1e-12,"lower Detail response preserved");}
 check(DetailState::requested(-60.,-18.,1.)==24.,"24 dB ceiling attainable");check(DetailState::requested(-100.,-18.,1.)==0.,"noise floor unchanged");
 for(int role:{1,2,3,4}){auto c=capture(role,48000,4,1.,true);std::array<double,5> rendered{},reviewed{};for(int m=0;m<strengthCount;++m){auto mode=Strength(m);auto g=recommendDetectorAwareInternal(c->d,4,mode,&c->spectrum,cross);check(g.status==GuessStatus::Ready,"captured material selected");guideInternal(g,Instrument::Strings,mode);strengthenInternal(g,mode);int selected=0;for(const auto& q:g.bands)if(q.selected){++selected;check(detailRecommendation(q,mode)>0.&&detailRecommendation(q,mode)<=.65,"occupied band has conservative Lift");if(m==4)check(q.wide&&q.ratio>=6.&&q.range>=10.&&q.mix>=.99,"Heavy uses broad strong dynamics");}check(selected>0,"occupied bands");rendered[m]=output(makeSettings(g,mode,4),role,48000);reviewed[m]=reviewedOutput(g,mode,role);}
 std::cout<<"role "<<role<<": Light/Moderate/Aggressive/Heavy+ output dB "<<rendered[0]<<" / "<<rendered[1]<<" / "<<rendered[2]<<" / "<<rendered[4]<<'\n';std::cout<<"reviewed output "<<reviewed[0]<<" / "<<reviewed[1]<<" / "<<reviewed[2]<<" / "<<reviewed[4]<<" dB\n";check(reviewed[4]<reviewed[1]-2.,"review retains audible Heavy/Moderate separation");check(rendered[4]<rendered[1]-2.,"Heavy produces meaningfully stronger real attenuation than Moderate");check(rendered[2]<rendered[0]-.5,"Aggressive stronger than Light");}
 GuessBand unclassified;unclassified.selected=true;unclassified.source=InternalBand;check(detailRecommendation(unclassified,Strength::Heavy)>0.&&externalDetailRecommendation(unclassified,Strength::Heavy)==0.,"unknown internal material only: external policy preserved");
 std::cout<<"PASS R068 stronger internal output and expanded Detail\n";
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
