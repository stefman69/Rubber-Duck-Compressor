#pragma once
#include <array>
#include <cmath>
#include <algorithm>
namespace mb4 {
// iPlug2 VST3 uses max main bus width (2) as auxiliary offset.
struct Channels { bool left,right,sideLeft,sideRight,outLeft,outRight;
  template<class T> std::array<double,4> read(T** in,int i)const {
    const double l=left?in[0][i]:0.,r=right?in[1][i]:l;
    const double sl=sideLeft?in[2][i]:0.,sr=sideRight?in[3][i]:0.;
    return {l,r,sideLeft?sl:sr,sideRight?sr:sl};
  }
  bool sideConnected()const{return sideLeft||sideRight;}
  std::array<double,2> adapt(std::array<double,2> y)const{if(!outRight)y[0]=y[1]=(y[0]+y[1])*.5;return y;}
};
// The host can expose an active aux bus even when it feeds a copy of main.
// Only reject near sample-identical non-silent blocks, NOT similar spectra.
// Retain classification across silence; a distinct non-silent signal recovers.
class AuxIdentity {
  bool duplicate=false;
public:
  bool isDuplicate()const{return duplicate;}
  template<class T> Channels inspect(Channels c,T** in,int frames){
    if(!c.sideConnected()){duplicate=false;return c;}
    double main=0,aux=0,error=0;
    for(int i=0;i<frames;++i){auto x=c.read(in,i);for(int j=0;j<2;++j){main+=x[j]*x[j];aux+=x[j+2]*x[j+2];const double d=x[j]-x[j+2];error+=d*d;}}
    if(aux>1e-12*frames){duplicate=main>1e-12*frames&&error<=1e-12*std::max(main,aux);}
    if(duplicate)c.sideLeft=c.sideRight=false;
    return c;
  }
};
}
