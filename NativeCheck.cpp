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
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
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
  IEditController* ctrl=nullptr;require(component->queryInterface(INLINE_UID_OF(IEditController),reinterpret_cast<void**>(&ctrl))==kResultOk&&ctrl,"single-component controller missing");require(ctrl->getParameterCount()>=109,"parameter count too small");step("PASS component and parameters");
  step("NATIVE CHECK: create and attach native editor twice");
  for(int i=0;i<2;++i){auto* view=ctrl->createView(ViewType::kEditor);require(view!=nullptr,"createView failed");require(view->isPlatformTypeSupported(kPlatformTypeHWND)==kResultTrue,"HWND not supported");
    HWND window=CreateWindowExW(0,L"STATIC",L"Rubber Duck native editor check",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,0,0,1080,800,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);require(window!=nullptr,"host window creation failed");ShowWindow(window,SW_SHOWNOACTIVATE);
    require(view->attached(window,kPlatformTypeHWND)==kResultOk,"editor attach failed");pump();require(view->removed()==kResultOk,"editor removal failed");view->release();DestroyWindow(window);pump();step("PASS editor attach/draw/close");
  }
  ctrl->release();require(component->terminate()==kResultOk,"component termination failed");component->release();factory->release();require(exit(),"ExitDll failed");FreeLibrary(module);CoUninitialize();step("PASS RUBBER DUCK NATIVE LOAD");return 0;
}catch(const std::exception& e){std::cerr<<"NATIVE CHECK FAILED: "<<e.what()<<std::endl;return 1;}}
