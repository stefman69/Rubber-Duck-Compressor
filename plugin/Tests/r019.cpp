#include "../DSP/Learn.h"
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace mb4;
void check(bool c,const char* m){if(!c)throw std::runtime_error(m);}
void lobe(PeakProfile& p,double center,double width,double mainCenter,double mainHeight,double sideHeight){
  for(int k=1;k<Bins;++k){const double f=p.hz(k);p.main[k]+=p.frames*mainHeight*std::exp(-.5*std::pow((f-mainCenter)/width,2));p.side[k]+=p.frames*sideHeight*std::exp(-.5*std::pow((f-center)/width,2));}
}
// End-to-end capture with a broad bass cluster and a taller isolated peak.
struct Recorded { LearnData data; PeakProfile profile; };
std::unique_ptr<Recorded> record(const std::array<double,3>& cross,const FocusPlan& plan={}){
  constexpr double sr=48000.;auto out=std::make_unique<Recorded>();auto learner=std::make_unique<Learner>();auto frame=std::make_unique<SpectrumFrame>();auto fft=std::make_unique<Spectrum>();auto longFFT=std::make_unique<LongSpectrum>();PeakProfile longProfile;frame->rate=sr;auto token=learner->start(cross,plan);Engine e;e.reset(sr);Settings settings;settings.cross=cross;for(int b=0;b<4;++b)if(plan[b].hz>0){settings.band[b].focus=true;settings.band[b].source=ExternalBand;settings.band[b].focusHz=plan[b].hz;settings.band[b].focusQ=plan[b].q;}e.set(settings);
  int pos=0;for(int i=0;i<int(sr*8.05);++i){double t=i/sr,m=.24*std::sin(2*pi*241*t),x=.32*std::sin(2*pi*241*t);for(int j=0;j<7;++j){double hz=54+12*j;double a=std::exp(-.5*std::pow((hz-98)/25,2)),b=std::exp(-.5*std::pow((hz-82)/25,2));m+=.09*a*std::sin(2*pi*hz*t+j*j*.7);x+=.13*b*std::sin(2*pi*hz*t+j*j*.9);}x*=std::fmod(t,.4)<.1;
    if(i%64==0)learner->beginBlock(sr,cross,true,token);AnalysisSample a;e.tick(m,m,x,x,true,&a);learner->push(a);frame->l[pos]=frame->r[pos]=float(m);frame->sl[pos]=frame->sr[pos]=float(x);if(++pos==FFTSize){pos=0;out->profile.add(fft->analyze(*frame),fft->analyze(*frame,true),sr);++frame->sequence;if(longFFT->append(*frame,false))longProfile.add(longFFT->main(),longFFT->side(),sr);}}
  check(learner->take(out->data),"complete audio capture");if(longProfile.frames>=3)out->profile=std::move(longProfile);return out;
}
int main(){try{
  const std::array<double,3> original{120,800,4000};auto p=std::make_unique<PeakProfile>();p->rate=48000;p->frames=40;
  lobe(*p,78,24,103,.65,.63);lobe(*p,241,8,241,1,1);lobe(*p,1500,18,1500,.46,.45);lobe(*p,6500,20,6500,.35,.35);
  auto regions=conflictRegions(*p);for(auto c:regions)std::cout<<"region "<<c.centerHz<<" Hz score="<<c.score<<" width="<<c.widthHz<<" mass="<<c.mass<<'\n';
  check(regions.size()==4,"four distinct regions including shifted broad bass overlap");check(regions[0].centerHz<120,"broad near-height bass lobe outranks narrow tallest peak");
  Guess g;g.status=GuessStatus::Ready;g.transient=true;
  for(int n=1;n<=4;++n){auto cross=proposeCross(*p,g,original,n);auto plan=planFocus(*p,g,cross,n);int chosen=0;bool bass=false;for(auto f:plan)if(f.hz>0){++chosen;bass|=f.hz>65&&f.hz<115;}check(chosen==n,"each active band gets distinct viable focus");check(bass,"broad 90 Hz conflict retained");std::cout<<"PASS "<<n<<" bands: "<<chosen<<" focus regions; bass retained; crossovers "<<cross[0]<<' '<<cross[1]<<' '<<cross[2]<<'\n';}
  p->clear();p->rate=48000;p->frames=40;lobe(*p,90,20,102,.6,.7);lobe(*p,241,9,241,1,1);
  const std::array<double,3> old{280,800,4000};auto next=proposeCross(*p,g,old,4);auto plan=planFocus(*p,g,next,4);check(plan[0].hz>65&&plan[0].hz<115&&plan[1].hz>225&&plan[1].hz<260,"split two bass targets formerly in same band");std::cout<<"PASS two bass targets separated by crossover "<<next[0]<<" Hz\n";
  p->clear();p->rate=48000;p->frames=40;lobe(*p,90,8,180,1,1);check(conflictRegions(*p).empty(),"unrelated narrow peaks do not match");
  p->clear();p->rate=48000;p->frames=40;lobe(*p,90,18,90,1,1);check(conflictRegions(*p).size()==1,"single lobe not duplicated");auto one=planFocus(*p,g,original,4);int n=0;for(auto f:one)n+=f.hz>0;check(n==1,"no forced false focus");std::cout<<"PASS narrow nonoverlap and genuine single candidate\n";
  // Use contiguous real waveform frames through the longer analysis path.
  for(double sr:{44100.,48000.,96000.,192000.}){auto longFft=std::make_unique<LongSpectrum>();auto fr=std::make_unique<SpectrumFrame>();auto profile=std::make_unique<PeakProfile>();fr->rate=sr;fr->resetGeneration=1;fr->routeGeneration=1;
    for(int n=0;n<20;++n){fr->sequence=n+1;for(int i=0;i<FFTSize;++i){const double t=(n*FFTSize+i)/sr;const double v=.22*std::sin(2*pi*65*t)+.20*std::sin(2*pi*105*t)+.4*std::sin(2*pi*241*t);fr->l[i]=fr->r[i]=float(v);fr->sl[i]=fr->sr[i]=float(v*.8);}
      if(longFft->append(*fr,false))profile->add(longFft->main(),longFft->side(),sr);}
    check(profile->frames==5&&profile->fftSize()==LearnFFTSize,"long learning FFT retains resolution");const auto r=conflictRegions(*profile);bool low=false,upper=false,tall=false;for(const auto& c:r){low|=std::abs(c.centerHz-65)<10;upper|=std::abs(c.centerHz-105)<10;tall|=std::abs(c.centerHz-241)<10;}
    check(low&&upper&&tall,"long FFT resolves all three low-frequency conflicts");std::cout<<"PASS long learning FFT at "<<sr<<" Hz / bin spacing "<<sr/LearnFFTSize<<" Hz: 65 / 105 / 241 Hz resolved\n";
    longFft->clear();fr->sequence=1;check(!longFft->append(*fr,false),"first frame incomplete");fr->sequence=3;check(!longFft->append(*fr,false),"dropped frame resets long window");for(int k=4;k<=6;++k){fr->sequence=k;check(longFft->append(*fr,false)==(k==6),"contiguous recovery only");}}
  {auto first=record(original);auto learned=recommend(first->data,&first->profile,original,4);check(learned.status==GuessStatus::Ready,"recorded bass conflicts ready");auto cross=proposeCross(first->profile,learned,original,4);auto focus=planFocus(first->profile,learned,cross,4);adjustFocusStrength(focus,Strength::Aggressive);auto second=record(cross,focus);learned=recommend(second->data,&first->profile,cross,4);adjustStrength(learned,Strength::Aggressive);calibrateFocus(learned,second->data,focus,4);bool bass=false,mid=false;for(auto b:learned.bands)if(b.selected&&b.focus.hz>0){std::cout<<"audio calibrated "<<b.focus.hz<<" Hz depth "<<b.focus.depth<<" dB width "<<b.focus.width<<" oct"<<'\n';bass|=b.focus.hz>=60&&b.focus.hz<=125&&b.focus.width>=.30;mid|=b.focus.hz>=225&&b.focus.hz<=260;}check(bass&&mid,"two-pass real audio bass and taller peak both calibrated");std::cout<<"PASS generated audio two-pass calibration of two bass conflicts\n";}

}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
