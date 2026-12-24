#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <usoralis/Renderer.hpp>
namespace u=usoralis;
struct PixIn {u::Vec2 bary;USORALIS_INTERPOLATION(u::Flat) uint32_t id;};
struct VisPixel{float b,c;uint32_t id;};
#include "VisibilitySimd.hpp"
int main(){
  std::mt19937 rng(77);
  std::uniform_real_distribution<float> uf(0,1),sf(-1,1);
  size_t tested=0;
  for(auto mode:{"avx2","avx512"}) {
    try {vis_simd::Select(mode,1);}catch(const std::runtime_error&){std::cout<<"SKIP "<<mode<<"\n";continue;}
    for(int t=0;t<20000;t++){
      int count=1+int(rng()%129),x=rng()%2048,y=rng()%2048,min=1+int(rng()%16);
      vis_simd::Select(mode,min);min=vis_simd::minSpan;
      vis_simd::Plane p{float(x)+sf(rng),float(y)+sf(rng),
        sf(rng),sf(rng)*.01f,sf(rng)*.01f,sf(rng),sf(rng)*.01f,sf(rng)*.01f,
        1.f+uf(rng),uf(rng)*.0001f,uf(rng)*.0001f,uint32_t(rng())};
      std::array<float,145> a{},b{};std::array<VisPixel,145> va{},vb{};
      double q0=uf(rng)+.01,dx=sf(rng)*.00001,q=q0;
      for(size_t i=0;i<a.size();i++){a[i]=uf(rng)+.01f;if(i%7==0)a[i]=float(q);if(i%19==0)a[i]=std::numeric_limits<float>::quiet_NaN();q+=dx;va[i]={sf(rng),sf(rng),uint32_t(rng())};}
      b=a;vb=va;
      auto shade=[&](int j,double z,std::array<float,145>& d,std::array<VisPixel,145>& v){
        float depth=float(z);if(!(depth>d[j]&&std::isfinite(depth)))return false;
        float px=float(x+j)+.5f-p.ox,py=float(y)+.5f-p.oy;
        float r=1.f/((p.q0+p.qx*px)+p.qy*py);
        d[j]=depth;v[j]={((p.b0+p.bx*px)+p.by*py)*r,((p.c0+p.cx*px)+p.cy*py)*r,p.id};return true;
      };
      size_t pass=0;double qa=q0,qb=q0;
      for(int j=0;j<count;j++){pass+=shade(j,qa,a,va);qa+=dx;}
      auto got=vis_simd::current(p,x,y,count,min,qb,dx,b.data(),vb.data());
      for(int j=got.consumed;j<count;j++){got.passed+=shade(j,qb,b,vb);qb+=dx;}
      if(std::memcmp(a.data(),b.data(),sizeof a)||std::memcmp(va.data(),vb.data(),sizeof va)||std::memcmp(&qa,&qb,8)||pass!=got.passed){
        std::cerr<<"FAIL "<<mode<<" case "<<t<<" count "<<count<<" min "<<min<<"\n";return 1;}
      tested++;
    }
  }
  std::cout<<"bit-exact random spans: "<<tested<<"\n";return tested?0:1;
}
