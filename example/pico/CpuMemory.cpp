#include "Benchmark.hpp"

#include <hardware/dma.h>
#include <hardware/regs/addressmap.h>
#include <hardware/structs/xip.h>

#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <type_traits>

namespace usoralis::example::bench
{
namespace
{

constexpr unsigned Batch = 1024;
volatile uint32_t integerSink;
volatile float floatSink;

template <class T>
inline void Keep(T& value)
{
  if constexpr (std::is_same_v<T, float>)
  {
    asm volatile("" : "+t"(value));
  }
  else
  {
    asm volatile("" : "+r"(value));
  }
}

// 命令数が既知のNOP列。ループ制御命令はMIPSの分子に含めない。
__attribute__((noinline)) void Nops()
{
  asm volatile(".rept 1024\n nop\n .endr" : : : "memory");
}

__attribute__((noinline)) void __not_in_flash_func(NopsRam)()
{
  asm volatile(".rept 1024\n nop\n .endr" : : : "memory");
}

template <class F>
void Integer(F op)
{
  uint32_t a = 123456789, b = 987654321, c = 87654321, d = 12345;
  for (unsigned i = 0; i < Batch; ++i)
  {
    a = op(a);
    b = op(b);
    c = op(c);
    d = op(d);
    Keep(a);
    Keep(b);
    Keep(c);
    Keep(d);
  }
  integerSink = a ^ b ^ c ^ d;
}

template <class F>
void Floating(F op, bool independent)
{
  float a = 1.25f, b = 1.5f, c = 1.75f, d = 2.0f;
  for (unsigned i = 0; i < Batch; ++i)
  {
    a = op(a);
    Keep(a);
    if (independent)
    {
      b = op(b);
      c = op(c);
      d = op(d);
      Keep(b);
      Keep(c);
      Keep(d);
    }
  }
  floatSink = a + b + c + d;
}

constexpr auto MakeFlashData()
{
  std::array<uint32_t, 65536> data{};
  uint32_t state = 1234567;
  for (auto& v : data)
  {
    state = state * 1664525u + 1013904223u;
    v = state;
  }
  return data;
}

alignas(32) const auto FlashData = MakeFlashData();

__attribute__((noinline)) uint32_t __not_in_flash_func(ReadWords)(
    const volatile uint32_t* data, unsigned count)
{
  uint32_t sum = 0;
  for (unsigned i = 0; i < count; ++i)
  {
    sum += data[i];
  }
  return sum;
}

__attribute__((noinline)) uint32_t __not_in_flash_func(ReadRandom)(
    const volatile uint32_t* data, unsigned count)
{
  uint32_t state = 1, sum = 0;
  for (unsigned i = 0; i < count; ++i)
  {
    state = state * 1664525u + 1013904223u;
    sum += data[(state >> 8) & (count - 1)];
  }
  return sum;
}

}  // namespace

void RunCpuMemory()
{
  Measure("nop_flash", 0, "instructions", Batch, Nops);
  Measure("nop_sram", 0, "instructions", Batch, NopsRam);
  Measure("int_add", 32, "ops", Batch * 4, []
          {
            Integer([](uint32_t x) { return x + 17u; });
          });
  Measure("int_mul", 32, "ops", Batch * 4, []
          {
            Integer([](uint32_t x) { return x * 1664525u; });
          });
  Measure("int_div", 32, "ops", Batch * 4, []
          {
            Integer([](uint32_t x)
                    {
                      uint32_t divisor = 3;
                      Keep(divisor);
                      return (x | 0x80000000u) / divisor;
                    });
          });
  Measure("int_xor", 32, "ops", Batch * 4, []
          {
            Integer([](uint32_t x) { return x ^ 0x12345678u; });
          });
  for (int independent : {0, 1})
  {
    const auto Count = Batch * (independent ? 4 : 1);
    Measure("fp_add", independent, "flops", Count, [=]
            {
              Floating([](float x) { return x + 0.00001f; }, independent);
            });
    Measure("fp_mul", independent, "flops", Count, [=]
            {
              Floating([](float x) { return x * 1.000001f; }, independent);
            });
    Measure("fp_fma", independent, "flops", Count * 2, [=]
            {
              Floating([](float x) { float a = 0.001f;
                                const float M = 0.9999f;
                                asm volatile("vfma.f32 %0, %1, %2"
                                             : "+t"(a) : "t"(x), "t"(M));
                                return a; },
                       independent);
            });
    Measure("fp_div", independent, "ops", Count, [=]
            {
              Floating([](float x)
                       {
                         float divisor = 1.000001f;
                         Keep(divisor);
                         return x / divisor;
                       }, independent);
            });
    Measure("fp_sqrt", independent, "ops", Count, [=]
            {
              Floating([](float x) { return std::sqrt(x); }, independent);
            });
    Measure("fp_sin", independent, "ops", Count, [=]
            {
              Floating([](float x) { return std::sin(x); }, independent);
            });
  }

  constexpr unsigned Words = 16384;
  auto source = std::make_unique<uint32_t[]>(Words);
  auto dest = std::make_unique<uint32_t[]>(Words);
  std::memcpy(source.get(), FlashData.data(), Words * 4);
  Measure("sram_read", Words * 4, "bytes", Words * 4, [&]
          {
            integerSink = ReadWords(source.get(), Words);
          });
  Measure("sram_random", Words * 4, "accesses", Words, [&]
          {
            integerSink = ReadRandom(source.get(), Words);
          });
  Measure("sram_write", Words * 4, "bytes", Words * 4, [&]
          {
            volatile uint32_t* ptr = dest.get();
            for (unsigned i = 0; i < Words; ++i)
            {
              ptr[i] = i;
            }
          });
  Measure("sram_memcpy", Words * 4, "bytes", Words * 4, [&]
          {
            std::memcpy(dest.get(), source.get(), Words * 4);
            asm volatile("" : : "r"(dest.get()) : "memory");
          });
  Measure("sram_memset", Words * 4, "bytes", Words * 4, [&]
          {
            std::memset(dest.get(), 0x55, Words * 4);
            asm volatile("" : : "r"(dest.get()) : "memory");
          });
  const int Channel = dma_claim_unused_channel(true);
  auto config = dma_channel_get_default_config(Channel);
  channel_config_set_transfer_data_size(&config, DMA_SIZE_32);
  channel_config_set_read_increment(&config, true);
  channel_config_set_write_increment(&config, true);
  auto copy = [&](const uint32_t* from)
  {
    dma_channel_configure(Channel, &config, dest.get(), from, Words, true);
    dma_channel_wait_for_finish_blocking(Channel);
  };
  Measure("sram_dma", Words * 4, "bytes", Words * 4,
          [&] { copy(source.get()); });
  Measure("flash_dma", Words * 4, "bytes", Words * 4,
          [&] { copy(FlashData.data()); });
  dma_channel_unclaim(Channel);

  const auto* uncached = reinterpret_cast<const volatile uint32_t*>(
      reinterpret_cast<uintptr_t>(FlashData.data()) - XIP_BASE +
      XIP_NOCACHE_NOALLOC_BASE);
  for (unsigned bytes = 1024; bytes <= sizeof(FlashData); bytes *= 2)
  {
    const auto Count = bytes / 4;
    Measure("flash_cached", bytes, "bytes", bytes, [&]
            {
              integerSink = ReadWords(FlashData.data(), Count);
            });
    Measure("flash_uncached", bytes, "bytes", bytes, [&]
            {
              integerSink = ReadWords(uncached, Count);
            });
    Measure("flash_random", bytes, "accesses", Count, [&]
            {
              integerSink = ReadRandom(FlashData.data(), Count);
            });
  }
}

}  // namespace usoralis::example::bench
