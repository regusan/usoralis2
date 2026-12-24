#pragma once
#if defined(__x86_64__) && defined(__GNUC__) && !defined(__clang__)
#include <immintrin.h>
#endif
namespace projection
{
struct alignas(64) ClipBlock { float c[3][4][16]; };
using Kernel=void(*)(const d::Tri*,const Lens&,ClipBlock&);
#if defined(__x86_64__) && defined(__GNUC__) && !defined(__clang__)
#define AK_TARGET "avx2"
#define AK_PROJECT Avx2
#define AK_LANES 8
#define AK_INDEX __m256i
#define AK_GATHER(p,i) _mm256_i32gather_ps(p,i,4)
#define AK_SET _mm256_set1_ps
#define AK_STORE _mm256_store_ps
#include "ProjectionKernel.inl"
#define AK_TARGET "avx512f"
#define AK_PROJECT Avx512
#define AK_LANES 16
#define AK_INDEX __m512i
#define AK_GATHER(p,i) _mm512_i32gather_ps(i,p,4)
#define AK_SET _mm512_set1_ps
#define AK_STORE _mm512_store_ps
#include "ProjectionKernel.inl"
#endif
inline Kernel Select(std::string_view mode)
{
  if(mode=="scalar")return nullptr;
#if defined(__x86_64__) && defined(__GNUC__) && !defined(__clang__)
  __builtin_cpu_init();
  if(mode=="avx2" && __builtin_cpu_supports("avx2"))return Avx2;
  if((mode=="avx512"||mode=="fp16") && __builtin_cpu_supports("avx512f"))return Avx512;
#endif
  throw std::runtime_error("unsupported projection mode");
}
}
