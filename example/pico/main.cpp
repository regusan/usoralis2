#include "Benchmark.hpp"
#include "Board.hpp"

#include <hardware/clocks.h>

using namespace usoralis;
using namespace usoralis::example;

int main()
{
  stdio_init_all();
  // USB未接続でも単独で実行する。完了後は集計結果を再送する。
  const auto Deadline = time_us_64() + 5000000;
  while (!stdio_usb_connected() && time_us_64() < Deadline)
  {
    sleep_ms(20);
  }
  pico::Display display(BoardDisplayConfig());
  static Framebuffer target;
  bench::systemHz = clock_get_hz(clk_sys);
  bench::spiHz = spi_get_baudrate(BoardDisplayConfig().spi);
  bench::results.reserve(768);
  // 基礎性能測定中もLCDの動作を目視確認できるようにする。
  target.pixels.fill({12, 30, 56});
  display.Present(target);
  bench::RunCpuMemory();
  bench::RunDisplay(display, target);
  bench::RunGraphics(display, target);
  bench::PrintResults();
  auto nextReport = time_us_64() + 10000000;
  float angle = 0;
  while (true)
  {
    bench::RotateDemo(display, target, angle);
    angle += 5;
    if (angle >= 360)
    {
      angle -= 360;
    }
    if (stdio_usb_connected() && time_us_64() >= nextReport)
    {
      bench::PrintResults();
      nextReport = time_us_64() + 10000000;
    }
  }
}
