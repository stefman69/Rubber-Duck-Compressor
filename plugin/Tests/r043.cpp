#include "../DSP/StateMigration.h"
#include <vector>
#include <cstring>
#include <limits>
#include <iostream>
#include <stdexcept>
using namespace mb4;
void check(bool b,const char* why){if(!b)throw std::runtime_error(why);}
struct Chunk {
  std::vector<unsigned char> bytes;
  int Size()const{return int(bytes.size());}
  template<class T> int Put(const T* v){const auto* p=reinterpret_cast<const unsigned char*>(v);bytes.insert(bytes.end(),p,p+sizeof(T));return Size();}
  template<class T> int Get(T* v,int pos)const{if(pos<0||pos>Size()-int(sizeof(T)))return -1;std::memcpy(v,bytes.data()+pos,sizeof(T));return pos+sizeof(T);}
};
int main(){try{
  int cases=0;
  for(int count:supportedStateCounts)for(int prefix:{0,3,16})for(bool bypass:{false,true}){
    Chunk state;state.bytes.resize(prefix,0xac);std::array<double,stateParamCount> input{},out{};out.fill(-999.);
    for(int i=0;i<count;++i){input[i]=(i%2?-1.:1.)*(i+.125);state.Put(&input[i]);}
    const std::int32_t marker=1;if(bypass)state.Put(&marker);
    int calls=0;auto decode=[&](const Chunk& c,int pos){++calls;for(int i=0;i<stateParamCount;++i){pos=c.Get(&out[i],pos);if(pos<0)return -1;}return pos;};
    const int end=restoreParameterState(state,prefix,decode);
    check(calls==1&&end==prefix+count*int(sizeof(double)),"state length and native end offset");
    check(out==input,"stored values exact, missing appended flags zero");
    if(bypass){std::int32_t got=0;check(state.Get(&got,end)==state.Size()&&got==marker,"bypass word preserved at original offset");}
    ++cases;
  }
  std::cout<<"PASS "<<cases<<" supported layout/prefix/bypass combinations; exact values and bypass offsets\n";
  int invalid=0;
  for(int count:supportedStateCounts){for(double bad:{std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity(),-std::numeric_limits<double>::infinity()}){
    Chunk c;for(int i=0;i<count;++i){const double v=i==count-1?bad:0.;c.Put(&v);}int calls=0;
    check(restoreParameterState(c,0,[&](const Chunk&,int){++calls;return 0;})==-1&&calls==0,"nonfinite payload rejected before decode");++invalid;}}
  for(int bytes:{0,1,8,86*8-1,86*8+1,109*8+1,110*8,109*8+8}){Chunk c;c.bytes.resize(bytes);int calls=0;check(restoreParameterState(c,0,[&](const Chunk&,int){++calls;return 0;})==-1&&calls==0,"unknown/truncated payload rejected");++invalid;}
  Chunk empty;for(int pos:{-1,1,std::numeric_limits<int>::max()}){check(restoreParameterState(empty,pos,[](const Chunk&,int){return 0;})==-1,"invalid offset rejected");++invalid;}
  std::cout<<"PASS "<<invalid<<" invalid layouts, nonfinite values and offsets; no decoder calls\n";
  Chunk legacy;legacy.bytes.resize(86*8);check(restoreParameterState(legacy,0,[](const Chunk&,int){return -1;})==-1,"base decode failure propagated");
  check(restoreParameterState(legacy,0,[](const Chunk&,int){return 8;})==-1,"short base decode rejected");
  std::cout<<"PASS legacy base decoder failures\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
