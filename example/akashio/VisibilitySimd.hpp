#pragma once
// Explicit pixel-parallel visibility span kernels. The scalar double depth
// recurrence is deliberately retained: changing the summation order can
// change float32 depth ties and thus primitive IDs. Attribute operations
// exactly match ScreenTriangle::MakeInterpolator (no FMA).
#if defined(__x86_64__) && defined(__GNUC__) && !defined(__clang__)
#include <immintrin.h>
#endif
namespace vis_simd {
struct Plane {
  float ox,oy,b0,bx,by,c0,cx,cy,q0,qx,qy;
  uint32_t id;
};
inline Plane Prepare(const u::ScreenTriangle<PixIn>& tri) {
  const float ia=1.0f/u::detail::Edge(tri.screen[0],tri.screen[1],tri.screen[2]);
  auto b0=u::detail::MakeWeightPlane(tri.screen[1],tri.screen[2],ia);
  auto b1=u::detail::MakeWeightPlane(tri.screen[2],tri.screen[0],ia);
  auto p=u::detail::MakeAttributePlanes(tri.values,tri.invW,b0,b1);
  float qx=(tri.invW[0]-tri.invW[2])*b0.dx+(tri.invW[1]-tri.invW[2])*b1.dx;
  float qy=(tri.invW[0]-tri.invW[2])*b0.dy+(tri.invW[1]-tri.invW[2])*b1.dy;
  return {tri.screen[2].x,tri.screen[2].y,p.base.bary.x,p.dx.bary.x,p.dy.bary.x,
          p.base.bary.y,p.dx.bary.y,p.dy.bary.y,tri.invW[2],qx,qy,p.base.id};
}
struct Result {int consumed=0;size_t passed=0,blocks=0;};
using Kernel=Result(*)(const Plane&,int,int,int,int,double&,double,float*,VisPixel*);
inline Kernel current=nullptr;
inline int minSpan=8;
inline std::string_view mode="scalar";
#if defined(__x86_64__) && defined(__GNUC__) && !defined(__clang__)
__attribute__((target("avx512f"),noinline))
inline Result Avx512(const Plane& p,int x,int y,int count,int minimum,double& q,double dx,float* z,VisPixel* dst) {
  static_assert(sizeof(VisPixel)==12&&offsetof(VisPixel,c)==4&&offsetof(VisPixel,id)==8);
  const __m512 lane=_mm512_setr_ps(0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15);
  const __m512i ix=_mm512_setr_epi32(0,3,6,9,12,15,18,21,24,27,30,33,36,39,42,45);
  const __m512 py=_mm512_set1_ps(float(y)+.5f-p.oy);
  Result r;
  while(count-r.consumed>=minimum) {
    int n=std::min(16,count-r.consumed);
    __mmask16 active=__mmask16((1u<<n)-1);
    alignas(64) float qv[16];
    for(int k=0;k<n;k++){qv[k]=float(q);q+=dx;}
    __m512 depth=_mm512_maskz_load_ps(active,qv);
    __m512 prev=_mm512_maskz_loadu_ps(active,z+r.consumed);
    __m512 absDepth=_mm512_castsi512_ps(_mm512_and_si512(_mm512_castps_si512(depth),_mm512_set1_epi32(0x7fffffff)));
    __mmask16 pass=active&_mm512_cmp_ps_mask(depth,prev,_CMP_GT_OQ)&
        _mm512_cmp_ps_mask(absDepth,_mm512_set1_ps(std::numeric_limits<float>::max()),_CMP_LE_OQ);
    if(pass){
      __m512 px=_mm512_sub_ps(_mm512_add_ps(_mm512_add_ps(_mm512_set1_ps(float(x+r.consumed)),lane),_mm512_set1_ps(.5f)),_mm512_set1_ps(p.ox));
      auto plane=[&](float a,float u,float v) __attribute__((target("avx512f"))) {
        return _mm512_add_ps(_mm512_add_ps(_mm512_set1_ps(a),_mm512_mul_ps(_mm512_set1_ps(u),px)),_mm512_mul_ps(_mm512_set1_ps(v),py));
      };
      __m512 recip=_mm512_maskz_div_ps(pass,_mm512_set1_ps(1.f),plane(p.q0,p.qx,p.qy));
      __m512 b=_mm512_mul_ps(plane(p.b0,p.bx,p.by),recip),c=_mm512_mul_ps(plane(p.c0,p.cx,p.cy),recip);
      auto* d=dst+r.consumed;
      _mm512_mask_storeu_ps(z+r.consumed,pass,depth);
      _mm512_mask_i32scatter_ps(&d[0].b,pass,ix,b,4);
      _mm512_mask_i32scatter_ps(&d[0].c,pass,ix,c,4);
      _mm512_mask_i32scatter_epi32(&d[0].id,pass,ix,_mm512_set1_epi32(int(p.id)),4);
      r.passed+=std::popcount(unsigned(pass));
    }
    r.consumed+=n;r.blocks++;
  }
  return r;
}
__attribute__((target("avx2"),noinline))
inline Result Avx2(const Plane& p,int x,int y,int count,int minimum,double& q,double dx,float* z,VisPixel* dst) {
  const __m256 lane=_mm256_setr_ps(0,1,2,3,4,5,6,7);
  const __m256i ilane=_mm256_setr_epi32(0,1,2,3,4,5,6,7);
  const __m256 py=_mm256_set1_ps(float(y)+.5f-p.oy);
  Result r;
  while(count-r.consumed>=minimum) {
    int n=std::min(8,count-r.consumed);
    __m256i active=_mm256_cmpgt_epi32(_mm256_set1_epi32(n),ilane);
    alignas(32) float qv[8]={};
    for(int k=0;k<n;k++){qv[k]=float(q);q+=dx;}
    __m256 depth=_mm256_load_ps(qv),prev=_mm256_maskload_ps(z+r.consumed,active);
    __m256 absDepth=_mm256_castsi256_ps(_mm256_and_si256(_mm256_castps_si256(depth),_mm256_set1_epi32(0x7fffffff)));
    __m256 pass=_mm256_and_ps(_mm256_castsi256_ps(active),_mm256_and_ps(_mm256_cmp_ps(depth,prev,_CMP_GT_OQ),
        _mm256_cmp_ps(absDepth,_mm256_set1_ps(std::numeric_limits<float>::max()),_CMP_LE_OQ)));
    unsigned mask=unsigned(_mm256_movemask_ps(pass));
    if(mask){
      __m256 px=_mm256_sub_ps(_mm256_add_ps(_mm256_add_ps(_mm256_set1_ps(float(x+r.consumed)),lane),_mm256_set1_ps(.5f)),_mm256_set1_ps(p.ox));
      auto plane=[&](float a,float u,float v) __attribute__((target("avx2"))) {
        return _mm256_add_ps(_mm256_add_ps(_mm256_set1_ps(a),_mm256_mul_ps(_mm256_set1_ps(u),px)),_mm256_mul_ps(_mm256_set1_ps(v),py));
      };
      __m256 den=plane(p.q0,p.qx,p.qy);
      den=_mm256_blendv_ps(_mm256_set1_ps(1.f),den,pass);
      __m256 recip=_mm256_div_ps(_mm256_set1_ps(1.f),den);
      alignas(32) float b[8],c[8];
      _mm256_store_ps(b,_mm256_mul_ps(plane(p.b0,p.bx,p.by),recip));
      _mm256_store_ps(c,_mm256_mul_ps(plane(p.c0,p.cx,p.cy),recip));
      _mm256_maskstore_ps(z+r.consumed,_mm256_castps_si256(pass),depth);
      r.passed+=std::popcount(mask);
      for(;mask;mask&=mask-1){unsigned k=std::countr_zero(mask);dst[r.consumed+k]={b[k],c[k],p.id};}
    }
    r.consumed+=n;r.blocks++;
  }
  return r;
}
#endif
inline void Select(std::string_view name,int minimum) {
  current=nullptr;mode="scalar";minSpan=std::max(1,minimum);
  if(name=="scalar")return;
#if defined(__x86_64__) && defined(__GNUC__) && !defined(__clang__)
  __builtin_cpu_init();
  if(name=="avx512"&&__builtin_cpu_supports("avx512f")){current=Avx512;mode="avx512";minSpan=std::min(16,minSpan);return;}
  if(name=="avx2"&&__builtin_cpu_supports("avx2")){current=Avx2;mode="avx2";minSpan=std::min(8,minSpan);return;}
#endif
  throw std::runtime_error("unsupported visibility SIMD mode");
}
}
