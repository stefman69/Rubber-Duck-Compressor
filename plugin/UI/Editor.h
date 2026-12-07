#pragma once
#include <chrono>
#include <initializer_list>
#include <memory>
#include <cstdio>
#include <string>
#include <vector>
#include "Branding.h"
namespace mb4ui {
using namespace iplug;using namespace iplug::igraphics;
// Porcelain cards, mint tiles, deep teal water, lemon and coral accents.
inline const IColor bg(255,185,220,216),panel(255,255,252,239),grid(255,191,218,213),ink(255,23,61,66),muted(255,54,89,92),accent(255,248,204,80),scColor(255,113,58,145),outColor(255,0,104,131),targetColor(255,23,75,117);
inline const IColor tub(255,255,255,251),tubGrid(100,197,216,217),foam(255,255,255,255),waterFill(48,24,158,191),tileGrout(255,235,246,238),tileAlt(255,204,232,224),rim(255,98,154,156);
inline const std::array<IColor,4> colors{{IColor(255,94,148,181),IColor(255,86,151,123),IColor(255,57,115,151),IColor(255,52,122,105)}};
inline const std::array<IColor,4> bandInk{{IColor(255,57,115,151),IColor(255,52,122,105),IColor(255,48,99,137),IColor(255,40,103,87)}};
inline constexpr float plotL=39,plotT=112,plotR=1001,plotB=446;
inline IText text(float size,const IColor& c=ink){return IText(size,c,"Roboto-Regular");}
inline void label(IGraphics& g,const IRECT& r,const char* s,float size=13,const IColor& c=ink){g.DrawText(text(size,c),s,r);}
inline void plaque(IGraphics& g,const IRECT& r,const char* s,float size=13,const IColor& c=ink){g.FillRoundRect(panel,r,3);label(g,r,s,size,c);}
inline void line(IGraphics& g,const IColor& c,float x,float y,float xx,float yy,float w=1){g.DrawLine(c,x,y,xx,yy,nullptr,w);}
inline float reductionPosition(float db){db=std::clamp(db,0.f,120.f);return db<=24?.70f*db/24.f:.70f+.30f*(db-24)/96.f;}
inline int countOf(MB4Dynamics& p){return std::clamp(int(p.GetParam(BandCount)->Value()),1,4);}
inline std::array<double,3> crossOf(MB4Dynamics& p){return {p.GetParam(X1)->Value(),p.GetParam(X2)->Value(),p.GetParam(X3)->Value()};}
// Use the same host notification sequence for menu choices and learned settings.
inline bool writeParam(MB4Dynamics& p,int id,double value){auto* par=p.GetParam(id);const double norm=par->ToNormalized(std::clamp(value,par->GetMin(),par->GetMax()));
  p.BeginInformHostOfParamChangeFromUI(id);p.SendParameterValueFromUI(id,norm);p.EndInformHostOfParamChangeFromUI(id);
  p.SendParameterValueFromDelegate(id,par->GetNormalized(),true);return std::abs(par->GetNormalized()-norm)<.001;
}
inline mb4::Band bandOf(MB4Dynamics& p,int b){mb4::Band q;auto v=[&](int f){return p.GetParam(idx(b,f))->Value();};q.threshold=v(Threshold);q.ratio=v(Ratio);q.knee=v(Knee);q.range=v(Range);q.mix=v(Mix)/100.;q.source=int(v(Detector));q.bypass=v(Bypass)!=0;q.warmth=p.GetParam(warmthIdx(b))->Value()/100.;q.autoMakeup=p.GetParam(autoMakeupIdx(b))->Value()/100.;q.glue=p.GetParam(glueIdx(b))->Value();q.spectral=(q.source==mb4::InternalBand&&p.GetParam(wideIdx(b))->Value()==0.)||(q.source>=mb4::ExternalBand&&p.GetParam(spectralIdx(b))->Value()!=0);q.focus=p.GetParam(focusIdx(b,FocusEnable))->Value()!=0;q.focusHz=p.GetParam(focusIdx(b,FocusHz))->Value();q.focusQ=p.GetParam(focusIdx(b,FocusQ))->Value();q.focusDepth=p.GetParam(focusIdx(b,FocusDepth))->Value();q.focusWidth=p.GetParam(widthIdx(b))->Value();q.focusFlat=p.GetParam(shapeIdx(b))->Value()!=0;q.focusThreshold=p.GetParam(focusThresholdIdx(b))->Value();q.focusRatio=p.GetParam(focusRatioIdx(b))->Value();return q;}
struct Display {
  mb4::Spectrum fft;mb4::SpectrumFrame frame;std::array<float,mb4::Bins> spec{},sideSpec{},outputSpec{};mb4::MeterValues meters{};mb4::SpectralValues spectralGains{},internalCenters{};mb4::Quad glueGains{},makeupGains{};
  double rate=48000;unsigned seq=0,mask=0;bool valid=false,live=false,showSide=true,duplicate=false,showDucks=DuckPreference::load();std::filesystem::path duckPrefPath=DuckPreference::path();unsigned resetSeen=0,captureRoute=0,captureReset=0;bool captureContextKnown=false;using Clock=std::chrono::steady_clock;Clock::time_point last=Clock::now(),lastSpectrum=last;
  mb4::PeakProfile profile,longProfile;std::unique_ptr<mb4::LongSpectrum> longFFT;mb4::Guess guess,optionalGuess;unsigned token=0,pendingExtras=0;bool extrasOnly=false,optionalGuessReady=false;bool hasGuess=false,appliedGuess=false,editedDuringLearn=false,secondPass=false,internal=false,manualPending=false;std::array<double,NumParams> before{};std::array<double,3> proposed{};mb4::FocusPlan focusPlan{};int learnedCount=4;std::string learnStatus="Waiting for audio"; IControl* strengthControl=nullptr;IControl* graphControl=nullptr;bool strengthVisible=false,attached=false;
  // Per-instance safety: the global Auto Apply preference is not permission to
  // overwrite compression restored by a host or manually changed by the user.
  bool settingsKnown=false,settingsProtected=false;unsigned restoreSeen=0;
  std::array<double,NumParams> knownSettings{};
  std::array<std::vector<IControl*>,4> controls;int shownCount=0;
  Display(){spec.fill(-120);sideSpec.fill(-120);outputSpec.fill(-120);}
  static std::array<double,NumParams> params(MB4Dynamics& p){std::array<double,NumParams> values{};for(int i=0;i<NumParams;++i)values[i]=p.GetParam(i)->Value();return values;}
  static bool compressionUnchanged(const std::array<double,NumParams>& a,const std::array<double,NumParams>& b){
    for(int i=0;i<NumParams;++i){if(i==Output||i==MasterMix||(i>=AutoExtrasStart&&i<WideStart))continue;bool makeup=false;for(int k=0;k<4;++k)makeup|=i==idx(k,Makeup);if(makeup)continue;const double tolerance=i<3?.51:1e-5;if(std::abs(a[i]-b[i])>tolerance)return false;}return true;
  }
  // Consume host restoration on the main thread, not inside the decoder.
  bool observeRestore(MB4Dynamics& p){
    const auto generation=p.restoredState.load(std::memory_order_acquire);
    if(generation==restoreSeen)return false;
    restoreSeen=generation;captureContextKnown=false;p.learner.cancel();token=0;manualPending=false;secondPass=false;
    hasGuess=false;appliedGuess=false;editedDuringLearn=false;pendingExtras=0;extrasOnly=false;optionalGuessReady=false;guess={};optionalGuess={};focusPlan={};
    profile.clear();longProfile.clear();if(longFFT)longFFT->clear();
    settingsKnown=true;settingsProtected=true;knownSettings=params(p);p.learnAttempted=true;
    learnStatus="Session restored - Learn / relearn to change";return true;
  }
  void rearm(MB4Dynamics& p){observeRestore(p);settingsKnown=true;settingsProtected=false;knownSettings=params(p);p.learnAttempted=false;}
  void observeSettings(MB4Dynamics& p){
    if(observeRestore(p))return;
    const auto current=params(p);
    if(!settingsKnown){
      settingsKnown=true;
      for(int i=0;i<NumParams;++i)knownSettings[i]=p.GetParam(i)->GetDefault();
      // Band count alone is an allowed choice on a fresh instance. The learner
      // never changes it. All other restored settings (including trim) count.
      knownSettings[BandCount]=current[BandCount];
      for(int i=0;i<NumParams;++i){if(i>=AutoExtrasStart&&i<WideStart)continue;const double tol=i<3?.51:1e-5;
        if(std::abs(knownSettings[i]-current[i])>tol){settingsProtected=true;break;}}
      if(!settingsProtected)knownSettings=current;
    }else if(!settingsProtected){
      if(!token&&!p.learnAttempted)knownSettings[BandCount]=current[BandCount];
      if(!compressionUnchanged(knownSettings,current))settingsProtected=true;
    }
    if(settingsProtected){
      if(token&&!extrasOnly)editedDuringLearn=true;
      else if(!token&&!hasGuess&&!pendingExtras){p.learnAttempted=true;learnStatus="Settings kept - Learn / relearn to change";}
    }
  }
  void detach(){attached=false;for(auto& v:controls)v.clear();shownCount=0;strengthControl=nullptr;graphControl=nullptr;strengthVisible=false;}
  void syncCount(MB4Dynamics& p){if(!attached&&!strengthControl&&controls[0].empty())return;int n=countOf(p);if(n==shownCount)return;shownCount=n;for(int i=0;i<4;++i)for(auto* c:controls[i])c->Hide(i!=n-1);if(p.audition.load()>=n)p.audition.store(-1);}
  void syncStrength(MB4Dynamics& p){if(strengthControl&&strengthVisible!=p.autoApplyLearn){strengthVisible=p.autoApplyLearn;strengthControl->Hide(!strengthVisible);}}
  void start(MB4Dynamics& p,bool explicitRequest=true,bool onlyExtras=false){if(!onlyExtras){if(explicitRequest)rearm(p);else if(settingsProtected)return;}extrasOnly=onlyExtras;optionalGuessReady=false;optionalGuess={};manualPending=false;captureRoute=p.telemetry.routeVersion();captureReset=p.telemetry.resetVersion();captureContextKnown=true;internal=onlyExtras||(!p.externalSeen&&!sideSignal());p.learner.cancel();for(int i=0;i<4;++i)if(!p.telemetry.popNext(frame))break;mb4::LearnData stale;p.learner.take(stale);profile.clear();longProfile.clear();if(!longFFT)longFFT=std::make_unique<mb4::LongSpectrum>();longFFT->clear();guess={};focusPlan={};hasGuess=false;appliedGuess=false;editedDuringLearn=false;secondPass=false;before=params(p);proposed=crossOf(p);learnedCount=countOf(p);token=p.learner.start(internal);p.learnAttempted=true;learnStatus=onlyExtras?"Learning: optional effects only":internal?"Learning: main audio dynamics":"Learning: analyzing overlap / peaks";}
  void cancel(MB4Dynamics& p){pendingExtras=0;extrasOnly=false;optionalGuessReady=false;captureContextKnown=false;manualPending=false;p.learner.cancel();token=0;secondPass=false;learnStatus="Learning canceled";}
  bool sameLayout(MB4Dynamics& p)const{if(countOf(p)!=learnedCount)return false;auto x=crossOf(p);for(int i=0;i<3;++i)if(std::abs(x[i]-before[i])>.51)return false;return true;}
  static mb4::ExtraPermissions extraPermissions(MB4Dynamics& p){return {p.GetParam(AutoGlue)->Value()!=0.,p.GetParam(AutoRecovery)->Value()!=0.,p.GetParam(AutoWarmth)->Value()!=0.};}
  // Explicit opt-in requests an effects-only capture when no current safe
  // recommendation exists. No automatic core edits are authorized by this.
  const mb4::GuessBand& extraBand(int b)const{return optionalGuessReady?optionalGuess.bands[b]:guess.bands[b];}
  bool applyOptional(MB4Dynamics& p,unsigned mask){
    bool failed=false;for(int b=0;b<learnedCount;++b){const auto writes=mb4::extraWrites(extraBand(b),internal||optionalGuessReady,extraPermissions(p));const int ids[]={glueIdx(b),autoMakeupIdx(b),warmthIdx(b)};for(int k=0;k<3;++k)if((mask&(1u<<k))&&writes[k].enabled)failed|=!writeParam(p,ids[k],writes[k].value);}
    p.SendCurrentParamValuesFromDelegate();before=params(p);knownSettings=before;settingsKnown=true;
    if(failed){appliedGuess=false;settingsProtected=true;}
    learnStatus=failed?"Auto effects - check host values":"Auto effects applied - core settings kept";return !failed;
  }
  void toggleExtra(MB4Dynamics& p,int id){
    observeSettings(p);validateCaptureContext(p);const bool enable=p.GetParam(id)->Value()==0.;
    if(!writeParam(p,id,enable)){learnStatus="Auto option - check host value";return;}
    const unsigned bit=1u<<(id==AutoGlue?0:id==AutoRecovery?1:2);
    if(!enable){pendingExtras&=~bit;if(extrasOnly&&!pendingExtras&&token)cancel(p);learnStatus="Auto option off - current amount kept";return;}
    if(!settingsProtected&&!token&&hasGuess&&appliedGuess&&(internal||optionalGuessReady)&&sameLayout(p)&&compressionUnchanged(knownSettings,params(p))){applyOptional(p,bit);return;}
    pendingExtras|=bit;learnStatus=token?"Auto effect queued for current analysis":"Auto effect on - play audio to learn";
  }
  void apply(MB4Dynamics& p){if(observeRestore(p)||!validateCaptureContext(p)||!hasGuess)return;if(!sameLayout(p)){hasGuess=false;learnStatus="Band layout changed - relearn";return;}
    int changed=0,failed=0,selected=0,focused=0;auto change=[&](int id,double value){const double old=p.GetParam(id)->Value();if(!writeParam(p,id,value))++failed;if(std::abs(old-p.GetParam(id)->Value())>.00001)++changed;};
    for(int i:mb4::boundaryIndices(learnedCount))if(i>=0)change(i,proposed[i]);
    for(int b=0;b<learnedCount;++b){const auto& q=guess.bands[b];change(idx(b,Solo),0);if(internal)change(wideIdx(b),q.selected&&q.wide);const auto extras=mb4::extraWrites(extraBand(b),internal||optionalGuessReady,extraPermissions(p));const int ids[]={glueIdx(b),autoMakeupIdx(b),warmthIdx(b)};for(int k=0;k<3;++k)if(extras[k].enabled)change(ids[k],extras[k].value);if(!q.selected){change(idx(b,Ratio),1);change(idx(b,Detector),internal?mb4::InternalBand:mb4::ExternalBand);change(focusIdx(b,FocusEnable),0);continue;}
      ++selected;change(idx(b,Threshold),q.threshold);change(idx(b,Ratio),q.ratio);change(idx(b,Attack),q.attack);change(idx(b,Release),q.release);change(idx(b,Knee),q.knee);change(idx(b,Range),q.range);change(idx(b,Detector),q.source);change(idx(b,Mode),0);change(idx(b,Mix),q.source<mb4::ExternalBand?q.mix*100.:100.);change(idx(b,Bypass),0);
      if(q.focus.hz>0){change(focusIdx(b,FocusHz),q.focus.hz);change(focusIdx(b,FocusQ),q.focus.q);change(focusIdx(b,FocusDepth),q.focus.depth);change(widthIdx(b),q.focus.width);change(shapeIdx(b),0);change(focusThresholdIdx(b),q.threshold);change(focusRatioIdx(b),q.ratio);change(focusIdx(b,FocusEnable),1);++focused;}else change(focusIdx(b,FocusEnable),0);}


    pendingExtras=0;p.SendCurrentParamValuesFromDelegate();before=params(p);knownSettings=before;settingsKnown=true;appliedGuess=failed==0;if(failed)settingsProtected=true;char t[128];std::snprintf(t,sizeof(t),"Applied %d bands / %d changes / %d focus%s%s",selected,changed,focused,failed?" - check host values":"",p.GetParam(MasterMix)->Value()<1?" - Master Mix is 0":"");learnStatus=t;
  }
  void sourceChanged(MB4Dynamics& p){const bool wasExtras=extrasOnly;extrasOnly=false;optionalGuessReady=false;captureContextKnown=false;manualPending|=token&&!p.autoApplyLearn&&!wasExtras;p.learner.cancel();token=0;secondPass=false;hasGuess=false;appliedGuess=false;profile.clear();longProfile.clear();if(longFFT)longFFT->clear();p.learnAttempted=settingsProtected;learnStatus=settingsProtected?"Settings kept - Learn / relearn to change":"Source changed - waiting for audio";}
  // Capture and cached recommendations belong to one audio context. Check at
  // every consumption site, not only on graph polling (transport can stop
  // between an idle tick and a menu action).
  bool validateCaptureContext(MB4Dynamics& p){
    if(!captureContextKnown)return true;
    if(captureRoute==p.telemetry.routeVersion()&&captureReset==p.telemetry.resetVersion())return true;
    const bool routeChanged=captureRoute!=p.telemetry.routeVersion();
    if(token||routeChanged){
      const bool currentEdit=editedDuringLearn||(token&&!compressionUnchanged(before,params(p)));
      if(extrasOnly&&currentEdit)pendingExtras=0;
      const bool edited=settingsProtected||currentEdit;
      if(edited)settingsProtected=true;
      sourceChanged(p);
      if(edited){manualPending=false;p.learnAttempted=true;learnStatus="Manual edits retained after audio change";}
    }else{
      captureContextKnown=false;hasGuess=false;appliedGuess=false;optionalGuessReady=false;profile.clear();longProfile.clear();if(longFFT)longFFT->clear();
      learnStatus="Audio reset - previous settings kept";
    }
    return false;
  }
  void updateLearn(MB4Dynamics& p){observeSettings(p);if(!validateCaptureContext(p))return;if(!token){if(hasGuess&&!appliedGuess&&!sameLayout(p)){hasGuess=false;learnStatus="Band layout changed - relearn";}if(live&&std::max(meters[0],meters[1])>mb4::amp(-75)){if(!settingsProtected&&(p.autoApplyLearn||manualPending)&&!p.learnAttempted&&(!p.externalSeen||sideSignal()))start(p,false);else if(pendingExtras)start(p,false,true);}return;}
    const auto current=params(p);editedDuringLearn|=!compressionUnchanged(before,current);if(!sameLayout(p)){cancel(p);hasGuess=false;learnStatus="Band layout changed - relearn";return;}
    mb4::LearnData result;if(p.learner.take(result)&&result.token==token){if(!validateCaptureContext(p))return;const bool useLong=(!secondPass||internal)&&longProfile.frames>=3;const auto* signalSpectrum=useLong&&longProfile.rate>0.&&longProfile.frames*double(longProfile.fftSize())>=longProfile.rate?&longProfile:&profile;if(internal)guess=mb4::recommendDetectorAwareInternal(result,learnedCount,p.strength,signalSpectrum,proposed);if(useLong)profile=std::move(longProfile);if(!internal)guess=mb4::recommend(result,&profile,proposed,learnedCount);if(!internal)mb4::adjustStrength(guess,p.strength);hasGuess=guess.status==mb4::GuessStatus::Ready;
      if(!validateCaptureContext(p))return;
      p.learner.cancel();token=0;
      if(extrasOnly){
        extrasOnly=false;const unsigned mask=pendingExtras;pendingExtras=0;
        if(hasGuess&&!editedDuringLearn&&compressionUnchanged(before,params(p)))applyOptional(p,mask);
        else learnStatus=hasGuess?"Manual edits kept - re-enable auto effect to learn":"Not enough main audio for auto effects";
        hasGuess=false;appliedGuess=false;optionalGuessReady=false;return;
      }
      if(!hasGuess){if(p.autoApplyLearn&&!editedDuringLearn&&guess.status==mb4::GuessStatus::NoSignal)p.learnAttempted=false;learnStatus=guess.status==mb4::GuessStatus::NoSignal?"Not enough audio - relearn":"No useful spectral overlap";return;}
      if(!validateCaptureContext(p))return;
      if(!secondPass){auto candidate=mb4::proposeCross(profile,guess,proposed,learnedCount);if(!internal){focusPlan=mb4::planFocus(profile,guess,candidate,learnedCount);mb4::adjustFocusStrength(focusPlan,p.strength);}bool any=false;for(auto& f:focusPlan)any|=f.hz>0;if(candidate!=proposed||any){proposed=candidate;secondPass=true;hasGuess=false;if(internal){for(int i=0;i<4;++i)if(!p.telemetry.popNext(frame))break;profile.clear();longProfile.clear();if(longFFT)longFFT->clear();}token=p.learner.start(proposed,focusPlan,internal);learnStatus="Learning: calibrating crossovers / focus";return;}}
      if(secondPass&&!internal)mb4::calibrateFocus(guess,result,focusPlan,learnedCount);
      if(!internal){optionalGuess=mb4::recommendMainExtras(result,learnedCount,p.strength,&profile,proposed);optionalGuessReady=optionalGuess.status==mb4::GuessStatus::Ready;}
      observeSettings(p);if(!validateCaptureContext(p)||!hasGuess)return;
      editedDuringLearn|=!compressionUnchanged(before,params(p));
      if(p.autoApplyLearn&&!settingsProtected&&!editedDuringLearn&&(internal||mask))apply(p);else if(pendingExtras&&!editedDuringLearn&&sameLayout(p)){const auto requested=pendingExtras;pendingExtras=0;if(internal||optionalGuessReady)applyOptional(p,requested);else pendingExtras=requested;}else {if(editedDuringLearn)pendingExtras=0;learnStatus=editedDuringLearn?"Manual compression edits kept - guess ready": "Guess ready - Settings > Apply recommendation";}
    }else{char t[96];std::snprintf(t,sizeof(t),"Learning %s: %d%%",extrasOnly?"optional effects":secondPass?"crossovers / focus":internal?"main audio dynamics":"sidechain peaks",p.learner.percent());learnStatus=t;}}
  void poll(MB4Dynamics& p){auto& t=p.telemetry;auto now=Clock::now();auto s=t.meters(meters);if(s!=seq){seq=s;last=now;live=true;}if(now-last>std::chrono::milliseconds(500)){meters.fill(0);live=false;}
    validateCaptureContext(p);duplicate=t.duplicateSide();spectralGains=t.spectralGains();internalCenters=t.internalCenters();glueGains=t.glueGains();makeupGains=t.makeupGains();
    if(!t.transportRunning()){live=false;valid=false;mask=0;meters.fill(0);spec.fill(-120);sideSpec.fill(-120);outputSpec.fill(-120);for(int n=0;n<4&&t.popNext(frame);++n){}return;}
    mask=live?t.sideChannels():0;
    const unsigned route=t.routeVersion(), epoch=t.resetVersion();if(epoch!=resetSeen){resetSeen=epoch;valid=false;spec.fill(-120);sideSpec.fill(-120);outputSpec.fill(-120);if(longFFT)longFFT->clear();}
    if(p.sourceWatch.observeRoute(route)){p.externalSeen=false;sourceChanged(p);}
    if(live&&sideSignal()&&!p.externalSeen){p.externalSeen=true;if((p.autoApplyLearn||token)&&!extrasOnly)sourceChanged(p);}
    for(int n=0;n<4&&t.popNext(frame);++n){if(frame.routeGeneration!=route||frame.resetGeneration!=epoch)continue;if(!attached&&!(mask&&(p.autoApplyLearn||token))&&!(token&&internal))continue;auto next=fft.analyze(frame);std::array<float,mb4::Bins> side{};if(mask)side=fft.analyze(frame,true);else side.fill(-160);if(p.autoApplyLearn&&mask&&p.sourceWatch.observeSpectrum(side,frame.rate)&&!token)sourceChanged(p);if(token&&(!secondPass||internal)){profile.add(next,internal?next:side,frame.rate);if(longFFT&&longFFT->append(frame,internal)){auto main=longFFT->main();if(internal)longProfile.add(main,main,frame.rate);else longProfile.add(main,longFFT->side(),frame.rate);} }spec=next;sideSpec=side;if(attached)outputSpec=fft.analyzeOutput(frame);rate=frame.rate;valid=true;lastSpectrum=now;}
    if(!mask)sideSpec.fill(-120);
    if(now-lastSpectrum>std::chrono::milliseconds(500)){spec.fill(-120);sideSpec.fill(-120);outputSpec.fill(-120);valid=false;}
  }
  void pump(MB4Dynamics& p){observeSettings(p);poll(p);updateLearn(p);syncCount(p);syncStrength(p);if(graphControl)graphControl->SetDirty(false); }
  bool sideSignal()const{return mask&&std::max(meters[8],meters[9])>mb4::amp(-90);}
};
class Graph final:public IControl {
  MB4Dynamics& plug;Display& d;
  IBitmap duck,bubble;BubbleMotion bubbles;std::array<DuckMotion,4> riders{};Display::Clock::time_point lastDuck=Display::Clock::now();
  int active=-1,menuBand=-1,focusDrag=-1,widthDrag=-1;double menuHz=1000,dragHz=0,dragDepth=0,dragWidth=0;float downX=0,downY=0;
  static constexpr std::array<double,8> widths{0,.125,.25,.5,.75,1,1.5,2};
  template<class M> static auto middle(const M& m,int)->decltype(bool(m.M)){return m.M;}
  template<class M> static bool middle(const M&,long){return false;}
  static constexpr std::array<double,21> focusThresholds{-120,-114,-108,-102,-96,-90,-84,-78,-72,-66,-60,-54,-48,-42,-36,-30,-24,-18,-12,-6,0};
  static constexpr std::array<double,10> focusRatios{1,1.5,2,3,4,6,8,12,16,20};
  static constexpr std::array<double,7> qs{.5,1,2,3,4,8,12};
  static constexpr std::array<double,19> depths{3,6,9,12,15,18,24,30,36,42,48,54,60,70,80,90,100,110,120};
  double center(int b)const{return mb4::focusCenter(plug.GetParam(focusIdx(b,FocusHz))->Value(),crossOf(plug),countOf(plug),b,d.rate);}
  void focusMenu(float x,float y){menuHz=mb4::graphFrequency((x-mRECT.L)/mRECT.W());menuBand=mb4::bandAt(menuHz,crossOf(plug),countOf(plug));auto q=bandOf(plug,menuBand);auto& menu=GetUI()->GetPromptMenu();menu.Clear();char name[96];std::snprintf(name,sizeof(name),"Band %d: focus at %.0f Hz",menuBand+1,menuHz);menu.AddItem(new IPopupMenu::Item(name,0,701),-1);menu.AddItem(new IPopupMenu::Item(q.focus?"Disable Focus":"Enable Focus",0,702),-1);
    auto* qm=new IPopupMenu();auto* dm=new IPopupMenu();for(int i=0;i<7;++i){char t[24];std::snprintf(t,sizeof(t),"Q %.2g",qs[i]);qm->AddItem(new IPopupMenu::Item(t,std::abs(q.focusQ-qs[i])<.01?IPopupMenu::Item::kChecked:0,710+i),-1);}for(int i=0;i<int(depths.size());++i){char t[24];std::snprintf(t,sizeof(t),"%.0f dB",depths[i]);dm->AddItem(new IPopupMenu::Item(t,std::abs(q.focusDepth-depths[i])<.01?IPopupMenu::Item::kChecked:0,720+i),-1);}menu.AddItem(new IPopupMenu::Item("Focus Q",qm),-1);menu.AddItem(new IPopupMenu::Item("Maximum extra cut",dm),-1);auto* wm=new IPopupMenu();for(int i=0;i<int(widths.size());++i){char t[40];if(i==0)std::snprintf(t,sizeof(t),"Original bell (zero width)");else std::snprintf(t,sizeof(t),"%.3g octaves",widths[i]);wm->AddItem(new IPopupMenu::Item(t,std::abs(q.focusWidth-widths[i])<.006?IPopupMenu::Item::kChecked:0,750+i),-1);}menu.AddItem(new IPopupMenu::Item("Valley width",wm),-1);auto* sm=new IPopupMenu();sm->AddItem(new IPopupMenu::Item("Rounded valley",!q.focusFlat?IPopupMenu::Item::kChecked:0,770),-1);sm->AddItem(new IPopupMenu::Item("Flat bottom",q.focusFlat?IPopupMenu::Item::kChecked:0,771),-1);menu.AddItem(new IPopupMenu::Item("Focus shape",sm),-1);
    auto* tm=new IPopupMenu();auto* rm=new IPopupMenu();char title[64];
    for(int i=0;i<int(focusThresholds.size());++i){char t[32];std::snprintf(t,sizeof(t),"%.0f dB",focusThresholds[i]);tm->AddItem(new IPopupMenu::Item(t,std::abs(q.focusThreshold-focusThresholds[i])<.05?IPopupMenu::Item::kChecked:0,800+i),-1);}
    for(int i=0;i<int(focusRatios.size());++i){char t[32];std::snprintf(t,sizeof(t),"%.1f:1",focusRatios[i]);rm->AddItem(new IPopupMenu::Item(t,std::abs(q.focusRatio-focusRatios[i])<.05?IPopupMenu::Item::kChecked:0,830+i),-1);}
    std::snprintf(title,sizeof(title),"Focus threshold (%.1f dB)",q.focusThreshold);menu.AddItem(new IPopupMenu::Item(title,tm),-1);
    std::snprintf(title,sizeof(title),"Focus ratio (%.1f:1)",q.focusRatio);menu.AddItem(new IPopupMenu::Item(title,rm),-1);
    menu.AddItem(new IPopupMenu::Item("Copy band threshold and ratio to focus",0,850),-1);GetUI()->CreatePopupMenu(*this,menu,IRECT(x,y,x+1,y+1));}

  float px(double hz)const{return mRECT.L+float(mb4::graphPosition(hz))*mRECT.W();}
  float py(double db)const{return mRECT.B-24-float(waterPosition(db))*(mRECT.H()-42);}
  float sy(double db)const{return mRECT.T+18+float(triggerPosition(db))*(mRECT.H()-42);}
  float focusY(double depth)const{return mRECT.T+61+float(std::clamp(depth/mb4::maxFocusDepth,0.,1.))*(mRECT.H()-87);}
  int hitFocus(float x,float y)const{int best=-1;float dist=18;for(int b=0;b<countOf(plug);++b){const auto q=bandOf(plug,b);if(!q.focus)continue;const float d=std::hypot(x-px(center(b)),y-focusY(q.focusDepth));if(d<dist){dist=d;best=b;}}return best;}
  void send(int id,double value){auto* p=plug.GetParam(id);plug.SendParameterValueFromUI(id,p->ToNormalized(std::clamp(value,p->GetMin(),p->GetMax())));plug.SendParameterValueFromDelegate(id,p->GetNormalized(),true);}
  void drag(float x,float y){if(widthDrag>=0){send(widthIdx(widthDrag),dragWidth+(downY-y)*mb4::maxFocusWidth/120.);return;}if(focusDrag>=0){const int b=focusDrag;const double f=mb4::graphFrequency(mb4::graphPosition(dragHz)+(x-downX)/mRECT.W());const double depth=dragDepth+(y-downY)*mb4::maxFocusDepth/(mRECT.H()-87);if(x!=downX||std::abs(plug.GetParam(focusIdx(b,FocusHz))->Value()-dragHz)>.01)send(focusIdx(b,FocusHz),mb4::focusCenter(f,crossOf(plug),countOf(plug),b,d.rate));if(y!=downY||std::abs(plug.GetParam(focusIdx(b,FocusDepth))->Value()-dragDepth)>.01)send(focusIdx(b,FocusDepth),depth);return;}if(active>=0)send(active,mb4::graphFrequency((x-mRECT.L)/mRECT.W()));}

public:
  Graph(const IRECT& r,MB4Dynamics& p,Display& v,const IBitmap& art,const IBitmap& soap):IControl(r),plug(p),d(v),duck(art),bubble(soap){}
  bool IsDirty() override {return true;}
  void OnMouseDown(float x,float y,const IMouseMod& m) override {if(m.R){focusMenu(x,y);return;}if(middle(m,0)||(m.L&&m.S)){int b=hitFocus(x,y);if(b<0){b=mb4::bandAt(mb4::graphFrequency((x-mRECT.L)/mRECT.W()),crossOf(plug),countOf(plug));if(!bandOf(plug,b).focus||std::abs(x-px(center(b)))>30)return;}widthDrag=b;downY=y;dragWidth=plug.GetParam(widthIdx(b))->Value();plug.BeginInformHostOfParamChangeFromUI(widthIdx(b));return;}if(!m.L)return;active=-1;focusDrag=hitFocus(x,y);if(focusDrag>=0){downX=x;downY=y;dragHz=center(focusDrag);dragDepth=plug.GetParam(focusIdx(focusDrag,FocusDepth))->Value();plug.BeginInformHostOfParamChangeFromUI(focusIdx(focusDrag,FocusHz));plug.BeginInformHostOfParamChangeFromUI(focusIdx(focusDrag,FocusDepth));return;}float distance=1e9;
    for(int j:mb4::boundaryIndices(countOf(plug))){if(j<0)continue;float a=std::abs(x-px(plug.GetParam(j)->Value()));if(a<distance){distance=a;active=j;}}if(distance>24)active=-1;if(active>=0)plug.BeginInformHostOfParamChangeFromUI(active);}
  void OnPopupMenuSelection(IPopupMenu* menu,int) override{if(!menu||menuBand<0||menuBand>=countOf(plug))return;auto* item=menu->GetChosenItem();if(!item)return;const int tag=item->GetTag(),b=menuBand;if(tag==701){writeParam(plug,focusIdx(b,FocusHz),menuHz);writeParam(plug,focusIdx(b,FocusEnable),1);}else if(tag==702)writeParam(plug,focusIdx(b,FocusEnable),!bandOf(plug,b).focus);else if(tag>=710&&tag<717)writeParam(plug,focusIdx(b,FocusQ),qs[tag-710]);else if(tag>=720&&tag<720+int(depths.size()))writeParam(plug,focusIdx(b,FocusDepth),depths[tag-720]);else if(tag>=750&&tag<750+int(widths.size()))writeParam(plug,widthIdx(b),widths[tag-750]);else if(tag==770||tag==771)writeParam(plug,shapeIdx(b),tag-770);else if(tag>=800&&tag<800+int(focusThresholds.size()))writeParam(plug,focusThresholdIdx(b),focusThresholds[tag-800]);else if(tag>=830&&tag<830+int(focusRatios.size()))writeParam(plug,focusRatioIdx(b),focusRatios[tag-830]);else if(tag==850){auto q=bandOf(plug,b);writeParam(plug,focusThresholdIdx(b),q.threshold);writeParam(plug,focusRatioIdx(b),q.ratio);}SetDirty(false);}
  void OnMouseDrag(float x,float y,float,float,const IMouseMod&) override {drag(x,y);}
  void OnMouseWheel(float x,float y,const IMouseMod&,float delta) override {if(!std::isfinite(delta)||delta==0)return;int b=hitFocus(x,y);if(b<0){b=mb4::bandAt(mb4::graphFrequency((x-mRECT.L)/mRECT.W()),crossOf(plug),countOf(plug));if(!bandOf(plug,b).focus||std::abs(x-px(center(b)))>30)return;}auto q=bandOf(plug,b);writeParam(plug,focusIdx(b,FocusQ),std::clamp(q.focusQ*std::pow(1.15,std::clamp(double(delta),-12.,12.)),.35,12.));SetDirty(false);}
  void OnMouseUp(float,float,const IMouseMod&) override {if(active>=0)plug.EndInformHostOfParamChangeFromUI(active);if(focusDrag>=0){plug.EndInformHostOfParamChangeFromUI(focusIdx(focusDrag,FocusHz));plug.EndInformHostOfParamChangeFromUI(focusIdx(focusDrag,FocusDepth));}if(widthDrag>=0)plug.EndInformHostOfParamChangeFromUI(widthIdx(widthDrag));active=-1;focusDrag=-1;widthDrag=-1;}
  void Draw(IGraphics& g) override {
    const int count=countOf(plug);const auto boundaries=mb4::boundaryIndices(count);const auto cross=crossOf(plug);g.FillRect(tub,mRECT);float a=mRECT.L;
    std::array<double,4> target{};std::array<mb4::Band,4> bands{};
    for(int j=0;j<count;++j){float b=j==count-1?mRECT.R:px(cross[boundaries[j]]);bands[j]=bandOf(plug,j);const auto& q=bands[j];target[j]=mb4::previewReduction(mb4::db(d.meters[10+j]),q,plug.GetParam(MasterMix)->Value()/100.);if(!d.live||mb4::spectralActive(q))target[j]=0;else if(!q.bypass)target[j]+=mb4::db(1.+q.mix*plug.GetParam(MasterMix)->Value()/100.*(mb4::amp(d.glueGains[j])-1.));
      const bool ext=q.source>=mb4::ExternalBand;float y=ext?sy(q.threshold):py(q.threshold);line(g,ext?scColor:colors[j],a,y,b,y,1.5f);if(d.live){const double detectorDb=mb4::db(d.meters[10+j]);float dy=ext?sy(detectorDb):py(detectorDb);g.FillCircle(ext?scColor:colors[j],(a+b)*.5f,dy,3.5f);}
      a=b;}
    for(int db:{-120,-90,-60,-30,0}){line(g,tubGrid,mRECT.L,py(db),mRECT.R,py(db));char t[16];std::snprintf(t,sizeof(t),"%d dB",db);if(py(db)>mRECT.T+56)label(g,IRECT(mRECT.R-49,py(db)-13,mRECT.R-3,py(db)+2),t,10,muted);if(d.mask&&d.showSide&&sy(db)>mRECT.T+56)label(g,IRECT(mRECT.L+3,sy(db)-6,mRECT.L+46,sy(db)+8),t,10,scColor);}
    for(int hz:{20,50,100,200,500,1000,2000,5000,10000,20000}){float x=px(hz);if(hz==100||hz==1000||hz==10000)line(g,tubGrid,x,mRECT.T+18,x,mRECT.B-24);}
    auto response=[&](double f){const int b=mb4::bandAt(f,cross,count);double v=target[b];if(d.live&&mb4::spectralActive(bands[b])){double local=d.glueGains[b];for(int i=0;i<mb4::spectralCells;++i){const double hz=mb4::spectralHz(i);if(mb4::bandAt(hz,cross,count)==b)local+=mb4::spectralResponse(f,bands[b].source==mb4::InternalBand&&d.internalCenters[i]>0?d.internalCenters[i]:hz,d.spectralGains[i],d.rate,bands[b].source==mb4::InternalBand);}const auto& q=bands[b];if(!q.bypass)v+=mb4::db(1.+q.mix*plug.GetParam(MasterMix)->Value()/100.*(mb4::amp(local)-1.));}if(d.live)for(int j=0;j<count;++j)if(bands[j].focus)v+=mb4::shapedFocusResponse(f,center(j),bands[j].focusQ,bands[j].focusWidth,-d.meters[14+j],d.rate,bands[j].focusFlat);return v;};
    auto now=Display::Clock::now();float dt=std::chrono::duration<float>(now-lastDuck).count();lastDuck=now;
    bubbles.advance(d.valid&&d.live,dt);
    // Measured input and output traces remain exact; foam is decorative.
    auto sampleAt=[&](const std::array<float,mb4::Bins>& spectrum,double f){double k=std::clamp(f*mb4::FFTSize/d.rate,0.,double(mb4::Bins-1));int lo=int(k),hi=std::min(lo+1,mb4::Bins-1);return float(spectrum[lo]+(k-lo)*(spectrum[hi]-spectrum[lo]));};
    auto trace=[&](const std::array<float,mb4::Bins>& spectrum,const IColor& color,float width,int kind){
      bool first=true;float lastX=mRECT.L;g.PathClear();
      for(int x=0;x<=int(mRECT.W());++x){double f=mb4::graphFrequency(x/mRECT.W());if(f>d.rate*.5)break;float val=sampleAt(spectrum,f);if(kind==2)val+=float(response(f));float xx=mRECT.L+x,yy=kind==1?sy(val):py(val);if(first){g.PathMoveTo(xx,yy);first=false;}else if(kind!=2||x%7<4)g.PathLineTo(xx,yy);else g.PathMoveTo(xx,yy);lastX=xx;}
      if(first)return;
      if(kind==3){g.PathLineTo(lastX,mRECT.B-24);g.PathLineTo(mRECT.L,mRECT.B-24);g.PathClose();g.PathFill(waterFill);
        g.PathClear();bool begin=true;for(int x=0;x<=int(mRECT.W());++x){double f=mb4::graphFrequency(x/mRECT.W());if(f>d.rate*.5)break;float yy=py(sampleAt(spectrum,f));if(begin){g.PathMoveTo(mRECT.L+x,yy);begin=false;}else g.PathLineTo(mRECT.L+x,yy);}}
      g.PathStroke(color,width);

    };
    // Layered water fill, using the measured surface as its hard upper bound.
    // Small animated highlights are decorative and remain below that surface.
    auto waterLayer=[&](){
      const int end=std::min(int(mRECT.W()),int(mRECT.W()*mb4::graphPosition(d.rate*.5)));if(end<2)return;
      const float floor=mRECT.B-24;
      auto surface=[&](int x){return py(sampleAt(d.outputSpec,mb4::graphFrequency(x/mRECT.W())));};
      auto fill=[&](float fraction,const IColor& c){g.PathClear();for(int x=0;x<=end;x+=2){const float y=surface(x)+(floor-surface(x))*fraction;if(!x)g.PathMoveTo(mRECT.L+x,y);else g.PathLineTo(mRECT.L+x,y);}g.PathLineTo(mRECT.L+end,surface(end)+(floor-surface(end))*fraction);g.PathLineTo(mRECT.L+end,floor);g.PathLineTo(mRECT.L,floor);g.PathClose();g.PathFill(c);};
      fill(0.f,IColor(86,83,185,220));fill(.35f,IColor(48,40,153,197));fill(.72f,IColor(43,19,112,167));
      // Short specular ripples move with the UI clock; exact data remains on top.
      for(int i=0;i<28;++i){const int x=int((i+.5f)*end/28);const float y=surface(x),room=floor-y;if(room<8)continue;const float length=std::min(13.f,float(end-x-2));if(length<2)continue;const float lift=std::min(room*.30f,4.f+2.f*std::sin(bubbles.phase*2.f+i*1.7f));g.PathClear();g.PathMoveTo(mRECT.L+x,y+lift);for(int j=2;j<=int(length);j+=2){float local=surface(x+j);g.PathLineTo(mRECT.L+x+j,std::min(floor,std::max(local+1.f,y+lift+std::sin(j*.45f+bubbles.phase*2.f))));}g.PathStroke(IColor(125,255,255,255),1.3f);
        // Tiny glints at sharp crests, animated above the water but inside the tub.
        const float rise=std::min(surface(std::max(0,x-8)),surface(std::min(end,x+8)))-y;
        if(rise>4.f){const float phase=.5f+.5f*std::sin(bubbles.phase*3.2f+i*2.4f);const float yy=y-std::min(12.f,rise*.5f)*phase;if(yy>mRECT.T+20)g.FillCircle(IColor(155,101,185,215),mRECT.L+x+2.f*phase,yy,1.2f+phase*.6f);}
      }
    };
    auto foamLayer=[&](){
      const float ceiling=mRECT.T+19.f, floor=mRECT.B-24.f;
      const int end=std::min(int(mRECT.W()),int(mRECT.W()*mb4::graphPosition(d.rate*.5)));if(end<=0)return;
      auto bounds=[&](float x){const double f=mb4::graphFrequency(std::clamp(x/mRECT.W(),0.f,1.f));const float water=py(sampleAt(d.outputSpec,f)),top=std::clamp(py(sampleAt(d.spec,f)),ceiling,floor);return std::array<float,2>{std::min(water,top),water};};
      // Translucent foam field throughout the gap, solid white suds at the
      // lower boundary, then packed multi-bubble sprites above it.
      g.PathClear();for(int x=0;x<=end;++x){if(x%4!=0&&x!=end)continue;const auto b=bounds(float(x));if(x==0)g.PathMoveTo(mRECT.L+x,b[0]);else g.PathLineTo(mRECT.L+x,b[0]);}
      for(int x=end;x>=0;--x){if(x%4!=0&&x!=end)continue;g.PathLineTo(mRECT.L+x,bounds(float(x))[1]);}g.PathClose();g.PathFill(IColor(95,246,254,255));
      // White foam at the base of the gap, then translucent connected bubbles.
      g.PathClear();for(int x=0;x<=end;++x){if(x%4!=0&&x!=end)continue;const auto b=bounds(float(x));const float top=b[1]-GapFoam::backbone(b[1]-b[0]);if(x==0)g.PathMoveTo(mRECT.L+x,top);else g.PathLineTo(mRECT.L+x,top);}
      for(int x=end;x>=0;--x){if(x%4!=0&&x!=end)continue;g.PathLineTo(mRECT.L+x,bounds(float(x))[1]);}g.PathClose();g.PathFill(IColor(255,255,255,255));
      for(int i=0;i<GapFoam::anchors;++i){const float x=(i+.5f)*mRECT.W()/GapFoam::anchors;if(x>end)break;const auto b=bounds(x);const float h=b[1]-b[0];
        for(int layer=0;layer<GapFoam::count(h);++layer){const auto p=GapFoam::sprite(h,i,layer,bubbles);if(p.radius<=0)continue;
          const float xx=std::clamp(x+p.dx,p.radius,end-p.radius);const auto local=bounds(xx);const float localGap=local[1]-local[0];if(localGap<3)continue;
          const float r=std::min(p.radius,localGap*.48f);const float yy=std::clamp(local[1]+p.dy,local[0]+r,local[1]-r);
          if(bubble.IsValid())g.DrawFittedBitmap(bubble,IRECT(mRECT.L+xx-r,yy-r,mRECT.L+xx+r,yy+r));else {g.DrawCircle(rim,mRECT.L+xx,yy,r,nullptr,.8f);g.FillCircle(foam,mRECT.L+xx-r*.35f,yy-r*.35f,r*.22f);}
        }
      }
    };
    if(d.valid&&d.live){
      waterLayer();
      foamLayer();
      trace(d.spec,targetColor,1.4f,2); // always dashed, including unity
      trace(d.outputSpec,outColor,2.f,4);
      trace(d.spec,ink,1.1f,0);
      if(d.mask&&d.showSide)trace(d.sideSpec,scColor,1.6f,1);
    }
    bool showFocusScale=false;for(int b=0;b<count;++b)showFocusScale|=bands[b].focus;
    if(showFocusScale){for(int depth:{0,30,60,90,120}){char t[24];std::snprintf(t,sizeof(t),"F -%d dB",depth);const float y=focusY(depth);if(y>mRECT.T+65&&y<mRECT.B-31)label(g,IRECT(mRECT.R-66,y-8,mRECT.R-3,y+6),t,10,scColor);}}
    // Draw the static maximum-cut curve on a separate 0..-120 dB scale.
    // Its width comes from the same filter response as the audio engine.
    for(int b=0;b<count;++b)if(bands[b].focus){const auto& q=bands[b];const double hz=center(b);const float x=px(hz),y=focusY(q.focusDepth),base=focusY(0);auto color=bandInk[b];std::array<float,PLUG_WIDTH/2+1> ys{};int points=0;for(int k=0;k<=int(mRECT.W())&&points<int(ys.size());k+=2){const double f=mb4::graphFrequency(k/mRECT.W());const float yy=focusY(-mb4::shapedFocusResponse(f,hz,q.focusQ,q.focusWidth,-q.focusDepth,d.rate,q.focusFlat));ys[points++]=yy;}g.PathClear();for(int k=0;k<points;++k){if(!k)g.PathMoveTo(mRECT.L,ys[k]);else g.PathLineTo(mRECT.L+k*2,ys[k]);}g.PathStroke(color,1.4f);
      // Mark the bandpass half-power width independently of the selected depth.
      const double u=1./q.focusQ,lo=(std::sqrt(u*u+4)-u)/2,hi=1./lo,t=std::tan(mb4::pi*hz/d.rate);const float left=px(std::atan(t*lo)*d.rate/mb4::pi),right=px(std::atan(t*hi)*d.rate/mb4::pi);line(g,color,left,base,right,base,2);line(g,color,left,base-3,left,base+3);line(g,color,right,base-3,right,base+3);
      if(q.focusWidth>0){const float fl=px(hz*std::exp2(-q.focusWidth*.5)),fr=px(hz*std::exp2(q.focusWidth*.5));const float wy=q.focusFlat?y:focusY(q.focusDepth*.8);line(g,scColor,fl,wy,fr,wy,1);line(g,scColor,fl,wy-4,fl,wy+4);line(g,scColor,fr,wy-4,fr,wy+4);}g.FillCircle(scColor,x,y,6);}

    // Ducks follow real measured output at each active focus frequency.
    // Visual inertia never changes audio timing or parameter values.
    if(!d.showDucks||!d.live||!d.valid){for(auto& r:riders)r.clear();}
    else for(int b=0;b<4;++b){auto& r=riders[b];if(b>=count||!bands[b].focus||bands[b].bypass){r.clear();continue;}
      const double hz=center(b);const float xx=px(hz),water=py(sampleAt(d.outputSpec,hz));
      r.advance(water,dt);const float left=b==0?mRECT.L:px(cross[boundaries[b-1]]),right=b==count-1?mRECT.R:px(cross[boundaries[b]]);
      // Fit sprite inside the owning band, even in a narrow band; keep the
      // real focus handle at its true frequency, with a small visual tether.
      const float h=std::min(27.f,std::max(1.f,(right-left-6.f)/(float(duckWidth)/duckHeight+.28f))),w=h*duckWidth/duckHeight;
      const float cx=duckAnchor(xx,left,right,w*.5f+h*.14f),cy=std::clamp(r.y-h*.37f,mRECT.T+20+h*.5f,mRECT.B-24-h*.5f);
      if(std::abs(cx-xx)>4.f)line(g,scColor,xx,water,cx,cy+h*.37f,.8f);
      if(duck.IsValid()){g.PathTransformSave();g.PathTransformTranslate(cx,cy);g.PathTransformRotate(r.angle);g.DrawFittedBitmap(duck,IRECT(-w*.5f,-h*.5f,w*.5f,h*.5f));g.PathTransformRestore();}
      else g.FillCircle(accent,cx,cy,5.f);
    }
    for(int b=0;b<count;++b)if(bands[b].focus)g.DrawCircle(scColor,px(center(b)),focusY(bands[b].focusDepth),6.f,nullptr,1.5f);
    for(int j=0;j<count-1;++j){int id=boundaries[j];double hz=cross[id];float x=px(hz);line(g,colors[j],x,mRECT.T+18,x,mRECT.B-24,2);g.FillCircle(colors[j],x,mRECT.T+29,6);char s[24];std::snprintf(s,sizeof(s),"%.0f Hz",hz);label(g,IRECT(x-40,mRECT.T+36,x+40,mRECT.T+53),s,12,ink);}
    // Porcelain curves cover only the bottom two corners of the plot. The
    // top is open and square. Frequency ticks are below the water floor.
    const float floor=mRECT.B-24,rad=21.f;
    g.FillRect(tub,IRECT(mRECT.L,floor,mRECT.R,mRECT.B));
    for(int side:{0,1}){const float edge=side?mRECT.R:mRECT.L,sign=side?-1.f:1.f;
      g.PathClear();g.PathMoveTo(edge,floor-rad);g.PathLineTo(edge,floor);g.PathLineTo(edge+sign*rad,floor);
      for(int i=0;i<=12;++i){const double angle=mb4::pi*.5*i/12.;g.PathLineTo(edge+sign*rad*(1.f-float(std::sin(angle))),floor-rad+rad*float(std::cos(angle)));}
      g.PathClose();g.PathFill(tub);
    }
    for(int hz:{20,50,100,200,500,1000,2000,5000,10000,20000}){float x=px(hz);char s[16];if(hz>=1000)std::snprintf(s,sizeof(s),"%dk",hz/1000);else std::snprintf(s,sizeof(s),"%d",hz);float cx=std::clamp(x,mRECT.L+21,mRECT.R-21);label(g,IRECT(cx-21,mRECT.B-22,cx+21,mRECT.B),s,11,muted);}
  }
};
class Meter final:public IControl {
  Display& d;int slot,count;IColor c;bool gr;
public:
  Meter(const IRECT& r,Display& v,int index,int n,const IColor& color,bool reduction=false):IControl(r),d(v),slot(index),count(n),c(color),gr(reduction){SetIgnoreMouse(true);}
  bool IsDirty() override {return true;}
  void Draw(IGraphics& g) override {
    float maxv=0;for(int j=0;j<count;++j){float v=d.meters[slot+j];maxv=std::max(maxv,v);float db=gr?v:float(mb4::db(v));float f=gr?reductionPosition(db):std::clamp((db+60)/60.f,0.f,1.f);float y=mRECT.T+j*9;g.FillRect(grid,IRECT(mRECT.L,y,mRECT.R,y+6));g.FillRect(!gr&&db>=0?colors[3]:c,IRECT(mRECT.L,y,mRECT.L+mRECT.W()*f,y+6));}
    char s[32];if(!gr&&maxv<.00001f)std::snprintf(s,sizeof(s),"-inf dBFS");else std::snprintf(s,sizeof(s),gr?"%.1f dB GR":"%+.1f dBFS",gr?-maxv:mb4::db(maxv));plaque(g,IRECT(mRECT.L,mRECT.T+count*9,mRECT.R,mRECT.B),s,12,muted);
  }
};
// Native popup uses the same automatable parameter IDs as R003.
class SpectralToggle final:public IControl {
  MB4Dynamics& p;int band;
public:
  SpectralToggle(const IRECT& r,MB4Dynamics& plug,int b):IControl(r),p(plug),band(b){}
  bool IsDirty()override{return true;}
  void OnMouseDown(float,float,const IMouseMod& m)override{if(!m.L)return;const int source=int(p.GetParam(idx(band,Detector))->Value());if(source==mb4::InternalFull)return;const int id=source==mb4::InternalBand?wideIdx(band):spectralIdx(band);writeParam(p,id,!p.GetParam(id)->Value());SetDirty(false);}
  void Draw(IGraphics& g)override{const bool ext=p.GetParam(idx(band,Detector))->Value()>=mb4::ExternalBand;const bool on=p.GetParam(spectralIdx(band))->Value()!=0,wide=p.GetParam(wideIdx(band))->Value()!=0;const bool internalBand=p.GetParam(idx(band,Detector))->Value()==mb4::InternalBand;g.FillRoundRect((ext&&on)||(internalBand&&wide)?accent:grid,mRECT,3);label(g,mRECT,!ext?(internalBand?(wide?"Band comp":"Peak comp"):"Full band"):on?"Spectral SC":"Full band",11,ext||internalBand?ink:muted);}
};
class DetectorSelect final:public IControl {
  MB4Dynamics& p;Display& d;int band;
public:
  DetectorSelect(const IRECT& r,MB4Dynamics& plug,Display& display,int b):IControl(r),p(plug),d(display),band(b){}
  void OnMouseDown(float x,float,const IMouseMod& m) override {if(!m.L)return;const int current=std::clamp(int(p.GetParam(idx(band,Detector))->Value()),0,3);if(x>=mRECT.L&&x<mRECT.L+24)writeParam(p,idx(band,Detector),(current+3)%4);else if(x<=mRECT.R&&x>mRECT.R-24)writeParam(p,idx(band,Detector),(current+1)%4);}
  bool IsDirty() override{return true;}
  void Draw(IGraphics& g) override {const int source=std::clamp(int(p.GetParam(idx(band,Detector))->Value()),0,3);const bool ext=source>=2;const char* names[]={p.GetParam(wideIdx(band))->Value()!=0.?"Internal band":"Internal peaks","Internal full range","External band","External full range"};
    g.FillRect(panel,mRECT);label(g,mRECT,names[source],13,ext?scColor:ink);label(g,IRECT(mRECT.L+2,mRECT.T,mRECT.L+23,mRECT.B),"<",15,ink);label(g,IRECT(mRECT.R-23,mRECT.T,mRECT.R-2,mRECT.B),">",15,ink);
  }
};
class SideStatus final:public IControl {
  Display& d;
public:
  SideStatus(const IRECT& r,Display& v):IControl(r),d(v){SetIgnoreMouse(true);}
  bool IsDirty() override{return true;}
  void Draw(IGraphics& g) override {const char* status=!d.live?"Audio stopped":d.duplicate?"Aux mirrors main - ignored":!d.mask?"Aux bus inactive":d.sideSignal()?"Sidechain signal present":"Aux active / silent";
    plaque(g,mRECT,status,12,d.sideSignal()?scColor:muted);}
};
class LearnStatus final:public IControl {
  Display& d;MB4Dynamics& p;
public: LearnStatus(const IRECT& r,Display& state,MB4Dynamics& plug):IControl(r),d(state),p(plug){}bool IsDirty()override{return true;}
  void OnMouseDown(float,float,const IMouseMod& m)override{if(m.L&&p.effectAudit.load())p.effectAudit.store(0);}
  void Draw(IGraphics& g)override{const int a=std::clamp(p.effectAudit.load(),0,3);if(a){const char* names[]={"","Glue","Recovery","Saturation"};char text[100];std::snprintf(text,sizeof(text),"AUDITION %s delta %.1f dB | click to exit",names[a],p.effectAuditMilliDb.load()/1000.);plaque(g,mRECT,text,12,scColor);}else plaque(g,mRECT,d.learnStatus.c_str(),12,d.hasGuess?scColor:muted);}
};
class SettingsMenu final:public IControl {
  MB4Dynamics& p;Display& d;
  static constexpr std::array<float,7> scales{.5f,.65f,.75f,.85f,1.f,1.15f,1.25f};
public:
  SettingsMenu(const IRECT& r,MB4Dynamics& plug,Display& display):IControl(r),p(plug),d(display){}
  void OnMouseDown(float,float,const IMouseMod& m) override {if(!m.L)return;auto& menu=GetUI()->GetPromptMenu();menu.Clear();menu.SetRootTitle("Rubber Duck Settings");
    auto* sizeMenu=new IPopupMenu();const char* labels[]={"50%","65%","75%","85%","100%","115%","125%"};
    for(int i=0;i<7;++i)sizeMenu->AddItem(new IPopupMenu::Item(labels[i],std::abs(GetUI()->GetDrawScale()-scales[i])<.005f?IPopupMenu::Item::kChecked:0,100+i),-1);menu.AddItem(new IPopupMenu::Item("Window Size",sizeMenu),-1);
    auto* bandMenu=new IPopupMenu();for(int n=1;n<=4;++n){char t[24];std::snprintf(t,sizeof(t),"%d band%s",n,n==1?"":"s");bandMenu->AddItem(new IPopupMenu::Item(t,countOf(p)==n?IPopupMenu::Item::kChecked:0,200+n),-1);}menu.AddItem(new IPopupMenu::Item("Number of Bands",bandMenu),-1);
    if(d.duplicate||p.acceptMirroredAux.load())menu.AddItem(new IPopupMenu::Item("Accept identical auxiliary audio",p.acceptMirroredAux.load()?IPopupMenu::Item::kChecked:0,306),-1);
    menu.AddItem(new IPopupMenu::Item("Animated ducks",d.showDucks?IPopupMenu::Item::kChecked:0,307),-1);
    menu.AddItem(new IPopupMenu::Item(d.showSide?"Hide sidechain spectrum":"Show sidechain spectrum",0,301),-1);
    menu.AddItem(new IPopupMenu::Item("Sidechain track: choose in DAW routing",IPopupMenu::Item::kDisabled),-1);
    auto* glueMenu=new IPopupMenu();for(int b=0;b<countOf(p);++b){auto* choices=new IPopupMenu();char title[64];std::snprintf(title,sizeof(title),"Band %d (%.0f%% / %.1f dB active)",b+1,p.GetParam(glueIdx(b))->Value()*100./3.,d.live?-d.glueGains[b]:0.);for(int j=0;j<=6;++j){char t[32];if(j)std::snprintf(t,sizeof(t),"%.0f%% strength",j*100./6.);else std::snprintf(t,sizeof(t),"Off");choices->AddItem(new IPopupMenu::Item(t,std::abs(p.GetParam(glueIdx(b))->Value()-j*.5)<.01?IPopupMenu::Item::kChecked:0,900+b*10+j),-1);}glueMenu->AddItem(new IPopupMenu::Item(title,choices),-1);}menu.AddItem(new IPopupMenu::Item("Glue compression",glueMenu),-1);
    auto* makeupMenu=new IPopupMenu();for(int b=0;b<countOf(p);++b){auto* choices=new IPopupMenu();char title[80];const bool ext=p.GetParam(idx(b,Detector))->Value()>=mb4::ExternalBand;std::snprintf(title,sizeof(title),"Band %d (%s%+.1f dB)",b+1,ext?"external / ":"",d.live?d.makeupGains[b]:0.);for(int j=0;j<=4;++j){char t[32];if(j)std::snprintf(t,sizeof(t),"%d%% recovery",j*25);else std::snprintf(t,sizeof(t),"Off");choices->AddItem(new IPopupMenu::Item(t,std::abs(p.GetParam(autoMakeupIdx(b))->Value()-j*25)<.01?IPopupMenu::Item::kChecked:0,940+b*10+j),-1);}makeupMenu->AddItem(new IPopupMenu::Item(title,choices),-1);}menu.AddItem(new IPopupMenu::Item("Volume recovery",makeupMenu),-1);
    auto* warmthMenu=new IPopupMenu();for(int b=0;b<countOf(p);++b){auto* choices=new IPopupMenu();char title[80];const bool ext=p.GetParam(idx(b,Detector))->Value()>=mb4::ExternalBand;std::snprintf(title,sizeof(title),"Band %d (%.0f%%%s)",b+1,p.GetParam(warmthIdx(b))->Value(),"");for(int j=0;j<=4;++j){char t[32];if(j)std::snprintf(t,sizeof(t),"%d%%",j*25);else std::snprintf(t,sizeof(t),"Off");choices->AddItem(new IPopupMenu::Item(t,std::abs(p.GetParam(warmthIdx(b))->Value()-j*25)<.01?IPopupMenu::Item::kChecked:0,980+b*10+j),-1);}warmthMenu->AddItem(new IPopupMenu::Item(title,choices),-1);}menu.AddItem(new IPopupMenu::Item("Saturation / warmth",warmthMenu),-1);
    auto* auditMenu=new IPopupMenu();const char* auditNames[]={"Normal output","Listen to glue difference","Listen to recovery difference","Listen to saturation difference"};
    for(int k=0;k<4;++k)auditMenu->AddItem(new IPopupMenu::Item(auditNames[k],p.effectAudit.load()==k?IPopupMenu::Item::kChecked:0,1030+k),-1);
    char deltaText[80];std::snprintf(deltaText,sizeof(deltaText),"Difference / output RMS: %.1f dB",p.effectAuditMilliDb.load()/1000.);auditMenu->AddItem(new IPopupMenu::Item(deltaText,IPopupMenu::Item::kDisabled),-1);
    auditMenu->AddItem(new IPopupMenu::Item("Allow a second to settle; close to exit",IPopupMenu::Item::kDisabled),-1);menu.AddItem(new IPopupMenu::Item("Effect difference audition",auditMenu),-1);
    auto* extras=new IPopupMenu();const char* extraNames[]={"Volume recovery","Glue compression","Saturation / warmth"};const int extraIds[]={AutoRecovery,AutoGlue,AutoWarmth};for(int k=0;k<3;++k)extras->AddItem(new IPopupMenu::Item(extraNames[k],p.GetParam(extraIds[k])->Value()!=0.?IPopupMenu::Item::kChecked:0,1020+k),-1);extras->AddItem(new IPopupMenu::Item("Checked: learns from playing audio",IPopupMenu::Item::kDisabled),-1);menu.AddItem(new IPopupMenu::Item("Automatic compression settings",extras),-1);
    menu.AddItem(new IPopupMenu::Item("Auto Apply learned settings",p.autoApplyLearn?IPopupMenu::Item::kChecked:0,302),-1);
    menu.AddItem(new IPopupMenu::Item("Learn / relearn compression",0,303),-1);
    menu.AddItem(new IPopupMenu::Item("Apply recommendation",d.hasGuess?0:IPopupMenu::Item::kDisabled,304),-1);
    menu.AddItem(new IPopupMenu::Item("Cancel learning",d.token?0:IPopupMenu::Item::kDisabled,305),-1);
    if(d.hasGuess){auto* details=new IPopupMenu();for(int i:mb4::boundaryIndices(d.learnedCount))if(i>=0){char t[64];std::snprintf(t,sizeof(t),"Crossover %d: %.0f Hz",i+1,d.proposed[i]);details->AddItem(new IPopupMenu::Item(t,IPopupMenu::Item::kDisabled),-1);}for(int b=0;b<d.learnedCount;++b){auto& q=d.guess.bands[b];if(!q.selected)continue;char t[128];std::snprintf(t,sizeof(t),"B%d: %.1f dB / %.1f:1 / %.1f ms / %.0f ms / range %.1f dB / knee %.0f dB / mix %.0f%%",b+1,q.threshold,q.ratio,q.attack,q.release,q.range,q.knee,q.mix*100.);details->AddItem(new IPopupMenu::Item(t,IPopupMenu::Item::kDisabled),-1);if(d.internal){std::snprintf(t,sizeof(t),"B%d Profile: %s / active %.0f%% / strong %.0f%%",b+1,mb4::signalKindName(q.character.kind),q.character.duty*100.,q.character.strongDuty*100.);details->AddItem(new IPopupMenu::Item(t,IPopupMenu::Item::kDisabled),-1);}if(d.internal&&q.detectorCalibrated){std::snprintf(t,sizeof(t),"B%d Detector %.1f dB / %s / adjustment %+.1f dB",b+1,q.detectorPeak,q.wide?"Band comp":"Peak comp",q.detectorCorrection);details->AddItem(new IPopupMenu::Item(t,IPopupMenu::Item::kDisabled),-1);}if(q.focus.hz>0){std::snprintf(t,sizeof(t),"B%d Focus: %.0f Hz / Q %.2f / -%.1f dB",b+1,q.focus.hz,q.focus.q,q.focus.depth);details->AddItem(new IPopupMenu::Item(t,IPopupMenu::Item::kDisabled),-1);}}menu.AddItem(new IPopupMenu::Item("Recommendation details",details),-1);}
    GetUI()->CreatePopupMenu(*this,menu,mRECT);
  }
  void OnPopupMenuSelection(IPopupMenu* menu,int) override {if(!menu)return;auto* item=menu->GetChosenItem();if(!item)return;int i=item->GetTag();if(i>=100&&i<107){const float scale=scales[i-100];const bool saved=WindowScalePreference::set(int(std::lround(scale*100)));GetUI()->Resize(PLUG_WIDTH,PLUG_HEIGHT,scale,true);if(!saved)d.learnStatus="Window size changed - preference save failed";}else if(i>=201&&i<=204){if(d.token)d.cancel(p);d.hasGuess=false;writeParam(p,BandCount,i-200);d.syncCount(p);d.learnStatus="Band count changed - relearn";}else if(i>=900&&i<940&&(i-900)%10<=6){const int b=(i-900)/10;if(b<countOf(p))writeParam(p,glueIdx(b),((i-900)%10)*.5);}else if(i>=940&&i<980&&(i-940)%10<=4){const int b=(i-940)/10;if(b<countOf(p))writeParam(p,autoMakeupIdx(b),((i-940)%10)*25.);}else if(i>=980&&i<1020&&(i-980)%10<=4){const int b=(i-980)/10;if(b<countOf(p))writeParam(p,warmthIdx(b),((i-980)%10)*25.);}else if(i>=1030&&i<=1033){p.audition.store(-1);p.effectAudit.store(i-1030);d.learnStatus=i==1030?"Normal output":"Effect difference audition active";}else if(i>=1020&&i<=1022){const int ids[]={AutoRecovery,AutoGlue,AutoWarmth};const int id=ids[i-1020];d.toggleExtra(p,id);}else if(i==301)d.showSide=!d.showSide;else if(i==302){const bool saved=p.setAutoApplyLearn(!p.autoApplyLearn);if(p.autoApplyLearn){p.sourceWatch=mb4::SourceWatch{};d.rearm(p);}d.syncStrength(p);if(p.autoApplyLearn&&!d.token){if(d.live&&std::max(d.meters[0],d.meters[1])>mb4::amp(-75))d.start(p);else {p.learnAttempted=false;d.learnStatus="Auto Apply on - waiting for audio";}}else if(!p.autoApplyLearn&&d.token)d.cancel(p);if(!saved)d.learnStatus="Auto Apply changed - preference save failed";}else if(i==303)d.start(p);else if(i==304)d.apply(p);else if(i==305)d.cancel(p);else if(i==306)p.acceptMirroredAux.store(!p.acceptMirroredAux.load());else if(i==307){d.showDucks=!d.showDucks;if(!DuckPreference::save(d.showDucks,d.duckPrefPath))d.learnStatus="Duck preference save failed";}SetDirty(false);}
  void Draw(IGraphics& g) override {g.FillRect(grid,mRECT);label(g,mRECT,"Settings v",13);}

};
class StrengthControl final:public IControl {
  MB4Dynamics& p;Display& d;
public:StrengthControl(const IRECT& r,MB4Dynamics& plug,Display& state):IControl(r),p(plug),d(state){}
  bool IsDirty()override{return true;}
  void OnMouseDown(float x,float,const IMouseMod& m)override{if(!m.L||!p.autoApplyLearn)return;int n=std::clamp(int((x-mRECT.L)/mRECT.W()*4),0,3);auto v=mb4::Strength(n);if(v==p.strength)return;bool saved=p.setStrength(v);d.cancel(p);d.rearm(p);if(d.live&&std::max(d.meters[0],d.meters[1])>mb4::amp(-75))d.start(p);if(!saved)d.learnStatus="Strength changed - preference save failed";SetDirty(false);}
  void Draw(IGraphics& g)override{const char* names[]={"Light","Moderate","Aggressive","Heavy"};for(int n=0;n<4;++n){float x=mRECT.L+mRECT.W()*n/4;IRECT r(x,mRECT.T,x+mRECT.W()/4-1,mRECT.B);bool sel=int(p.strength)==n;g.FillRect(sel?accent:grid,r);label(g,r,names[n],10,ink);}}
};
// Each button is a UI-only momentary routing choice, not a saved parameter.
class FocusToggle final:public IControl {
  MB4Dynamics& p;Display& d;int band;
public:FocusToggle(const IRECT& r,MB4Dynamics& plug,Display& display,int b):IControl(r),p(plug),d(display),band(b){}
  bool IsDirty()override{return true;}
  void OnMouseDown(float,float,const IMouseMod& m)override{if(m.L){writeParam(p,focusIdx(band,FocusEnable),!bandOf(p,band).focus);SetDirty(false);}}
  void Draw(IGraphics& g)override{bool on=bandOf(p,band).focus;g.FillRect(on?scColor:grid,mRECT);char t[48];if(on)std::snprintf(t,sizeof(t),"Focus -%.1f dB",d.meters[14+band]);else std::snprintf(t,sizeof(t),"Focus OFF");label(g,mRECT,t,11,on?foam:ink);}
};
class Listen final:public IControl {
  MB4Dynamics& p;int band;
public:
  Listen(const IRECT& r,MB4Dynamics& plug,int b):IControl(r),p(plug),band(b){}
  void OnMouseDown(float,float,const IMouseMod& m) override {if(m.L){p.effectAudit.store(0);int old=p.audition.load();p.audition.store(old==band?-1:band);SetDirty(false);}}
  bool IsDirty() override {return true;}
  void Draw(IGraphics& g) override {bool on=p.audition.load()==band;g.FillRect(on?colors[band]:grid,mRECT);label(g,mRECT,on?"LISTENING - click to exit":"Listen to detector",12,on?foam:ink);}
};
// Display lifetime is tied to the graph, with shared ownership by all meters.
class GraphOwner final:public IControl {
  std::shared_ptr<Display> state;
public:GraphOwner(const IRECT& r,std::shared_ptr<Display> v):IControl(r),state(std::move(v)){SetIgnoreMouse(true);}void Draw(IGraphics&)override{}
};
// Static non-interactive tiles and porcelain tub rim, behind controls.
class BathBackground final:public IControl {
  IBitmap tiles;
public:BathBackground(const IRECT& r,const IBitmap& art):IControl(r),tiles(art){SetIgnoreMouse(true);}
  void Draw(IGraphics& g)override{
    if(tiles.IsValid())g.DrawFittedBitmap(tiles,mRECT);else g.FillRect(bg,mRECT);
    // Front-facing section: the open cavity spans the full usable plot.
    auto shape=[&](const IColor& color,std::initializer_list<std::array<float,2>> points){g.PathClear();bool first=true;for(auto p:points){if(first){g.PathMoveTo(p[0],p[1]);first=false;}else g.PathLineTo(p[0],p[1]);}g.PathClose();g.PathFill(color);};
    g.FillRoundRect(IColor(65,28,55,48),IRECT(72,469,968,475),4);
    auto foot=[&](float x){const IColor shadow(255,116,88,45),brass(255,193,154,79),light(255,237,208,136);
      shape(shadow,{{x-25,450},{x-17,446},{x,443},{x+17,446},{x+25,450},{x+18,457},{x+7,459},{x+6,465},{x+12,469},{x-12,469},{x-6,465},{x-7,459},{x-18,457}});
      for(int i=-3;i<=3;++i)g.FillCircle(brass,x+i*5.5f,447+float(i*i)*.65f,6.2f);
      shape(brass,{{x-19,449},{x+19,449},{x+14,455},{x+5,459},{x+4,465},{x+9,468},{x-9,468},{x-4,465},{x-5,459},{x-14,455}});
      for(int i=-3;i<=3;++i)line(g,i%2?shadow:light,x+i*5.f,448+float(i*i)*.6f,x,458,1.2f);g.FillCircle(light,x,458,2.8f);
    };
    // Outer shell, porcelain cut wall and flat interior; no rectangular chart border.
    shape(IColor(255,153,178,174),{{7,108},{1033,108},{1028,282},{1020,390},{1008,438},{992,455},{965,461},{75,461},{48,455},{32,438},{20,390},{12,282}});
    shape(IColor(255,235,239,234),{{11,109},{1029,109},{1025,282},{1016,389},{1004,435},{989,451},{963,457},{77,457},{51,451},{36,435},{24,389},{15,282}});
    shape(tub,{{16,110},{1024,110},{1021,282},{1013,389},{1008,428},{1002,440},{994,447},{981,451},{59,451},{46,447},{38,440},{32,428},{27,389},{19,282}});
    g.FillRoundRect(IColor(255,181,199,194),IRECT(4,102,1036,115),7);g.FillRoundRect(tub,IRECT(6,101,1034,111),6);
    // The porcelain front cut edge lies beneath the graph, not around it.
    g.FillRoundRect(IColor(255,248,248,241),IRECT(48,446,992,457),5);line(g,IColor(255,255,255,255),74,453,966,453,2);foot(122);foot(918);

  }
};
class Plaque final:public IControl {std::string caption;float size;IColor color;
public:Plaque(const IRECT& r,const char* s,float sz,const IColor& c):IControl(r),caption(s),size(sz),color(c){SetIgnoreMouse(true);}void Draw(IGraphics& g)override{plaque(g,mRECT,caption.c_str(),size,color);}};
class Wordmark final:public IControl {IBitmap art;bool displayFont;
public:Wordmark(const IRECT& r,const IBitmap& a,bool font):IControl(r),art(a),displayFont(font){SetIgnoreMouse(true);}void Draw(IGraphics& g)override{
    g.FillRoundRect(panel,mRECT,8);if(art.IsValid())g.DrawFittedBitmap(art,IRECT(mRECT.L+4,mRECT.T+3,mRECT.L+39,mRECT.B-3));
    g.DrawText(IText(19,ink,displayFont?"DuckDisplay":"Roboto-Regular"),"Rubber Duck",IRECT(mRECT.L+40,mRECT.T,mRECT.R-1,mRECT.T+24));
    label(g,IRECT(mRECT.L+40,mRECT.T+22,mRECT.R-1,mRECT.B),"COMPRESSOR  /  " PLUG_VERSION_STR,10,muted);
  }};
inline void layout(MB4Dynamics& p,IGraphics* g){
  g->AttachPanelBackground(bg);g->LoadFont("Roboto-Regular",ROBOTO_FN);
  const bool displayFont=g->LoadFont("DuckDisplay","Comic Sans MS",ETextStyle::Bold);
  const IBitmap art=g->LoadBitmap("duck.png",1,false,1);
  const IBitmap tiles=g->LoadBitmap("bath-tiles.png",1,false,1);
  const IBitmap soap=g->LoadBitmap("soap-bubble.png",1,false,1);
  g->AttachControl(new BathBackground(IRECT(0,0,PLUG_WIDTH,PLUG_HEIGHT),tiles));g->SetScaleConstraints(.5f,1.25f);g->AttachCornerResizer(EUIResizerMode::Scale,false);
  if(!p.analysisDisplay)p.analysisDisplay=std::make_shared<Display>();auto d=p.analysisDisplay;d->detach();d->attached=true;g->AttachControl(new GraphOwner(IRECT(0,0,1,1),d));
  auto title=[&](IRECT r,const char* s,int size,const IColor& c=ink){g->AttachControl(new Plaque(r,s,float(size),c));};
  auto style=[&](const IColor& c){return DEFAULT_STYLE.WithColor(kBG,panel).WithColor(kFG,grid).WithColor(kPR,c).WithColor(kX1,c).WithColor(kFR,muted).WithLabelText(text(12).WithVAlign(EVAlign::Top)).WithValueText(text(13).WithVAlign(EVAlign::Bottom)).WithDrawShadows(false);};
  auto knob=[&](IRECT r,int param,const char* s,const IColor& c){g->AttachControl(new IVKnobControl(r,param,s,style(c)));};
  g->AttachControl(new SettingsMenu(IRECT(12,10,125,42),p,*d));
  d->strengthControl=g->AttachControl(new StrengthControl(IRECT(12,44,320,69),p,*d));d->strengthControl->Hide(true);d->syncStrength(p);
  g->AttachControl(new Wordmark(IRECT(130,4,320,43),art,displayFont));
  title(IRECT(330,5,452,25),"INPUT PEAK L/R",12,muted);title(IRECT(462,5,584,25),"OUTPUT PEAK L/R",12,muted);title(IRECT(594,5,716,25),"SIDECHAIN L/R",12,scColor);
  g->AttachControl(new Meter(IRECT(330,29,452,72),*d,0,2,accent));g->AttachControl(new Meter(IRECT(462,29,584,72),*d,2,2,accent));g->AttachControl(new Meter(IRECT(594,29,716,72),*d,8,2,scColor));
  g->AttachControl(new LearnStatus(IRECT(12,70,455,86),*d,p));
  g->AttachControl(new SideStatus(IRECT(460,70,725,86),*d));
  knob(IRECT(751,4,859,86),MasterMix,"MASTER MIX",accent);knob(IRECT(896,4,1004,86),Output,"OUTPUT GAIN",accent);
  title(IRECT(12,87,220,103),"INPUT / FOAM + TRACE",12,ink);title(IRECT(220,87,455,103),"OUTPUT / WATER (measured)",12,outColor);title(IRECT(455,87,720,103),"SIDECHAIN (purple, inverted)",12,scColor);title(IRECT(720,87,1025,103),"Focus: drag Hz/dB | wheel Q | middle width",10,targetColor);
  d->graphControl=g->AttachControl(new Graph(IRECT(plotL,plotT,plotR,plotB),p,*d,art,soap));
  const char* fields[]={"Threshold","Ratio","Attack","Release","Knee","Makeup Gain","Range","Band Mix"};
  const char* names[4][4]={{"FULL RANGE","","",""},{"LOW","HIGH","",""},{"LOW","MID","HIGH",""},{"LOW","LOW MID","HIGH MID","HIGH"}};
  for(int n=1;n<=4;++n){auto attach=[&](IControl* c){g->AttachControl(c);d->controls[n-1].push_back(c);};
    const float w=1024.f/n;
    for(int b=0;b<n;++b){float x=8+b*w;auto c=colors[b];float right=x+w-8;attach(new Plaque(IRECT(x,474,right-91,496),names[n-1][b],17,bandInk[b]));attach(new SpectralToggle(IRECT(right-88,475,right-2,495),p,b));attach(new Meter(IRECT(x+12,497,right-12,524),*d,4+b,1,c,true));
      attach(new DetectorSelect(IRECT(x+4,526,right-4,550),p,*d,b));
      for(int f=0;f<8;++f){float cell=(w-8)/4,xx=x+cell*(f%4),yy=552+67*(f/4);auto compact=style(c).WithLabelText(text(n==4?10:12).WithVAlign(EVAlign::Top)).WithValueText(text(n==4?11:13).WithVAlign(EVAlign::Bottom));attach(new IVKnobControl(IRECT(xx,yy,xx+cell-2,yy+65),idx(b,f),fields[f],compact));}
      float cell=(w-8)/3;attach(new IVKnobControl(IRECT(x,687,x+cell-1,733),idx(b,Mode),"Peak/RMS",style(c)));
      attach(new IVToggleControl(IRECT(x+cell,689,x+2*cell-1,731),idx(b,Bypass),"Bypass",style(c)));
      attach(new IVToggleControl(IRECT(x+2*cell,689,right,731),idx(b,Solo),"Solo",style(c)));
      attach(new FocusToggle(IRECT(x+5,735,x+(right-x)*.5f-2,752),p,*d,b));attach(new Listen(IRECT(x+(right-x)*.5f+2,735,right-5,752),p,b));
      const int extraParams[]={autoMakeupIdx(b),glueIdx(b),warmthIdx(b)};const char* extraLabels[]={"Recovery","Glue","Saturation"};
      for(int k=0;k<3;++k){auto compact=style(c).WithLabelText(text(n==4?10:12).WithVAlign(EVAlign::Top)).WithValueText(text(n==4?11:13).WithVAlign(EVAlign::Bottom));attach(new IVKnobControl(IRECT(x+k*cell,754,x+(k+1)*cell-2,818),extraParams[k],extraLabels[k],compact));}
    }
  }
  d->syncCount(p);
  g->SetDisplayTickFunc([d,&p,g,seen=WindowScalePreference::scale()]() mutable {const float chosen=WindowScalePreference::scale();if(chosen!=seen){seen=chosen;if(std::abs(g->GetDrawScale()-chosen)>.005f)g->Resize(PLUG_WIDTH,PLUG_HEIGHT,chosen,true);}d->pump(p);});
}
}
