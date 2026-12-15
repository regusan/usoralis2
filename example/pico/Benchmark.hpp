#pragma once

#include <hardware/structs/xip.h>
#include <pico/stdlib.h>
#include <usoralis/Renderer.hpp>
#include <usoralis/pico/Display.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <memory>

namespace usoralis::example::bench
{

using DisplayTarget = BufferView<Rgb565>;

/// @brief 表示用の密なビューをLCD転送範囲として渡す。
inline auto DisplayPixels(DisplayTarget target)
{
  return target.pixels.first<pico::Display::PixelCount>();
}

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

// 全件をUSBへ出力し、再送用だけ固定容量に保持する。
inline std::array<Result, 768> results;
inline size_t resultCount = 0;
inline unsigned droppedResults = 0;
inline uint32_t systemHz;
inline uint32_t spiHz;
inline uint32_t flashHz;
inline uint32_t hardwareSpiHz;
inline uint32_t qmiTiming;
inline bool fullMode = false;
inline uint64_t benchmarkDeadline = 0;
inline unsigned skippedCases = 0;
// CPU計測と描画は排他的。LCD DMA停止後に使用するメンバーを切り替える。
constexpr unsigned SramWords = 16384;
struct GraphicsStorage
{
  std::array<Rgb565, pico::Display::PixelCount> secondaryTarget;
  std::array<uint16_t, pico::Display::PixelCount> depthBuffer;
};
struct CpuStorage
{
  std::array<uint32_t, SramWords> source, dest;
};
union BenchmarkStorage
{
  GraphicsStorage graphics;
  CpuStorage cpu;
};
inline BenchmarkStorage storage{.graphics = {}};

inline DisplayTarget SecondaryTarget()
{
  return {storage.graphics.secondaryTarget, pico::Display::Width,
          pico::Display::Height, pico::Display::Width};
}
inline DepthBufferView BenchmarkDepth()
{
  return {storage.graphics.depthBuffer, pico::Display::Width,
          pico::Display::Height, pico::Display::Width};
}
inline bool stopRequested = false;
bool PollBenchmarkCommands();

inline void PrintRow(const Result& r, const char* prefix)
{
  printf("%s%s,%d,%s,%d,%llu,%llu,%llu,%llu,%llu,%lu,%lu,%lu\n", prefix, r.name,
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

// workは1回の呼び出し当たりの演算数、バイト数、またはフレーム数。
template <class F>
void Measure(const char* name, int parameter, const char* unit, uint64_t work,
             F run, uint64_t pixels = 0, uint64_t vertices = 0,
             uint32_t frames = 0, uint32_t minFrames = 30,
             pico::Display* pipeline = nullptr, unsigned cycleFrames = 1)
{
  if (stopRequested || PollBenchmarkCommands() ||
      (!fullMode && benchmarkDeadline && time_us_64() >= benchmarkDeadline))
  {
    ++skippedCases;
    return;
  }
  printf("BENCH_CASE,%s,%d,%s\n", name, parameter, unit);
  stdio_flush();
  const uint64_t Warmup = fullMode ? 1000000 : 10000;
  const uint64_t Duration = fullMode ? 2000000 : (frames ? 100000 : 50000);
  const unsigned Repeats = fullMode || !frames ? 3 : 1;
  auto until = time_us_64() + Warmup;
  uint64_t warmed = 0;
  do
  {
    run();
    warmed += frames;
  } while (time_us_64() < until || (frames && warmed < 3));
  if (pipeline)
  {
    pipeline->Wait();
  }
  for (int repeat = 0; repeat < static_cast<int>(Repeats); ++repeat)
  {
    xip_ctrl_hw->ctr_hit = 0;
    xip_ctrl_hw->ctr_acc = 0;
    uint64_t iterations = 0;
    const auto Start = time_us_64();
    do
    {
      run();
      ++iterations;
    } while (time_us_64() - Start < Duration ||
             (frames && iterations * frames < minFrames) ||
             iterations % cycleFrames != 0);
    if (pipeline)
    {
      pipeline->Wait();
    }
    const auto Elapsed = time_us_64() - Start;
    const uint32_t Hits = xip_ctrl_hw->ctr_hit;
    const uint32_t Accesses = xip_ctrl_hw->ctr_acc;
    const Result Row{name, parameter, unit,     repeat, Elapsed, iterations,
                     work, pixels,    vertices, frames, Hits,    Accesses};
    if (resultCount < results.size())
    {
      results[resultCount++] = Row;
    }
    else
    {
      ++droppedResults;
    }
    PrintRow(Row, "BENCH_SAMPLE,");
    stdio_flush();
  }
}

inline void PrintResults()
{
  printf(
      "BENCH_INFO,sys_hz=%lu,spi_hz=%lu,flash_hz=%lu,hw_spi_hz=%lu,"
      "qmi_timing=0x%08lx,width=%d,height=%d,cores=1,format=RGB565,"
      "mode=%s,skipped=%u\n",
      static_cast<unsigned long>(systemHz), static_cast<unsigned long>(spiHz),
      static_cast<unsigned long>(flashHz),
      static_cast<unsigned long>(hardwareSpiHz),
      static_cast<unsigned long>(qmiTiming), pico::Display::Width,
      pico::Display::Height, fullMode ? "full" : "quick", skippedCases);
  printf("BENCH_BEGIN,1,%u\n", static_cast<unsigned>(resultCount));
  if (droppedResults)
  {
    printf("BENCH_DROPPED,%u\n", droppedResults);
  }
  puts(
      "name,parameter,unit,repeat,elapsed_us,iterations,work_per_iteration,"
      "pixels_per_iteration,vertices_per_iteration,frames_per_iteration,"
      "xip_hits,xip_accesses");
  for (size_t i = 0; i < resultCount; ++i)
  {
    PrintRow(results[i], "");
  }
  puts("BENCH_END");
  stdio_flush();
}

VertexCacheStats LastCacheStats();
void RunCpuMemory();
void RunDisplay(pico::Display& display, DisplayTarget target);
void RunGraphics(pico::Display& display, DisplayTarget target);
void DrawDemo(DisplayTarget target, float yaw, float pitch, float distance,
              float offsetX, int shader, int lod);

}  // namespace usoralis::example::bench
