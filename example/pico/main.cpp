#include "Benchmark.hpp"
#include "Board.hpp"

#include <hardware/clocks.h>
#include <hardware/structs/qmi.h>
#include <hardware/vreg.h>
#include <hardware/watchdog.h>

#include <cmath>
#include <cstring>

using namespace usoralis;
using namespace usoralis::example;

namespace
{

// Flashの分周を先に変更してからCPUクロックを上げる。
void __not_in_flash_func(SetFlashDivider)(uint32_t divider)
{
  qmi_hw->m[0].timing = (qmi_hw->m[0].timing & ~0xffu) | divider;
  qmi_hw->m[1].timing = (qmi_hw->m[1].timing & ~0xffu) | divider;
  (void)*reinterpret_cast<volatile uint32_t*>(XIP_BASE);
}

void InitButtons()
{
  for (auto pin : {LookUp, LookDown, LookLeft, LookRight, MoveUp, MoveDown,
                   MoveLeft, MoveRight, Start, Select})
  {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);
  }
  sleep_ms(10);
}

void ApplyClock()
{
#if defined(USORALIS_EXTREME_CLOCK)
  // SELECTを押して起動すると定格に戻せる。
  if (gpio_get(Select))
  {
    vreg_disable_voltage_limit();
    vreg_set_voltage(VREG_VOLTAGE_1_50);
    sleep_ms(10);
    SetFlashDivider(4);
    if (!set_sys_clock_hz(460000000, false))
    {
      set_sys_clock_hz(150000000, true);
      vreg_set_voltage(VREG_VOLTAGE_1_10);
    }
  }
#endif
  bench::systemHz = clock_get_hz(clk_sys);
  bench::qmiTiming = qmi_hw->m[0].timing;
  const auto Divider = bench::qmiTiming & 0xffu;
  bench::flashHz = bench::systemHz / (Divider ? Divider : 256);
}

char command[80];
size_t commandSize = 0;

bool ReadCommand()
{
  for (int ch = getchar_timeout_us(0); ch >= 0; ch = getchar_timeout_us(0))
  {
    if (ch == '\r' || ch == '\n')
    {
      if (commandSize)
      {
        command[commandSize] = 0;
        commandSize = 0;
        return true;
      }
    }
    else if (commandSize < sizeof(command) - 1)
    {
      command[commandSize++] = static_cast<char>(ch);
    }
    else
    {
      commandSize = 0;
    }
  }
  return false;
}

void Reset()
{
  watchdog_reboot(0, 0, 0);
  while (true)
  {
    tight_loop_contents();
  }
}

void RunBench(pico::Display& display, bench::DisplayTarget target,
              const char* mode)
{
  display.Wait();
  bench::fullMode = std::strcmp(mode, "FULL") == 0;
  bench::stopRequested = false;
  bench::skippedCases = 0;
  bench::resultCount = 0;
  bench::droppedResults = 0;
  bench::benchmarkDeadline = time_us_64() + 50000000;
  if (std::strcmp(mode, "LCD") == 0)
  {
    bench::RunDisplay(display, target);
  }
  else if (std::strcmp(mode, "GPU") == 0)
  {
    bench::RunGraphics(display, target);
  }
  else if (std::strcmp(mode, "CPU") == 0)
  {
    bench::RunCpuMemory();
  }
  else
  {
    bench::RunCpuMemory();
    bench::RunDisplay(display, target);
    bench::RunGraphics(display, target);
  }
  display.Wait();
  bench::PrintResults();
}

}  // namespace

bool usoralis::example::bench::PollBenchmarkCommands()
{
  while (ReadCommand())
  {
    if (std::strcmp(command, "RESET") == 0)
    {
      Reset();
    }
    if (std::strcmp(command, "STOP") == 0)
    {
      stopRequested = true;
    }
  }
  return stopRequested;
}

int main()
{
  InitButtons();
  ApplyClock();
  stdio_init_all();
  const auto Deadline = time_us_64() + 2000000;
  while (!stdio_usb_connected() && time_us_64() < Deadline)
  {
    sleep_ms(20);
  }
  pico::Display display(BoardDisplayConfig());
  static std::array<Rgb565, pico::Display::PixelCount> pixels;
  const bench::DisplayTarget target{pixels, pico::Display::Width,
                                    pico::Display::Height,
                                    pico::Display::Width};
  bench::spiHz = display.BaudRate();
  bench::hardwareSpiHz = display.SpiBaudRate();
  pixels.fill({12, 30, 56});
  display.Present(bench::DisplayPixels(target));
  RunBench(display, target, "QUICK");

  float yaw = 0, pitch = 0, distance = 3.6f, offsetX = 0;
  int shader = 2, lod = 3;
  bool rotate = false, swap = false;
  bool oldStart = false, oldSelect = false;
  auto lastFrame = time_us_64();
  auto reportAt = lastFrame + 1000000;
  auto replayAt = lastFrame + 10000000;
  unsigned frameCount = 0;
  while (true)
  {
    const auto Now = time_us_64();
    const float Dt = std::min(0.1f, (Now - lastFrame) * 0.000001f);
    lastFrame = Now;
    const bool StartDown = !gpio_get(Start);
    const bool SelectDown = !gpio_get(Select);
    if (StartDown && !oldStart)
    {
      shader = (shader + 1) % 7;
    }
    if (SelectDown && !oldSelect)
    {
      lod = lod == 5 ? 0 : lod + 1;
    }
    oldStart = StartDown;
    oldSelect = SelectDown;
    yaw += 90.0f * Dt * ((!gpio_get(LookLeft)) - (!gpio_get(LookRight)));
    pitch += 90.0f * Dt * ((!gpio_get(LookUp)) - (!gpio_get(LookDown)));
    distance += 2.0f * Dt * ((!gpio_get(MoveDown)) - (!gpio_get(MoveUp)));
    offsetX += Dt * ((!gpio_get(MoveRight)) - (!gpio_get(MoveLeft)));
    if (rotate)
    {
      yaw += 30.0f * Dt;
    }
    while (ReadCommand())
    {
      int value;
      float a, b;
      if (std::strcmp(command, "RESET") == 0)
      {
        Reset();
      }
      else if (std::strncmp(command, "BENCH ", 6) == 0)
      {
        char mode[16]{};
        std::strncpy(mode, command + 6, sizeof(mode) - 1);
        RunBench(display, target, mode);
        frameCount = 0;
        reportAt = time_us_64() + 1000000;
      }
      else if (std::strcmp(command, "RESULT") == 0)
      {
        bench::PrintResults();
      }
      else if (std::strcmp(command, "INFO") == 0)
      {
        printf("CLOCK,sys=%lu,flash=%lu,pio_spi=%lu,hw_spi=%lu\n",
               static_cast<unsigned long>(bench::systemHz),
               static_cast<unsigned long>(bench::flashHz),
               static_cast<unsigned long>(bench::spiHz),
               static_cast<unsigned long>(bench::hardwareSpiHz));
      }
      else if (std::sscanf(command, "MATERIAL %d", &value) == 1)
      {
        shader = std::clamp(value, 0, 6);
      }
      else if (std::sscanf(command, "LOD %d", &value) == 1)
      {
        lod = std::clamp(value, 0, 5);
      }
      else if (std::sscanf(command, "VIEW %f %f", &a, &b) == 2)
      {
        yaw = a;
        pitch = b;
      }
      else if (std::sscanf(command, "ZOOM %f", &a) == 1)
      {
        distance = a;
      }
      else if (std::strcmp(command, "ROTATE") == 0)
      {
        rotate = !rotate;
      }
    }
    yaw = std::fmod(yaw, 360.0f);
    pitch = std::clamp(pitch, -80.0f, 80.0f);
    distance = std::clamp(distance, 2.8f, 8.0f);
    offsetX = std::clamp(offsetX, -0.8f, 0.8f);
    auto buffer = swap ? bench::SecondaryTarget() : target;
    bench::DrawDemo(buffer, yaw, pitch, distance, offsetX, shader, lod);
    display.Submit(bench::DisplayPixels(buffer));
    swap = !swap;
    ++frameCount;
    if (time_us_64() >= reportAt)
    {
      display.Wait();
      const auto End = time_us_64();
      printf("DEMO_STATS,frames=%u,fps=%.2f,material=%d,lod=%d\n", frameCount,
             frameCount * 1000000.0 / (End - reportAt + 1000000), shader, lod);
      const auto Stats = bench::LastCacheStats();
      printf("DEMO_CACHE,hits=%u,misses=%u\n",
             static_cast<unsigned>(Stats.hits),
             static_cast<unsigned>(Stats.misses));
      reportAt = End + 1000000;
      frameCount = 0;
    }
    if (stdio_usb_connected() && time_us_64() >= replayAt)
    {
      bench::PrintResults();
      replayAt = time_us_64() + 10000000;
    }
  }
}
