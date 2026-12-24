#pragma once
#include <array>
#include <string_view>
namespace tone
{
struct alignas(64) ToneBlock { float rgb[3][32]{}; };
using Kernel = void(*)(const ToneBlock&,Color*);
inline Color ToneOne(const ToneBlock& b, int i)
{
  return rgb8(ak::tonemap({b.rgb[0][i],b.rgb[1][i],b.rgb[2][i]},.732f));
}
inline void Scalar(const ToneBlock& b, Color* dst)
{
  for (int i=0;i<32;++i) dst[i]=ToneOne(b,i);
}
#if defined(__x86_64__) && defined(__GNUC__) && !defined(__clang__)
#define AK_TARGET "avx2"
#define AK_KERNEL Avx2
#define AK_ELEM float
#define AK_BYTES 32
#include "ToneKernel.inl"
#define AK_TARGET "avx512f"
#define AK_KERNEL Avx512
#define AK_ELEM float
#define AK_BYTES 64
#include "ToneKernel.inl"
#define AK_TARGET "avx512fp16,avx512f,avx512bw,avx512dq,avx512vl"
#define AK_KERNEL Fp16
#define AK_ELEM _Float16
#define AK_BYTES 64
#include "ToneKernel.inl"
#endif
inline Kernel Select(std::string_view name)
{
  if (name=="scalar") return Scalar;
#if defined(__x86_64__) && defined(__GNUC__) && !defined(__clang__)
  __builtin_cpu_init();
  if (name=="avx2" && __builtin_cpu_supports("avx2")) return Avx2;
  if (name=="avx512" && __builtin_cpu_supports("avx512f")) return Avx512;
  if (name=="fp16" && __builtin_cpu_supports("avx512fp16") &&
      __builtin_cpu_supports("avx512bw") && __builtin_cpu_supports("avx512dq") &&
      __builtin_cpu_supports("avx512vl")) return Fp16;
#endif
  throw std::runtime_error("unsupported AK_TONE mode or instruction set: "+std::string(name));
}
}  // namespace tone
