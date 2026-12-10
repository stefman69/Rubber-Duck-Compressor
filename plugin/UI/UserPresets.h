#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <atomic>
#include <mutex>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <string>
#include <vector>
namespace mb4ui { namespace presets {
namespace fs=std::filesystem;
inline constexpr const char* extension=".rdpreset";
inline constexpr int pageSize=10;
inline std::string lower(std::string s){for(char& c:s)if(c>='A'&&c<='Z')c=char(c-'A'+'a');return s;}
inline bool isPreset(const fs::path& p){return lower(p.extension().u8string())==extension;}
inline fs::path withExtension(fs::path p){if(!isPreset(p))p+=extension;return p;}
struct Preferences {int strength=1,autoApply=0,showSide=1,showDucks=1,mirroredAux=0,scale=100;};
inline bool valid(const Preferences& p){auto bit=[](int x){return x==0||x==1;};return p.strength>=0&&p.strength<5&&bit(p.autoApply)&&bit(p.showSide)&&bit(p.showDucks)&&bit(p.mirroredAux)&&(p.scale>=50&&p.scale<=125);}
template<size_t N> struct State {std::array<double,N> values{};Preferences prefs;};
template<size_t N> bool save(const fs::path& path,const State<N>& s) noexcept {try{
 if(path.empty()||!valid(s.prefs))return false;for(double v:s.values)if(!std::isfinite(v))return false;
 static std::atomic<unsigned long long> serial{0};auto tmp=path;tmp+=".rubber-duck-tmp-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+"-"+std::to_string(serial.fetch_add(1));std::error_code ec;
 {std::ofstream f(tmp,std::ios::binary|std::ios::trunc);f.imbue(std::locale::classic());if(!f)return false;auto p=s.prefs;f<<"RubberDuckPreset 1\n"<<N<<'\n'<<p.strength<<' '<<p.autoApply<<' '<<p.showSide<<' '<<p.showDucks<<' '<<p.mirroredAux<<' '<<p.scale<<'\n'<<std::setprecision(17);for(double v:s.values)f<<v<<'\n';f<<"END\n";f.close();if(!f){fs::remove(tmp,ec);return false;}}
 fs::rename(tmp,path,ec);if(ec){std::error_code ignored;fs::remove(tmp,ignored);return false;}return true;
 }catch(...){return false;}}
template<size_t N> bool load(const fs::path& path,State<N>& out) noexcept {try{
 std::error_code ec;auto size=fs::file_size(path,ec);if(ec||size>65536)return false;
 std::ifstream f(path,std::ios::binary);f.imbue(std::locale::classic());std::string magic,end;int version=0;size_t count=0;State<N> s;
 if(!(f>>magic>>version>>count)||magic!="RubberDuckPreset"||version!=1||count!=N)return false;
 auto& p=s.prefs;if(!(f>>p.strength>>p.autoApply>>p.showSide>>p.showDucks>>p.mirroredAux>>p.scale)||!valid(p))return false;
 for(double& v:s.values)if(!(f>>v)||!std::isfinite(v))return false;
 if(!(f>>end)||end!="END")return false;f>>std::ws;if(!f.eof())return false;out=s;return true;
 }catch(...){return false;}}
inline bool ensureDirectory(const fs::path& root) noexcept {try{if(root.empty())return false;std::error_code ec;fs::create_directories(root,ec);return !ec&&fs::is_directory(root,ec)&&!ec;}catch(...){return false;}}
inline fs::path normalized(const fs::path& p){std::error_code ec;auto q=fs::weakly_canonical(p,ec);return ec?p.lexically_normal():q;}
inline std::vector<fs::path> catalog(const fs::path& root){std::vector<fs::path> result;try{
 if(root.empty())return result;auto add=[&](const fs::path& p){std::error_code ec;if(isPreset(p)&&fs::is_regular_file(p,ec)&&!ec){auto q=normalized(p);if(std::find(result.begin(),result.end(),q)==result.end())result.push_back(q);}};
 std::error_code ec;for(fs::directory_iterator it(root,ec),end;!ec&&it!=end;it.increment(ec))add(it->path());
 std::ifstream index(root/"locations.txt",std::ios::binary);std::string s;while(std::getline(index,s)){if(!s.empty()&&s.size()<32768){try{add(fs::u8path(s));}catch(...){}}}
 std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){auto x=lower(a.stem().u8string()),y=lower(b.stem().u8string());return x==y?a.u8string()<b.u8string():x<y;});
 }catch(...){}return result;}
inline bool remember(const fs::path& root,const fs::path& file) noexcept {try{static std::mutex mutex;std::lock_guard<std::mutex> lock(mutex);if(!ensureDirectory(root))return false;auto p=normalized(file);if(p.parent_path()==normalized(root))return true;auto list=catalog(root);if(std::find(list.begin(),list.end(),p)!=list.end())return true;auto s=p.u8string();if(s.find_first_of("\r\n")!=std::string::npos)return false;std::ofstream f(root/"locations.txt",std::ios::binary|std::ios::app);f<<s<<'\n';f.close();return bool(f);}catch(...){return false;}}
}}
