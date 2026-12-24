// 実際の描画から取り出した線形HDRを使い、同じ入力・同じ出力書込みで比較する。
// コンパイル例は AVX_EXPERIMENT.md を参照。
#include "shader.hpp"
#include <chrono>
#include <cstring>
#include <ctime>
#include <iostream>
#include <stdexcept>
#include <vector>

struct Color { unsigned char r,g,b; };
static Color rgb8(ak::Vec3 rgb)
{
  auto c=[](float a){return static_cast<unsigned char>(std::clamp(a*255+.5f,0.f,255.f));};
  return {c(rgb.x),c(rgb.y),c(rgb.z)};
}
#include "ToneSimd.hpp"
double CpuSeconds()
{
  timespec ts{};
  if (clock_gettime(CLOCK_THREAD_CPUTIME_ID,&ts)) throw std::runtime_error("thread CPU clock");
  return ts.tv_sec+ts.tv_nsec*1e-9;
}
int main(int argc, char** argv)
{
  if(argc!=2){std::cerr<<"usage: ToneCompare native-linear-rgb-f32.bin\n";return 2;}
  std::ifstream in(argv[1],std::ios::binary|std::ios::ate);
  auto bytes=in.tellg();
  if(!in||bytes<=0||bytes%12){std::cerr<<"invalid RGB input\n";return 2;}
  static_assert(sizeof(ak::Vec3)==12);
  size_t n=size_t(bytes)/12;
  std::vector<ak::Vec3> hdr(n);in.seekg(0);
  if(!in.read(reinterpret_cast<char*>(hdr.data()),bytes))return 2;
  std::vector<tone::ToneBlock> blocks((n+31)/32);
  size_t oversize=0;
  for(size_t k=0;k<n;k++){
    auto v=hdr[k];
    if(!(std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)))
      throw std::runtime_error("non-finite HDR input");
    if(std::min({v.x,v.y,v.z})<0||std::max({v.x,v.y,v.z})>64)++oversize;
    blocks[k/32].rgb[0][k%32]=v.x;blocks[k/32].rgb[1][k%32]=v.y;blocks[k/32].rgb[2][k%32]=v.z;
  }
  std::cout<<"pixels="<<n<<" out_of_fp16_range="<<oversize<<"\n";
  const std::array<std::string,4> modes={"scalar","avx2","avx512","fp16"};
  struct Result{
    tone::Kernel kernel{}; std::vector<Color> out; std::vector<double> cpu;
  };
  std::array<Result,4> r{};
  for(int i=0;i<4;i++) {
    try{r[i].kernel=tone::Select(modes[i]);} catch(...) {continue;}
    r[i].out.resize(blocks.size()*32);
  }
  constexpr int rounds=9;
  for(int round=-1;round<rounds;++round){
    for(int j=0;j<4;++j){
      int i=(j+round+1)%4;
      auto& v=r[i];if(!v.kernel)continue;
      auto start=CpuSeconds();
      for(size_t k=0;k<blocks.size();++k)v.kernel(blocks[k],v.out.data()+32*k);
      if(round>=0)v.cpu.push_back(1000*(CpuSeconds()-start));
    }
  }
  for(int i=0;i<4;++i){
    auto& v=r[i];if(!v.kernel)continue;
    long long sum=0,mods=0;int hi=0;
    for(size_t j=0;j<n;j++){
      auto a=v.out[j],b=r[0].out[j];
      int dr=std::abs(int(a.r)-int(b.r)),dg=std::abs(int(a.g)-int(b.g)),db=std::abs(int(a.b)-int(b.b));
      sum+=dr+dg+db;hi=std::max({hi,dr,dg,db});mods+=(dr+dg+db)>0;
    }
    auto& a=v.cpu;std::sort(a.begin(),a.end());
    std::cout<<modes[i]<<" median_cpu_ms="<<a[a.size()/2]<<" min="<<a.front()<<" max="<<a.back()
             <<" mae_rgb8="<<double(sum)/(3*n)<<" max_error_rgb8="<<hi<<" changed_pixels="<<mods
             <<" of "<<n<<"\n";
  }
}
