#include <chrono>
#include "../DSP/AutoLearn.h"
#include "../UI/Branding.h"
#include <iostream>
#include <stdexcept>
void check(bool ok,const char* m){if(!ok)throw std::runtime_error(m);}
int main(){try{using namespace mb4ui;
 BubbleMotion b;auto first=b.pose(2);b.advance(true,.05f);auto moved=b.pose(2);check(first.dx!=moved.dx&&first.dy!=moved.dy,"bubble moves during playback");for(int i=0;i<10000;++i){b.advance(true,.017f);auto q=b.pose(i%50);check(std::abs(q.dx)<=1.61&&q.dy>=-4.71&&q.dy<=.71&&q.radius>=4.5&&q.radius<=6.71,"bounded bob and size");}b.advance(false,1);check(b.phase==0&&b.pose(2).dx==first.dx,"stop resets bubbles");check(tilesPNG[0]==137&&bubblePNG[0]==137,"embedded bath and soap art");std::cout<<"PASS R015 bounded soap bubble bobbing / stop reset / embedded artwork\n";
 // Verify the peak-dependent foam ribbon and bounded three-layer cluster.
 const float valley=FoamCluster::strength(-70,-65),peak=FoamCluster::strength(-12,-40);
 check(peak>valley&&FoamCluster::backboneHeight(peak)>FoamCluster::backboneHeight(valley),"peak thickens foam backbone");
 check(FoamCluster::strength(-110,-110)==0,"silent input has no cluster");
 int lowCount=0,highCount=0;for(int j=0;j<3;++j){lowCount+=FoamCluster::sprite(valley,0,j,b).radius>0;highCount+=FoamCluster::sprite(peak,0,j,b).radius>0;}
 check(highCount==3&&highCount>lowCount,"strong peak has clustered bubbles and accent");
 for(int i=0;i<FoamCluster::anchors;++i)for(int k=0;k<3;++k){auto q=FoamCluster::sprite(peak,i,k,b);check(q.radius>0&&q.radius<=13.f&&q.dy<=-q.radius*.60f&&std::abs(q.dx)<8,"bounded bubble above water");}
 check(FoamCluster::maxSprites==108,"fixed sprite budget");
 std::cout<<"PASS R016 connected foam height / peak density / accent layer / water anchoring / bounded budget\n";
 for(float h:{0.f,1.f,4.f,15.f,30.f,60.f,120.f}){check(GapFoam::count(h)<=GapFoam::layers,"gap sprite budget");check(GapFoam::backbone(h)<=h,"foam stays in gap");for(int i=0;i<GapFoam::anchors;++i)for(int j=0;j<GapFoam::count(h);++j){const auto a=GapFoam::sprite(h,i,j,b);check(a.radius>0&&a.dy+a.radius<=.001f&&-a.dy+a.radius<=h+.001f,"bubble inside gap");}}
 check(GapFoam::count(60)>GapFoam::count(15)&&GapFoam::count(0)==0,"larger gap means thicker bubble layers");std::cout<<"PASS R019 gap-dependent foam and bounded translucent clusters\n";
 DuckMotion d;d.advance(30,.016f);check(d.initialized&&d.y==30&&d.angle==0,"initial placement");d.advance(90,.016f);check(d.y>30&&d.y<90&&d.angle>0,"visual lag and downward rock");for(int i=0;i<120;++i)d.advance(90,.016f);check(std::abs(d.y-90)<.001&&std::abs(d.angle)<.001,"settle without artificial movement");d.advance(10,.016f);check(d.angle<0&&d.y<90&&d.y>10,"upward rock");for(int i=0;i<120;++i)d.advance(10,.016f);check(std::abs(d.y-10)<.001,"settles");d.clear();d.advance(65,.016f);check(d.y==65&&d.angle==0,"stop/reopen reset");
 auto dir=std::filesystem::temp_directory_path()/ ("mb4-r014-brand-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));auto p=dir/"ducks.txt";check(DuckPreference::load(p),"default on");check(DuckPreference::save(false,p)&&!DuckPreference::load(p),"off persists");check(DuckPreference::save(true,p)&&DuckPreference::load(p),"on persists");std::filesystem::remove_all(dir);
 check(duckWidth>0&&duckHeight>0&&duckWidth<=512&&duckHeight<=512&&duckPNG[0]==137&&duckPNG[1]==80,"valid embedded PNG header");std::cout<<"PASS UI-only duck inertia / bounded rocking / reset / preference / embedded asset\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
