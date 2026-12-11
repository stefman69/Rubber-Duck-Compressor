#include "MB4Dynamics.h"
#include "DSP/Channels.h"
#include "DSP/StateMigration.h"
#include "IPlug_include_in_plug_src.h"
#if IPLUG_EDITOR
#include "IControls.h"
using namespace igraphics;
#include "UI/Editor.h"
#endif
#include <string>
MB4Dynamics::MB4Dynamics(const InstanceInfo& info):Plugin(info,MakeConfig(NumParams,1)){
  GetParam(X1)->InitDouble("Low crossover",120,40,300,1,"Hz");
  GetParam(X2)->InitDouble("Mid crossover",800,330,2000,1,"Hz");
  GetParam(X3)->InitDouble("High crossover",4000,2200,16000,1,"Hz");
  GetParam(Output)->InitDouble("Output Gain",0,-24,24,.1,"dB");
  GetParam(MasterMix)->InitDouble("Master Mix",100,0,100,1,"%");
  GetParam(BandCount)->InitInt("Band count",4,1,4);
  GetParam(AutoGlue)->InitBool("Learn glue",false);
  GetParam(AutoRecovery)->InitBool("Learn volume recovery",false);
  GetParam(AutoWarmth)->InitBool("Learn saturation",false);
  GetParam(AppliedSideDynamics)->InitEnum("Applied sidechain response",0,{"Standard","Optical","Variable-mu","FET","VCA","Tape","Parallel"});
  GetParam(AppliedDynamics)->InitEnum("Applied dynamics response",0,{"Standard","Optical","Variable-mu","FET","VCA","Tape","Parallel","Upward"});
  GetParam(CompressionStyle)->InitInt("Automatic compression style",0,0,mb4::compressionStyleCount-1);
  GetParam(MainInstrument)->InitInt("Main instrument hint",0,0,mb4::instrumentCount-1);
  GetParam(DetectorHP)->InitDouble("Conventional detector high-pass",0.,0.,1000.,1.,"Hz");
  GetParam(PeakProtection)->InitEnum("Output peak ceiling",0,{"Off","-3 dB","-1 dB","-0.3 dB"});
  GetParam(PeakAlgorithm)->InitEnum("Output limiter type",0,{"Sample peak","True peak (lookahead)"},IParam::kFlagCannotAutomate);
  GetParam(SaturationOS)->InitEnum("Saturation oversampling",0,{"Off (1x)","2x","4x"});
  GetParam(SaturationStyle)->InitEnum("Saturation character",0,{"Original","Tube-inspired","Tape-inspired","Transformer-inspired"});
  GetParam(DetectorLP)->InitDouble("Conventional detector low-pass",0.,0.,20000.,1.,"Hz");
  GetParam(GlueLink)->InitDouble("Multiband glue link",0.,0.,100.,1.,"%");
  GetParam(SideInstrument)->InitInt("Sidechain instrument hint",0,0,mb4::instrumentCount-1);
  for(int b=0;b<4;++b){
    auto name=[b](const char* field){return std::string("B")+std::to_string(b+1)+" "+field;};
    auto number=[&](int f,const char* n,double def,double lo,double hi,double step,const char* unit){auto s=name(n);GetParam(idx(b,f))->InitDouble(s.c_str(),def,lo,hi,step,unit);};
    number(Threshold,"Threshold",-18,mb4::minThreshold,0,.1,"dB");number(Ratio,"Ratio",1,1,20,.1,":1");
    number(Attack,"Attack",10,.1,200,.1,"ms");number(Release,"Release",100,5,1000,1,"ms");
    number(Knee,"Knee",6,0,24,.1,"dB");number(Makeup,"Makeup",0,-24,24,.1,"dB");
    number(Range,"Range",24,0,mb4::maxRange,.1,"dB");number(Mix,"Mix",100,0,100,1,"%");
    auto a=name("Detector");GetParam(idx(b,Detector))->InitEnum(a.c_str(),0,{"Internal peaks","Internal full range","External band","External full range"});
    auto m=name("Mode");GetParam(idx(b,Mode))->InitEnum(m.c_str(),0,{"Peak","RMS"});
    auto by=name("Bypass");GetParam(idx(b,Bypass))->InitBool(by.c_str(),false);
    auto so=name("Solo");GetParam(idx(b,Solo))->InitBool(so.c_str(),false);
    auto fe=name("SC Focus");GetParam(focusIdx(b,FocusEnable))->InitBool(fe.c_str(),false);
    auto ff=name("Focus frequency");GetParam(focusIdx(b,FocusHz))->InitDouble(ff.c_str(),std::array<double,4>{80,350,1600,8000}[b],20,20000,1,"Hz");
    auto fq=name("Focus Q");GetParam(focusIdx(b,FocusQ))->InitDouble(fq.c_str(),2,.35,12,.05,"");
    auto fd=name("Focus depth");GetParam(focusIdx(b,FocusDepth))->InitDouble(fd.c_str(),12,0,mb4::maxFocusDepth,.5,"dB");
    auto fw=name("Focus valley width");GetParam(widthIdx(b))->InitDouble(fw.c_str(),0,0,mb4::maxFocusWidth,.01,"oct");
    auto fs=name("Focus shape");GetParam(shapeIdx(b))->InitEnum(fs.c_str(),0,{"Rounded","Flat bottom"});
    auto ft=name("Focus threshold");GetParam(focusThresholdIdx(b))->InitDouble(ft.c_str(),mb4::defaultFocusThreshold,mb4::minThreshold,0,.1,"dB");
    auto fr=name("Focus ratio");GetParam(focusRatioIdx(b))->InitDouble(fr.c_str(),mb4::defaultFocusRatio,1,20,.1,":1");
    auto mf=name("Manual focus depth mode");GetParam(manualFocusIdx(b))->InitBool(mf.c_str(),false);
    auto fixed=name("Fixed focus cut mode");GetParam(fixedFocusIdx(b))->InitBool(fixed.c_str(),false);
    auto wide=name("Internal band-wide compression");GetParam(wideIdx(b))->InitBool(wide.c_str(),true);
    auto sp=name("Spectral sidechain");GetParam(spectralIdx(b))->InitBool(sp.c_str(),false);
    auto gl=name("Glue strength");GetParam(glueIdx(b))->InitDouble(gl.c_str(),0.,0.,3.,.1,"amt");
    auto wa=name("Internal warmth");GetParam(warmthIdx(b))->InitDouble(wa.c_str(),0.,0.,100.,1.,"%");
    auto dt=name("Lift");GetParam(detailIdx(b))->InitDouble(dt.c_str(),0.,0.,100.,1.,"%");
    auto am=name("Auto makeup amount");GetParam(autoMakeupIdx(b))->InitDouble(am.c_str(),0.,0.,100.,1.,"%");
  }
#if IPLUG_EDITOR
  analysisDisplay=std::make_shared<mb4ui::Display>();
  mMakeGraphicsFunc=[&](){return MakeGraphics(*this,PLUG_WIDTH,PLUG_HEIGHT,PLUG_FPS,mb4ui::WindowScalePreference::scale());};
  mLayoutFunc=[&](IGraphics* g){
    mb4ui::layout(*this,g);
  };
#endif
}
// R025 stored 86 doubles, R027-R031 stored 90, R032 stored 94, R033-R034 stored 98, R035 stored 102. VST3 adds a bypass word.
// Pad only known legacy parameter payloads; return their original end so iPlug2 reads
// the bypass word at the correct position. The native parameter IDs remain stable.
int MB4Dynamics::UnserializeState(const IByteChunk& chunk,int startPos){
  static_assert(NumParams==mb4::stateParamCount,"update legacy state schema when appending parameters");
  const int end=mb4::restoreParameterState(chunk,startPos,[this](const IByteChunk& c,int pos){return Plugin::UnserializeState(c,pos);});
  if(end>=0){effectAudit.store(0);learner.cancel();restoredState.fetch_add(1,std::memory_order_release);}
  return end;
}
bool MB4Dynamics::selectEffectAudit(int mode){
#if IPLUG_DSP
  if(mode&&!auditOwner){try{auditOwner=std::make_unique<mb4::EffectAudit>();publishedAudit.store(auditOwner.get(),std::memory_order_release);}catch(...){effectAudit.store(0,std::memory_order_relaxed);return false;}}
#endif
  effectAudit.store(mode,std::memory_order_release);return true;
}
#if IPLUG_EDITOR
void MB4Dynamics::OnIdle(){
  // VST3 main-thread idle timer is independent of window lifetime.
  // GUI display ticks may also pump this state, serially on the main thread.
  if(analysisDisplay&&(autoApplyLearn||analysisDisplay->token||analysisDisplay->review||analysisDisplay->reviewPending||analysisDisplay->manualPending||analysisDisplay->attached))analysisDisplay->pump(*this);
#if IPLUG_DSP
  syncLimiterLatency();
#endif
  Plugin::OnIdle();
}
void MB4Dynamics::OnUIClose(){telemetry.setVisualsRequested(false);audition.store(-1);effectAudit.store(0);if(analysisDisplay){analysisDisplay->detach();telemetry.setAnalysisFramesRequested(analysisDisplay->token||analysisDisplay->reviewPending||(analysisDisplay->mask&&autoApplyLearn));}Plugin::OnUIClose();}
#endif
#if IPLUG_DSP
void MB4Dynamics::syncLimiterLatency(){
  const int mode=GetParam(PeakAlgorithm)->Value()>=.5?1:0;
  const int latency=mode?mb4::TruePeakGuard::latencySamples(GetSampleRate()):0;
  if(GetLatency()!=latency)SetLatency(latency);
  activePeakAlgorithm.store(mode,std::memory_order_release);
}
void MB4Dynamics::OnReset(){syncLimiterLatency();engine.reset(GetSampleRate());activeAudit=publishedAudit.load(std::memory_order_acquire);if(activeAudit)activeAudit->reset(GetSampleRate());analysisEngine.reset(GetSampleRate());analysisToken=0;telemetry.reset(GetSampleRate());learner.resetAudio();}
void MB4Dynamics::GetBusName(ERoute route,int bus,int,WDL_String& str) const{str.Set(route==ERoute::kOutput?"Output":bus==0?"Main Input":"Sidechain");}
void MB4Dynamics::ProcessBlock(sample** in,sample** out,int frames){
  const mb4::ScopedFlushToZero flushSubnormalsForThisBlock;
  mb4::Settings p;for(int i=0;i<3;++i)p.cross[i]=GetParam(i)->Value();p.output=GetParam(Output)->Value();p.masterMix=GetParam(MasterMix)->Value()/100.;p.glueLink=GetParam(GlueLink)->Value()/100.;p.detectorHP=GetParam(DetectorHP)->Value();p.detectorLP=GetParam(DetectorLP)->Value();p.saturationCharacter=int(GetParam(SaturationStyle)->Value());p.saturationOversampling=int(GetParam(SaturationOS)->Value());p.peakProtection=int(GetParam(PeakProtection)->Value());p.peakAlgorithm=activePeakAlgorithm.load(std::memory_order_acquire);p.dynamicsResponse=int(GetParam(AppliedDynamics)->Value());p.sideDynamicsResponse=int(GetParam(AppliedSideDynamics)->Value());
  for(int b=0;b<4;++b){auto v=[&](int f){return GetParam(idx(b,f))->Value();};auto& a=p.band[b];
    a.threshold=v(Threshold);a.ratio=v(Ratio);a.attack=v(Attack);a.release=v(Release);a.knee=v(Knee);a.makeup=v(Makeup);a.range=v(Range);a.mix=v(Mix)/100.;a.source=int(v(Detector));a.rms=v(Mode)!=0;a.bypass=v(Bypass)!=0;a.solo=v(Solo)!=0;
    a.detail=GetParam(detailIdx(b))->Value()/100.;a.warmth=GetParam(warmthIdx(b))->Value()/100.;a.autoMakeup=GetParam(autoMakeupIdx(b))->Value()/100.;a.glue=GetParam(glueIdx(b))->Value();a.spectral=(a.source==mb4::InternalBand&&GetParam(wideIdx(b))->Value()==0.)||(a.source>=mb4::ExternalBand&&GetParam(spectralIdx(b))->Value()!=0);a.focus=GetParam(focusIdx(b,FocusEnable))->Value()!=0;a.manualFocus=GetParam(manualFocusIdx(b))->Value()!=0;a.fixedFocus=GetParam(fixedFocusIdx(b))->Value()!=0;a.focusHz=GetParam(focusIdx(b,FocusHz))->Value();a.focusQ=GetParam(focusIdx(b,FocusQ))->Value();a.focusDepth=GetParam(focusIdx(b,FocusDepth))->Value();a.focusWidth=GetParam(widthIdx(b))->Value();a.focusFlat=GetParam(shapeIdx(b))->Value()!=0;a.focusThreshold=GetParam(focusThresholdIdx(b))->Value();a.focusRatio=GetParam(focusRatioIdx(b))->Value();
  }
  p.count=int(GetParam(BandCount)->Value());
  p.audition=audition.load(std::memory_order_relaxed);
  auto* auditEngine=publishedAudit.load(std::memory_order_acquire);
  if(auditEngine!=activeAudit){activeAudit=auditEngine;if(activeAudit)activeAudit->reset(GetSampleRate());}
  if(engine.limiterAlgorithm()!=p.peakAlgorithm){if(auditEngine)auditEngine->reset(GetSampleRate());effectAudit.store(0,std::memory_order_relaxed);}
  engine.set(p);
  const int audit=(auditEngine&&!GetRenderingOffline()&&p.audition<0)?effectAudit.load(std::memory_order_acquire):0;
  if(auditEngine){if(GetRenderingOffline())auditEngine->reset(GetSampleRate());auditEngine->begin(audit,engine,p);}
  const bool l=IsChannelConnected(ERoute::kInput,0),r=IsChannelConnected(ERoute::kInput,1),sl=IsChannelConnected(ERoute::kInput,2),sr=IsChannelConnected(ERoute::kInput,3);
  const bool ol=IsChannelConnected(ERoute::kOutput,0),orr=IsChannelConnected(ERoute::kOutput,1);
  const mb4::Channels raw{l,r,sl,sr,ol,orr};
  const auto checked=auxIdentity.inspect(raw,in,frames);
  const bool allowMirror=acceptMirroredAux.load(std::memory_order_relaxed);
  const auto layout=allowMirror?raw:checked;
  const unsigned mask=unsigned(layout.sideLeft)|(unsigned(layout.sideRight)<<1);
  const bool playing=GetTransportIsRunning()&&!GetRenderingOffline();
  telemetry.observeTransport(playing);telemetry.observeDuplicate(auxIdentity.isDuplicate()&&!allowMirror);
  telemetry.observeRoute(mask,unsigned(l)|(unsigned(r)<<1));
  const auto request=learner.requested();
  mb4::Settings learnSettings;learnSettings.cross=request.overrideCross?request.cross:p.cross;learnSettings.count=p.count;
  for(int b=0;b<p.count;++b)if(request.focus[b].hz>0){auto& f=learnSettings.band[b];f.focus=true;f.source=request.internal?mb4::InternalBand:mb4::ExternalBand;f.focusHz=request.focus[b].hz;f.focusQ=request.focus[b].q;}
  const unsigned route=telemetry.routeVersion(), epoch=telemetry.resetVersion();
  if(analysisToken!=request.token||analysisRoute!=route||analysisEpoch!=epoch||analysisCount!=learnSettings.count||analysisCross!=learnSettings.cross){
    learner.resetAudio();analysisToken=0;analysisRoute=route;analysisEpoch=epoch;analysisCount=learnSettings.count;analysisCross=learnSettings.cross;
  }
  const bool learning=playing&&learner.beginBlock(GetSampleRate(),learnSettings.cross,request.internal||layout.sideConnected(),request.token);
  if(learning){if(analysisToken!=request.token){analysisEngine.reset(GetSampleRate());if(request.internal)learnProbe.reset(GetSampleRate());analysisToken=request.token;analysisRoute=route;analysisEpoch=epoch;analysisCount=learnSettings.count;analysisCross=learnSettings.cross;analysisEngine.set(learnSettings);}}
  const bool show=telemetry.visualsRequested();
  const bool capture=show||telemetry.analysisFramesRequested()||request.token;
  mb4::AnalysisSample analysis;
  for(int i=0;i<frames;++i){const auto x=layout.read(in,i);
    auto processed=engine.tick(x[0],x[1],x[2],x[3],layout.sideConnected(),nullptr,show);
    auto y=layout.adapt(auditEngine?auditEngine->tick(audit,processed,x[0],x[1],x[2],x[3],layout.sideConnected()):processed);
    if(learning&&learner.capturing()){analysisEngine.tick(x[0],x[1],request.internal?x[0]:x[2],request.internal?x[1]:x[3],request.internal||layout.sideConnected(),&analysis);if(request.internal){analysis.narrowMeasured=true;analysis.narrowPeak=learnProbe.tick(x[0],x[1],learnSettings.cross,learnSettings.count);analysis.narrowLower=learnProbe.lowerPeaks();}learner.push(analysis);}
    if(ol)out[0][i]=sample(y[0]);if(orr)out[1][i]=sample(y[1]);
    if(playing){mb4::Quad gr{}, detector{},focus{},focusDetector{};if(show)for(int j=0;j<4;++j){gr[j]=engine.effectiveReduction(j);detector[j]=engine.detectorAmplitude(j);focus[j]=engine.focusReduction(j);focusDetector[j]=engine.focusDetector(j);}
    const auto graph=show?layout.adapt(engine.compressionSignal()):y;
    telemetry.push(x[0],x[1],y[0],y[1],gr,x[2],x[3],mask,detector,focus,focusDetector,&graph,capture,show);}
  }
  effectAuditMilliDb.store(audit?auditEngine->milliDb():-120000,std::memory_order_relaxed);
  if(playing&&show){telemetry.publishMakeup(engine.makeupGains());telemetry.publishGlue(engine.glueGains());telemetry.publishSpectral(engine.spectralGains());telemetry.publishInternalCenters(engine.internalCenters());}
}
#endif
