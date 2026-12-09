// Windows-only VST3 smoke host. Runs in a disposable process before deployment.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <objbase.h>
#include <iostream>
#include <cstring>
#include <stdexcept>
#include <filesystem>
#include <fstream>
#include <vector>
#include <iterator>
#include <array>
#include <cmath>
#include <algorithm>
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/vstspeaker.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivsthostapplication.h"
using namespace Steinberg;
using namespace Steinberg::Vst;
static void require(bool b,const char* message){if(!b)throw std::runtime_error(message);}
static void step(const char* msg){std::cout<<msg<<std::endl;}
class Host final:public IHostApplication {
  uint32 refs=1;
public:
  tresult PLUGIN_API queryInterface(const TUID id,void** obj) override {
    *obj=nullptr;
    if(!std::memcmp(id,INLINE_UID_OF(FUnknown),16)||!std::memcmp(id,INLINE_UID_OF(IHostApplication),16)){
      *obj=static_cast<IHostApplication*>(this);addRef();return kResultOk;
    }return kNoInterface;
  }
  uint32 PLUGIN_API addRef() override{return ++refs;}
  uint32 PLUGIN_API release() override{return --refs;}
  tresult PLUGIN_API getName(String128 name) override{const char* n="Rubber Duck smoke host";size_t i=0;for(;n[i];++i)name[i]=n[i];name[i]=0;return kResultOk;}
  tresult PLUGIN_API createInstance(TUID,TUID,void** obj) override{*obj=nullptr;return kNoInterface;}
};
static void pump(){for(int i=0;i<30;++i){MSG m;while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}Sleep(10);}}
// Actual VST3 processing, with host parameter writes through the controller.
// This catches a working editor/meter but ineffective audible output.
// Namespace-scope constant avoids MSVC treating a captured local as a
// nonconstant array extent when std::min binds it by reference.
static constexpr int kEffectCheckBlockSize=256;
static void checkEffects(IComponent* component,IEditController* ctrl){
  IAudioProcessor* processor=nullptr;
  require(component->queryInterface(INLINE_UID_OF(IAudioProcessor),reinterpret_cast<void**>(&processor))==kResultOk&&processor,"audio processor missing");
  std::array<ParamValue,133> saved{};for(ParamID i=0;i<saved.size();++i)saved[i]=ctrl->getParamNormalized(i);
  auto set=[&](ParamID id,double plain){const auto norm=ctrl->plainParamToNormalized(id,plain);require(ctrl->setParamNormalized(id,norm)==kResultOk,"native parameter write rejected");require(std::abs(ctrl->getParamNormalized(id)-norm)<.001,"native parameter did not change");};
  SpeakerArrangement ins[2]={SpeakerArr::kStereo,SpeakerArr::kStereo},outs[1]={SpeakerArr::kStereo};
  require(processor->setBusArrangements(ins,2,outs,1)==kResultOk,"stereo sidechain arrangement rejected");
  require(component->activateBus(kAudio,kInput,0,true)==kResultOk&&component->activateBus(kAudio,kInput,1,true)==kResultOk&&component->activateBus(kAudio,kOutput,0,true)==kResultOk,"native bus activation failed");
  constexpr double rate=48000.,pi=3.14159265358979323846;
  ProcessSetup setup{};setup.processMode=kOffline;setup.symbolicSampleSize=kSample32;setup.maxSamplesPerBlock=kEffectCheckBlockSize;setup.sampleRate=rate;
  require(processor->setupProcessing(setup)==kResultOk,"native audio setup failed");
  // Parameter IDs are append-only; use plain-to-normalized host conversion.
  set(132,0);set(131,0);set(130,0);set(117,6);set(118,1); // Saved Bass and Kick learning hints (no direct DSP change).
  set(0,217);set(1,330);set(2,2200);set(3,5.4);set(52,100);set(53,4);
  for(int b=0;b<4;++b){const int base=4+12*b;set(base,-120);set(base+1,1);set(base+5,0);set(base+6,24);set(base+7,100);set(base+8,2);set(base+10,0);set(base+11,0);set(86+b,1);set(54+4*b,0);}
  set(4,-46.2);set(5,6.6);set(6,3);set(7,110);set(10,17.6);set(54,1);set(55,85);set(56,2);set(57,24);set(78,-65);set(82,8);set(22,10.6);
  require(component->setActive(true)==kResultOk,"native audio activation failed");
  auto render=[&](int mask){
    for(int b=0;b<4;++b){set(90+b,mask&(256|512)?2:mask&1?3:0);set(94+b,mask&2?100:0);set(98+b,mask&4?100:0);set(119+b,mask&128?100:0);}
    set(123,mask&512?100:0);
    // Band 2 has a neutral ordinary compressor. An 85 Hz sidechain must
    // still be able to duck the manually selected 250 Hz range by 60 dB.
    set(58,mask&(8|16)?1:0);set(59,250);set(60,2);set(61,60);set(71,.6);set(75,1);set(79,-48);set(83,8);set(110,mask&8?1:0);set(114,mask&16?1:0);
    require(processor->setProcessing(true)==kResultOk,"native processing start failed");
    std::array<Sample32,kEffectCheckBlockSize> l{},r{},sl{},sr{},ol{},orr{};
    Sample32* mainPtrs[]={l.data(),r.data()},*auxPtrs[]={sl.data(),sr.data()},*outPtrs[]={ol.data(),orr.data()};
    AudioBusBuffers inputs[2]{},outputs[1]{};inputs[0].numChannels=inputs[1].numChannels=outputs[0].numChannels=2;inputs[0].channelBuffers32=mainPtrs;inputs[1].channelBuffers32=auxPtrs;outputs[0].channelBuffers32=outPtrs;
    ProcessContext context{};context.sampleRate=rate;context.state=ProcessContext::kPlaying;
    ProcessData data{};data.processMode=kOffline;data.symbolicSampleSize=kSample32;data.numSamples=kEffectCheckBlockSize;data.numInputs=2;data.numOutputs=1;data.inputs=inputs;data.outputs=outputs;data.processContext=&context;
    std::vector<double> samples;samples.reserve(96000);
    for(int n=0;n<5*int(rate);n+=kEffectCheckBlockSize){data.numSamples=std::min(kEffectCheckBlockSize,5*int(rate)-n);context.projectTimeSamples=n;inputs[0].silenceFlags=inputs[1].silenceFlags=outputs[0].silenceFlags=0;
      for(int j=0;j<data.numSamples;++j){const double t=(n+j)/rate,ph=std::fmod(t,.5),env=.30+.7*std::exp(-ph/.13);l[j]=Sample32(env*(.27*std::sin(2*pi*85*t)+.12*std::sin(2*pi*250*t)+.10*std::sin(2*pi*580*t)+.05*std::sin(2*pi*1500*t)+.025*std::sin(2*pi*3200*t)));if(mask&2048)l[j]=Sample32(.15*std::sin(2*pi*10560*t));if(mask&4096)l[j]=Sample32(.8*std::sqrt(2.)*std::sin(.5*pi*(n+j)+pi*.25));if(mask&(64|128))l[j]=Sample32((t<2.? .4:.012)*std::sin(2*pi*230*t));if(mask&(256|512|8192))l[j]=Sample32((ph<.10?.45:.002)*std::sin(2*pi*90*t)+.04*std::sin(2*pi*2400*t));r[j]=-l[j];sl[j]=Sample32((mask&(16|32|64|128|256|512|2048|4096)?0.:1.)*(.2+.8*std::exp(-ph/.09))*.8*std::sin(2*pi*85*t));sr[j]=-sl[j];ol[j]=orr[j]=0;}
      require(processor->process(data)==kResultOk,"native audio callback failed");
      for(int j=0;j<data.numSamples;++j){require(std::isfinite(ol[j])&&std::isfinite(orr[j]),"native nonfinite output");if(n+j>=3*int(rate))samples.push_back(ol[j]);}
    }
    require(processor->setProcessing(false)==kResultOk,"native processing stop failed");return samples;
  };
  const auto base=render(0);double energy=0.;for(double x:base)energy+=x*x;require(energy>1e-3,"native audio returned silence");
  for(int mask:{1,2,4,7,8}){const auto changed=render(mask);require(changed.size()==base.size(),"native audio sample count changed");double power=0.,delta=0.;for(size_t i=0;i<base.size();++i){power+=changed[i]*changed[i];const double e=changed[i]-base[i];delta+=e*e;}const double level=10*std::log10(power/energy);std::cout<<"NATIVE EFFECT mask "<<mask<<" level "<<level<<" dB, relative difference "<<10*std::log10(std::max(delta/energy,1e-24))<<" dB"<<std::endl;require(delta/energy>.003,"native effect did not materially alter audio buffers");if(mask==1)require(level< -1.8,"native glue did not attenuate output");if(mask==2)require(level>.65,"native recovery did not restore output");if(mask==8){double bs=0.,bc=0.,cs=0.,cc=0.;for(size_t i=0;i<base.size();++i){const double ph=2*pi*250.*double(i)/rate;bs+=base[i]*std::sin(ph);bc+=base[i]*std::cos(ph);cs+=changed[i]*std::sin(ph);cc+=changed[i]*std::cos(ph);}const double ref=std::hypot(bs,bc);require(ref>1.,"native manual focus reference tone missing");const double depth=20.*std::log10(std::max(std::hypot(cs,cc)/ref,1e-12));std::cout<<"NATIVE MANUAL FOCUS 250 Hz "<<depth<<" dB with 85 Hz sidechain"<<std::endl;require(depth< -45.,"native manual focus did not deliver deep independent ducking");}}
  // Compare a fixed cut with a silent sidechain against a matching silent-sidechain reference.
  const auto fixed=render(16),silentReference=render(32);
  double bs=0.,bc=0.,cs=0.,cc=0.;for(size_t i=0;i<fixed.size();++i){const double ph=2*pi*250.*double(i)/rate;bs+=silentReference[i]*std::sin(ph);bc+=silentReference[i]*std::cos(ph);cs+=fixed[i]*std::sin(ph);cc+=fixed[i]*std::cos(ph);}
  require(std::hypot(bs,bc)>1.,"native fixed focus reference tone missing");const double fixedDepth=20.*std::log10(std::max(std::hypot(cs,cc)/std::hypot(bs,bc),1e-12));std::cout<<"NATIVE FIXED FOCUS 250 Hz "<<fixedDepth<<" dB with silent sidechain"<<std::endl;require(fixedDepth<-45.,"native fixed cut depends on detector or lacks depth");
  // Isolate upward compression in a neutral one-band instance; only the new
  // Detail parameter changes. The final two seconds contain quiet audio.
  set(53,1);set(3,0);set(5,1);set(12,1);set(54,0);
  const auto detailOff=render(64),detailOn=render(128);
  double quietOff=0.,quietOn=0.;for(size_t i=0;i<detailOff.size();++i){quietOff+=detailOff[i]*detailOff[i];quietOn+=detailOn[i]*detailOn[i];}
  require(quietOff>1.e-4,"native detail reference missing");const double detailDb=10.*std::log10(quietOn/quietOff);std::cout<<"NATIVE DETAIL quiet gain "<<detailDb<<" dB"<<std::endl;require(detailDb>3.&&detailDb<24.01,"native detail failed to lift quiet audio within its gain bound");
  // A rhythmic bass trigger should move the sustained high tone through
  // the shared main-signal detector. Constant tones settle to similar local
  // and shared gains, so their steady-state difference is not a link test.
  set(53,2);set(12,1);set(24,1);set(5,1);set(17,1);
  const auto glueDry=render(8192),unlinked=render(256),linked=render(512);
  auto tone=[&](const std::vector<double>& samples,double hz,double start,double end){
    double c=0.,s=0.;int count=0;
    for(size_t i=0;i<samples.size();++i){const double t=double(i)/rate,ph=std::fmod(t,.5);if(ph<start||ph>=end)continue;const double angle=2*pi*hz*t;c+=samples[i]*std::cos(angle);s+=samples[i]*std::sin(angle);++count;}
    require(count>0,"native glue window missing");return 2.*std::hypot(c,s)/count;
  };
  auto relative=[&](const std::vector<double>& output,double hz,double start,double end){const double ref=tone(glueDry,hz,start,end);require(ref>.005,"native glue reference tone missing");return 20.*std::log10(std::max(tone(output,hz,start,end)/ref,1e-12));};
  const double low=relative(linked,90.,.05,.10),high=relative(linked,2400.,.05,.10),quiet=relative(linked,2400.,.35,.45),local=relative(unlinked,2400.,.05,.10),localQuiet=relative(unlinked,2400.,.35,.45);
  std::cout<<"NATIVE GLUE LINK bass / high during trigger "<<low<<" / "<<high<<" dB; high between triggers "<<quiet<<" dB; unlinked high "<<local<<" / "<<localQuiet<<" dB"<<std::endl;
  require(low<-.5&&high<-.5&&low>-2.1&&high>-2.1,"native linked glue depth outside gentle budget");
  require(std::abs(low-high)<.35,"native glue link did not coordinate bands");
  require(high<quiet-.5&&(quiet-high)>(localQuiet-local)+.35,"native glue link lacks shared rhythmic movement");
  // One conventional external compressor; low-frequency trigger rejected by HP.
  set(53,1);set(12,3);set(86,0);set(4,-25);set(5,8);set(10,12);set(54,0);set(124,0);set(125,0);
  const auto detectorOff=render(1024);set(124,500);const auto detectorOn=render(1024);
  double unfiltered=0.,filtered=0.;for(size_t i=0;i<detectorOff.size();++i){unfiltered+=detectorOff[i]*detectorOff[i];filtered+=detectorOn[i]*detectorOn[i];}
  require(unfiltered>1e-4&&filtered>unfiltered*1.5,"native detector high-pass did not reduce low-frequency triggering");
  set(5,1);set(124,0);set(125,0);set(126,0);const auto originalColor=render(4);
  for(int style=1;style<=3;++style){set(126,style);const auto alternate=render(4);double diff=0.,energy=0.;for(size_t i=0;i<alternate.size();++i){const double d=alternate[i]-originalColor[i];diff+=d*d;energy+=originalColor[i]*originalColor[i];}require(energy>1.e-4&&diff/energy>1.e-4,"native saturation character has no effect");}
  // Compare the folded third harmonic of a 10.56 kHz tone at 48 kHz.
  // A real oversampled render must reduce 16.32 kHz alias energy, not merely
  // accept the menu parameter. The linear signal has no reported latency.
  set(126,0);set(127,0);const auto osBase=render(4|2048);const auto cleanBase=render(2048);
  auto folded=[&](const std::vector<double>& v){double c=0.,s=0.;for(size_t i=0;i<v.size();++i){const double ph=2*pi*16320.*double(i)/rate;c+=v[i]*std::cos(ph);s+=v[i]*std::sin(ph);}return std::hypot(c,s);};
  require(folded(osBase)>1.e-3,"native alias reference missing");
  for(int quality=1;quality<=2;++quality){set(127,quality);const auto os=render(4|2048);const auto clean=render(2048);const double aliasRatio=folded(os)/folded(osBase);std::cout<<"NATIVE OVERSAMPLING "<<(1<<quality)<<"x folded third harmonic "<<20.*std::log10(std::max(aliasRatio,1.e-12))<<" dB relative to 1x"<<std::endl;require(aliasRatio<.65,"native oversampling did not reduce alias");require(clean==cleanBase,"oversampling changed unsaturated signal");}
  set(127,0);set(3,24);set(128,2);const auto guarded=render(2048);double maxPeak=0.;for(double x:guarded)maxPeak=std::max(maxPeak,std::abs(x));require(maxPeak>.5&&maxPeak<=.891252,"native sample peak protection failed");set(128,0);set(3,0);require(processor->getLatencySamples()==0,"unexpected host latency");
  // Verify the newly saved response reaches the actual VST3 audio engine.
  set(53,1);set(12,1);set(4,-30);set(5,6);set(6,10);set(7,400);set(8,0);set(10,24);set(13,0);set(130,0);
  const auto standardResponse=render(2048);set(130,2);const auto muResponse=render(2048);
  double standardEnergy=0.,muEnergy=0.;for(size_t i=0;i<standardResponse.size();++i){standardEnergy+=standardResponse[i]*standardResponse[i];muEnergy+=muResponse[i]*muResponse[i];}
  require(standardEnergy>1e-4&&muEnergy>standardEnergy*1.15,"native variable-mu response failed to alter compression curve");
  set(130,0);const auto standardTail=render(64);set(130,1);const auto opticalTail=render(64);double normalTailEnergy=0.,opticalTailEnergy=0.;for(size_t i=0;i<standardTail.size();++i){normalTailEnergy+=standardTail[i]*standardTail[i];opticalTailEnergy+=opticalTail[i]*opticalTail[i];}
  require(normalTailEnergy>1e-4&&opticalTailEnergy<normalTailEnergy*.99,"native optical response lacks slow recovery tail");set(130,0);
  // An fs/4 tone at pi/4 has samples below -1 dBFS but an intersample peak
  // above 0 dBTP. Verify the fundamental amplitude, not only sample peaks.
  set(53,1);set(5,1);set(3,0);set(54,0);set(128,2);set(131,0);
  const auto sp=render(4096);auto reconstructed=[&](const std::vector<double>& v){double c=0.,s=0.;for(size_t i=0;i<v.size();++i){c+=v[i]*std::cos(.5*pi*i);s+=v[i]*std::sin(.5*pi*i);}return 2.*std::hypot(c,s)/v.size();};
  require(reconstructed(sp)>1.05,"native intersample reference missing");
  auto reconfigure=[&](){require(component->setActive(false)==kResultOk,"native limiter deactivation failed");require(processor->setupProcessing(setup)==kResultOk,"native limiter setup failed");require(component->setActive(true)==kResultOk,"native limiter activation failed");};
  set(131,1);reconfigure();require(processor->getLatencySamples()==240,"native true peak latency incorrect");
  const auto tp=render(4096);const double corrected=reconstructed(tp);std::cout<<"NATIVE TRUE PEAK "<<20.*std::log10(reconstructed(sp))<<" -> "<<20.*std::log10(corrected)<<" dBTP, 240 samples"<<std::endl;
  require(corrected>.65&&corrected<=.891251,"native true peak correction failed");
  set(131,0);set(128,0);reconfigure();require(processor->getLatencySamples()==0,"native sample peak latency not restored");
  require(component->setActive(false)==kResultOk,"native deactivation failed");for(ParamID i=0;i<saved.size();++i)require(ctrl->setParamNormalized(i,saved[i])==kResultOk,"native parameter restoration failed");processor->release();step("PASS native VST3 output A/B: isolated glue, recovery, saturation and combined controls");
}
int wmain(int argc,wchar_t** argv){try{
  require(argc==2,"expected DLL path");CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
  step("NATIVE CHECK: LoadLibrary");HMODULE module=LoadLibraryW(argv[1]);if(!module){std::cerr<<"Win32 error "<<GetLastError()<<std::endl;return 2;}
  // The bytes must be in the actual resource table, not merely in a C++ array.
  const auto resources=std::filesystem::path(argv[1]).parent_path().parent_path()/L"Resources";
  struct Asset {const wchar_t* name;const wchar_t* kind;const wchar_t* relative;};
  const Asset assets[]={{L"DUCK.PNG",L"PNG",L"images/duck.png"},
    {L"BATH-TILES.PNG",L"PNG",L"images/bath-tiles.png"},
    {L"SOAP-BUBBLE.PNG",L"PNG",L"images/soap-bubble.png"},
    {L"ROBOTO-REGULAR.TTF",L"TTF",L"fonts/Roboto-Regular.ttf"}};
  for(const auto& a:assets){
    std::cout<<"NATIVE RESOURCE: ";
    for(const wchar_t* ch=a.kind;*ch;++ch)std::cout<<static_cast<char>(*ch);
    std::cout<<" / ";for(const wchar_t* ch=a.name;*ch;++ch)std::cout<<static_cast<char>(*ch);
    std::cout<<std::endl;
    HRSRC res=FindResourceW(module,a.name,a.kind);
    if(!res){std::cerr<<"FindResourceW error "<<GetLastError()<<std::endl;throw std::runtime_error("missing named native resource (see preceding line)");}
    DWORD size=SizeofResource(module,res);HGLOBAL handle=LoadResource(module,res);
    const void* data=handle?LockResource(handle):nullptr;
    require(data&&size,"empty native resource");
    std::ifstream file(resources/a.relative,std::ios::binary);
    require(bool(file),"missing physical bundle resource");
    std::vector<char> bytes((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
    require(bytes.size()==size&&std::memcmp(bytes.data(),data,size)==0,"native resource differs from packaged file");
    std::cout<<"PASS native resource bytes: "<<size<<std::endl;
  }
  step("PASS native PNG and font resources");
  auto init=reinterpret_cast<bool(*)()>(GetProcAddress(module,"InitDll"));auto exit=reinterpret_cast<bool(*)()>(GetProcAddress(module,"ExitDll"));auto factoryProc=reinterpret_cast<IPluginFactory*(*)()>(GetProcAddress(module,"GetPluginFactory"));
  require(init&&exit&&factoryProc,"missing VST3 entry points");require(init(),"InitDll failed");auto* factory=factoryProc();require(factory!=nullptr,"null factory");
  PClassInfo info{};bool found=false;for(int32 i=0;i<factory->countClasses();++i){PClassInfo c{};if(factory->getClassInfo(i,&c)==kResultOk){std::cout<<"Factory class: "<<c.name<<" / "<<c.category<<std::endl;if(std::strcmp(c.category,kVstAudioEffectClass)==0){info=c;found=true;break;}}}
  require(found&&std::strcmp(info.name,"Rubber Duck")==0,"effect class/name missing");Host host;
  step("NATIVE CHECK: create component and initialize");IComponent* component=nullptr;require(factory->createInstance(info.cid,INLINE_UID_OF(IComponent),reinterpret_cast<void**>(&component))==kResultOk&&component,"component creation failed");require(component->initialize(&host)==kResultOk,"component initialization failed");
  IEditController* ctrl=nullptr;require(component->queryInterface(INLINE_UID_OF(IEditController),reinterpret_cast<void**>(&ctrl))==kResultOk&&ctrl,"single-component controller missing");require(ctrl->getParameterCount()>=133,"parameter count too small");step("PASS component and parameters");
  checkEffects(component,ctrl);
  step("NATIVE CHECK: create and attach native editor twice");
  for(int i=0;i<2;++i){auto* view=ctrl->createView(ViewType::kEditor);require(view!=nullptr,"createView failed");require(view->isPlatformTypeSupported(kPlatformTypeHWND)==kResultTrue,"HWND not supported");
    HWND window=CreateWindowExW(0,L"STATIC",L"Rubber Duck native editor check",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,0,0,1080,800,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);require(window!=nullptr,"host window creation failed");ShowWindow(window,SW_SHOWNOACTIVATE);
    require(view->attached(window,kPlatformTypeHWND)==kResultOk,"editor attach failed");pump();require(view->removed()==kResultOk,"editor removal failed");view->release();DestroyWindow(window);pump();step("PASS editor attach/draw/close");
  }
  ctrl->release();require(component->terminate()==kResultOk,"component termination failed");component->release();factory->release();require(exit(),"ExitDll failed");FreeLibrary(module);CoUninitialize();step("PASS RUBBER DUCK NATIVE LOAD");return 0;
}catch(const std::exception& e){std::cerr<<"NATIVE CHECK FAILED: "<<e.what()<<std::endl;return 1;}}
