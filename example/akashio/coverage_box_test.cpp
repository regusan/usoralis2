#include <array>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <iostream>
namespace u {struct Vec2{float x,y;};struct RasterBounds{int x0,x1,y0,y1;};}
#include "coverage64.hpp"
int main(){
 std::mt19937 rng(47);std::uniform_real_distribution<float> z(-1,1), unit(0,1);
 size_t culled=0,total=0;
 for(auto [w,h]:std::array<std::pair<int,int>,2>{{{240,240},{1200,769}}}){
  for(int t=0;t<200000;t++){
   float cx=unit(rng)*(w+4)-2,cy=unit(rng)*(h+4)-2;
   if(t%7==0){cx=std::floor(cx)+.5f;cy=std::floor(cy)+.5f;}
   float scale=t%4==0?.0625f:t%4==1?.8f:t%4==2?8.f:100.f;
   std::array<u::Vec2,3> p;
   for(auto& v:p)v={cx+scale*z(rng),cy+scale*z(rng)};
   u::RasterBounds screen{0,w,0,h};
   auto box=fullcov::conservativePixelBounds(p,screen);
   constexpr int workers=9;
   for(int row=0;row<workers;row++){
    u::RasterBounds b{0,w,h*row/workers,h*(row+1)/workers},cut=b;
    cut.y0=std::max(b.y0,box.y0);cut.y1=std::min(b.y1,box.y1);
    std::vector<std::array<int,3>> a,c;
    fullcov::spans(p,b,[&](int y,int l,int r){a.push_back({y,l,r});});
    if(box.x0<box.x1&&cut.y0<cut.y1)fullcov::spans(p,cut,[&](int y,int l,int r){c.push_back({y,l,r});});
    else culled++;
    if(a!=c){std::cerr<<"FAIL "<<w<<" "<<t<<" "<<row<<"\n";return 1;}
    total++;
   }
  }
 }
 std::cout<<"passed "<<total<<" triangle/stripe cases, "<<culled<<" safely empty\n";
}
