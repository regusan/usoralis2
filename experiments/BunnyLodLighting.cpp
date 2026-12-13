#include "../example/bmp/assets/Bunny.hpp"
#include "../example/bmp/BmpWriter.hpp"
#include <usoralis/Renderer.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <numeric>
#include <vector>

using namespace usoralis;
using namespace usoralis::example;

struct Input { glm::vec3 position; glm::vec3 normal; };
struct Uniform { glm::mat4 mvp; glm::mat4 modelView; glm::mat3 normalMatrix; glm::vec3 light; };
struct PixelUniform { glm::vec3 light; };
struct NormalOut { Vec4 clipPosition; glm::vec3 normal; };
struct SurfaceOut { Vec4 clipPosition; glm::vec3 normal; glm::vec3 viewPosition; };
struct VertexLitOut { Vec4 clipPosition; float light; };
struct NormalIn { glm::vec3 normal; };
struct SurfaceIn { glm::vec3 normal; glm::vec3 viewPosition; };
struct LightIn { float light; };
struct EmptyIn {};

glm::vec3 Unit(glm::vec3 x) {
  const float d = glm::dot(x,x);
  return d > 0.f ? x * (1.f/std::sqrt(d)) : glm::vec3(0,0,1);
}
Vec4 Clip(glm::vec3 p, const Uniform& u) {
  const auto c = u.mvp * glm::vec4(p,1.f);
  return {c.x,c.y,c.z,c.w};
}
Color Encode(float l) {
  l=std::clamp(l,0.f,1.f);
  return {uint8_t(230.f*l),uint8_t(213.f*l),uint8_t(184.f*l)};
}
Color EncodeRgb(glm::vec3 rgb) {
  return {uint8_t(255.f*std::clamp(rgb.x,0.f,1.f)),
          uint8_t(255.f*std::clamp(rgb.y,0.f,1.f)),
          uint8_t(255.f*std::clamp(rgb.z,0.f,1.f))};
}
float Lambert(glm::vec3 n, glm::vec3 l) {
  return .18f + .82f * std::max(0.f,glm::dot(n,l));
}
float Phong(glm::vec3 n, glm::vec3 v, glm::vec3 l) {
  const float nl = std::max(0.f,glm::dot(n,l));
  const auto r = 2.f*nl*n-l;
  const float s = nl>0.f ? std::pow(std::max(0.f,glm::dot(r,v)),32.f) : 0.f;
  return .18f+.82f*nl+.45f*s;
}
glm::vec3 Pbr(glm::vec3 n, glm::vec3 v, glm::vec3 l) {
  constexpr float Pi=3.14159265358979323846f;
  constexpr float Roughness=.35f, Metallic=.2f;
  const glm::vec3 Base(.75f,.54f,.30f);
  const auto h=Unit(v+l);
  const float nl=std::max(0.f,glm::dot(n,l)), nv=std::max(0.f,glm::dot(n,v));
  const float nh=std::max(0.f,glm::dot(n,h)), vh=std::clamp(glm::dot(v,h),0.f,1.f);
  const float a=Roughness*Roughness, a2=a*a;
  const float d=nh*nh*(a2-1.f)+1.f;
  const float D=a2/(Pi*d*d);
  const float k=(Roughness+1.f)*(Roughness+1.f)/8.f;
  const float G=(nv/(nv*(1.f-k)+k))*(nl/(nl*(1.f-k)+k));
  const glm::vec3 f0=glm::vec3(.04f)*(1.f-Metallic)+Base*Metallic;
  const float t=1.f-vh, t2=t*t, t5=t2*t2*t;
  const glm::vec3 F=f0+(glm::vec3(1.f)-f0)*t5;
  const auto spec=F*(D*G/std::max(4.f*nv*nl,1.e-6f));
  const auto diffuse=(glm::vec3(1.f)-F)*(1.f-Metallic)*Base/Pi;
  return Base*.10f+(diffuse+spec)*(2.5f*nl);
}
NormalOut NormalVS(const Input& in,const Uniform& u) {
  return {Clip(in.position,u),u.normalMatrix*in.normal};
}
SurfaceOut SurfaceVS(const Input& in,const Uniform& u) {
  return {Clip(in.position,u),u.normalMatrix*in.normal,glm::vec3(u.modelView*glm::vec4(in.position,1.f))};
}
VertexLitOut VertexLambertVS(const Input& in,const Uniform& u) {
  return {Clip(in.position,u),Lambert(Unit(u.normalMatrix*in.normal),u.light)};
}
VertexLitOut VertexPhongVS(const Input& in,const Uniform& u) {
  return {Clip(in.position,u),Phong(Unit(u.normalMatrix*in.normal),Unit(-glm::vec3(u.modelView*glm::vec4(in.position,1.f))),u.light)};
}
Color VertexLitPS(const LightIn& in,const PixelUniform&) {return Encode(in.light);}
Color LambertPS(const NormalIn& in,const PixelUniform& u) {return Encode(Lambert(Unit(in.normal),u.light));}
Color PhongPS(const SurfaceIn& in,const PixelUniform& u) {return Encode(Phong(Unit(in.normal),Unit(-in.viewPosition),u.light));}
Color PbrPS(const SurfaceIn& in,const PixelUniform& u) {return EncodeRgb(Pbr(Unit(in.normal),Unit(-in.viewPosition),u.light));}
Color UnlitPS(const EmptyIn&,const PixelUniform&) {return {230,213,184};}

std::vector<uint16_t> SortTriangles(const glm::mat4& modelView, std::span<const glm::vec3> positions, std::span<const uint16_t> originalIndices)
{
  std::vector<float> depths(positions.size());
  for (size_t i = 0; i < depths.size(); ++i)
  {
    depths[i] = (modelView * glm::vec4(positions[i], 1.0f)).z;
  }

  std::vector<float> triangleDepths((originalIndices.size()/3));
  std::vector<size_t> order((originalIndices.size()/3));
  std::iota(order.begin(), order.end(), size_t{0});
  for (size_t i = 0; i < order.size(); ++i)
  {
    triangleDepths[i] = depths[originalIndices[i * 3]] +
                        depths[originalIndices[i * 3 + 1]] +
                        depths[originalIndices[i * 3 + 2]];
  }
  std::stable_sort(order.begin(), order.end(),
                   [&](size_t a, size_t b)
                   {
                     return triangleDepths[a] < triangleDepths[b];
                   });

  std::vector<uint16_t> indices;
  indices.reserve((originalIndices.size()/3) * 3);
  for (auto triangle : order)
  {
    for (size_t i = 0; i < 3; ++i)
    {
      indices.push_back(originalIndices[triangle * 3 + i]);
    }
  }
  return indices;
}


using Clock=std::chrono::steady_clock;
using Ns=std::chrono::nanoseconds;
long long vertexNs=0,rasterNs=0;
void (*vertexImpl)(const usoralis::detail::VertexJob&);
void (*rasterImpl)(const usoralis::detail::RasterJob&);
void TimedVertex(const usoralis::detail::VertexJob& j) {
  const auto t=Clock::now(); vertexImpl(j); vertexNs=std::chrono::duration_cast<Ns>(Clock::now()-t).count();
}
void TimedRaster(const usoralis::detail::RasterJob& j) {
  const auto t=Clock::now(); rasterImpl(j); rasterNs=std::chrono::duration_cast<Ns>(Clock::now()-t).count();
}
size_t fragments=0;
Color CountPS(const EmptyIn&,const PixelUniform&) { ++fragments; return {230,213,184}; }
struct Mode { const char* name; BoundVertexShader vs; BoundPixelShader ps; };
template<size_t N, size_t I>
int RunLod(const char* lod, const glm::vec3 (&positions)[N], const glm::vec3 (&normals)[N], const uint16_t (&originalIndices)[I]){
  const glm::vec3 center(-.0168404f,.1101542f,-.00153695f);
  const auto rotation=glm::rotate(glm::mat4(1.f),glm::radians(0.f),glm::vec3(0,1,0));
  const auto model=rotation*glm::scale(glm::mat4(1.f),glm::vec3(2.f/.155699f))*glm::translate(glm::mat4(1.f),-center);
  const auto view=glm::lookAt(glm::vec3(0,.18f,3.6f),glm::vec3(0),glm::vec3(0,1,0));
  const auto projection=glm::perspective(glm::radians(40.f),float(Framebuffer::Width)/float(Framebuffer::Height),.1f,10.f);
  const auto mv=view*model;
  const auto light=Unit(glm::vec3(-.45f,.75f,1.f));
  const Uniform u{projection*mv,mv,glm::mat3(view*rotation),light};
  const PixelUniform p{light};
  const auto indices=SortTriangles(mv,positions,originalIndices);
  const Stream streams[]={SoA("position",positions),SoA("normal",normals)};
  const Mesh mesh{streams,indices,N};
  constexpr auto normal=MakeVertexShader<NormalVS>();
  constexpr auto surface=MakeVertexShader<SurfaceVS>();
  constexpr auto vl=MakeVertexShader<VertexLambertVS>();
  constexpr auto vp=MakeVertexShader<VertexPhongVS>();
  constexpr auto unlit=MakePixelShader<UnlitPS>();
  constexpr auto count=MakePixelShader<CountPS>();
  constexpr auto vertexLit=MakePixelShader<VertexLitPS>();
  constexpr auto lambert=MakePixelShader<LambertPS>();
  constexpr auto phong=MakePixelShader<PhongPS>();
  constexpr auto pbr=MakePixelShader<PbrPS>();
  const std::array modes{
    Mode{"unlit",normal(u),unlit(p)},
    Mode{"vertex_lambert",vl(u),vertexLit(p)},
    Mode{"pixel_lambert",normal(u),lambert(p)},
    Mode{"vertex_phong",vp(u),vertexLit(p)},
    Mode{"pixel_phong",surface(u),phong(p)},
    Mode{"pixel_pbr",surface(u),pbr(p)}
  };
  Framebuffer fb;
  fragments=0;
  Draw(mesh,normal(u),count(p),fb);
  std::cout<<"LOD "<<lod<<" "<<N<<" "<<I/3<<" "<<fragments<<"\n";
  constexpr int Repeats=51;
  std::array<std::vector<long long>,6> total,vertex,raster;
  for(int rep=-3;rep<Repeats;++rep){
    for(size_t j=0;j<modes.size();++j){
      const size_t i=(j+size_t(rep+3))%modes.size();
      auto mode=modes[i];
      vertexImpl=mode.vs.shader.execute; rasterImpl=mode.ps.shader.execute;
      mode.vs.shader.execute=TimedVertex; mode.ps.shader.execute=TimedRaster;
      fb.pixels.fill({24,32,44});
      const auto t=Clock::now(); Draw(mesh,mode.vs,mode.ps,fb);
      const auto elapsed=std::chrono::duration_cast<Ns>(Clock::now()-t).count();
      if(rep>=0){total[i].push_back(elapsed);vertex[i].push_back(vertexNs);raster[i].push_back(rasterNs);}
    }
  }
  auto median=[](auto v){std::sort(v.begin(),v.end());return v[v.size()/2];};
  for(size_t i=0;i<modes.size();++i){
    fb.pixels.fill({24,32,44});
    Draw(mesh,modes[i].vs,modes[i].ps,fb);
    std::vector<Rgb8> pixels;
    size_t covered=0;uint64_t hash=14695981039346656037ull;
    for(auto c:fb.pixels){
      covered+=c.r!=24||c.g!=32||c.b!=44;
      pixels.push_back({c.r,c.g,c.b});
      for(auto x:{c.r,c.g,c.b}){hash^=x;hash*=1099511628211ull;}
    }
    std::string path=std::string(lod)+"_"+modes[i].name+".bmp";
    if(!WriteBmp24(path.c_str(),pixels,Framebuffer::Width,Framebuffer::Height)||covered<1000) return 1;
    std::cout<<"RESULT "<<lod<<" "<<modes[i].name<<" "<<median(total[i])<<" "<<median(vertex[i])<<" "<<median(raster[i])<<" "<<*std::min_element(total[i].begin(),total[i].end())<<" "<<*std::max_element(total[i].begin(),total[i].end())<<" "<<covered<<" "<<hash<<"\n";
    for(auto x:total[i]) std::cout<<"SAMPLE "<<lod<<" "<<modes[i].name<<" "<<x<<"\n";
  }
  return 0;
}

int main(){
  if(RunLod("lod0",bunny::Positions,bunny::Normals,bunny::Indices)) return 1;
  if(RunLod("lod1",bunny::lod1::Positions,bunny::lod1::Normals,bunny::lod1::Indices)) return 1;
  if(RunLod("lod2",bunny::lod2::Positions,bunny::lod2::Normals,bunny::lod2::Indices)) return 1;
  if(RunLod("lod3",bunny::lod3::Positions,bunny::lod3::Normals,bunny::lod3::Indices)) return 1;
  if(RunLod("lod4",bunny::lod4::Positions,bunny::lod4::Normals,bunny::lod4::Indices)) return 1;
  if(RunLod("lod5",bunny::lod5::Positions,bunny::lod5::Normals,bunny::lod5::Indices)) return 1;
  return 0;
}
