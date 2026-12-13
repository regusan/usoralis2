#pragma once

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
};

inline std::vector<Result> results;

// workは1回の呼び出し当たりの演算数、バイト数、またはフレーム数。
template <class F>
void Measure(const char* name, int parameter, const char* unit, uint64_t work,
             F run)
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
    uint64_t iterations = 0;
    const auto Start = time_us_64();
    do
    {
      run();
      ++iterations;
    } while (time_us_64() - Start < 2000000);
    const auto Elapsed = time_us_64() - Start;
    results.push_back({name, parameter, unit, repeat, Elapsed, iterations, work});
  }
}

inline void PrintResults()
{
  puts("BENCH_BEGIN,1");
  puts("name,parameter,unit,repeat,elapsed_us,iterations,work_per_iteration");
  for (const auto& r : results)
  {
    printf("%s,%d,%s,%d,%llu,%llu,%llu\n", r.name, r.parameter, r.unit,
           r.repeat, static_cast<unsigned long long>(r.elapsedUs),
           static_cast<unsigned long long>(r.iterations),
           static_cast<unsigned long long>(r.work));
  }
  puts("BENCH_END");
  stdio_flush();
}

void RunCpuMemory();
void RunDisplay(pico::Display& display, Framebuffer& target);
void RunGraphics(pico::Display& display, Framebuffer& target);
void RotateDemo(pico::Display& display, Framebuffer& target, float angle);

}  // namespace usoralis::example::bench
