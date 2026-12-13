#pragma once

#include <hardware/structs/xip.h>
#include <pico/stdlib.h>
#include <usoralis/pico/Display.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace usoralis::example::bench
{

struct Result
{
  const char* name;
  int parameter;
  const char* unit;
  int repeat;
  uint64_t elapsedUs;
  uint64_t iterations;
  uint64_t work;
  uint64_t pixels;
  uint64_t vertices;
  uint32_t frames;
  uint32_t xipHits;
  uint32_t xipAccesses;
};

inline std::vector<Result> results;
inline uint32_t systemHz;
inline uint32_t spiHz;

// workは1回の呼び出し当たりの演算数、バイト数、またはフレーム数。
template <class F>
void Measure(const char* name, int parameter, const char* unit, uint64_t work,
             F run, uint64_t pixels = 0, uint64_t vertices = 0,
             uint32_t frames = 0)
{
  printf("BENCH_CASE,%s,%d\n", name, parameter);
  stdio_flush();
  auto until = time_us_64() + 1000000;
  do
  {
    run();
  } while (time_us_64() < until);
  for (int repeat = 0; repeat < 3; ++repeat)
  {
    xip_ctrl_hw->ctr_hit = 0;
    xip_ctrl_hw->ctr_acc = 0;
    uint64_t iterations = 0;
    const auto Start = time_us_64();
    do
    {
      run();
      ++iterations;
    } while (time_us_64() - Start < 2000000);
    const auto Elapsed = time_us_64() - Start;
    const uint32_t Hits = xip_ctrl_hw->ctr_hit;
    const uint32_t Accesses = xip_ctrl_hw->ctr_acc;
    results.push_back({name, parameter, unit, repeat, Elapsed, iterations, work,
                       pixels, vertices, frames, Hits, Accesses});
  }
}

inline void PrintResults()
{
  printf("BENCH_INFO,sys_hz=%lu,spi_hz=%lu,width=%d,height=%d,cores=1\n",
         static_cast<unsigned long>(systemHz),
         static_cast<unsigned long>(spiHz), Framebuffer::Width,
         Framebuffer::Height);
  printf("BENCH_BEGIN,1,%u\n", static_cast<unsigned>(results.size()));
  puts(
      "name,parameter,unit,repeat,elapsed_us,iterations,work_per_iteration,"
      "pixels_per_iteration,vertices_per_iteration,frames_per_iteration,"
      "xip_hits,xip_accesses");
  for (const auto& r : results)
  {
    printf("%s,%d,%s,%d,%llu,%llu,%llu,%llu,%llu,%lu,%lu,%lu\n", r.name,
           r.parameter, r.unit, r.repeat,
           static_cast<unsigned long long>(r.elapsedUs),
           static_cast<unsigned long long>(r.iterations),
           static_cast<unsigned long long>(r.work),
           static_cast<unsigned long long>(r.pixels),
           static_cast<unsigned long long>(r.vertices),
           static_cast<unsigned long>(r.frames),
           static_cast<unsigned long>(r.xipHits),
           static_cast<unsigned long>(r.xipAccesses));
  }
  puts("BENCH_END");
  stdio_flush();
}

void RunCpuMemory();
void RunDisplay(pico::Display& display, Framebuffer& target);
void RunGraphics(pico::Display& display, Framebuffer& target);
void RotateDemo(pico::Display& display, Framebuffer& target, float angle);

}  // namespace usoralis::example::bench
