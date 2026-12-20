#include "Benchmark.hpp"

#include <algorithm>

namespace usoralis::example::bench
{

void RunDisplay(pico::Display& display, DisplayTarget target)
{
  constexpr size_t Pixels = pico::Display::Width * pico::Display::Height;
  for (size_t i = 0; i < Pixels; ++i)
  {
    target.pixels[i] = {static_cast<uint8_t>(i % pico::Display::Width),
                        static_cast<uint8_t>(i / pico::Display::Width), 128};
  }
  Measure(
      "lcd_cpu", 0, "bytes", Pixels * 2,
      [&]
      {
        display.PresentSpi(DisplayPixels(target), false);
      },
      0, 0, 1, 60);
  Measure(
      "lcd_dma_frame", 0, "bytes", Pixels * 2,
      [&]
      {
        display.PresentSpi(DisplayPixels(target), true);
      },
      0, 0, 1, 60);
  Measure(
      "lcd_pio_dma", 0, "bytes", Pixels * 2,
      [&]
      {
        display.Present(DisplayPixels(target));
      },
      0, 0, 1, 60);
  Measure("rgb565_clear", 0, "pixels", Pixels,
          [&]
          {
            std::ranges::fill(target.pixels, Rgb565{12, 30, 56});
            asm volatile("" : : "r"(target.pixels.data()) : "memory");
          });
}

}  // namespace usoralis::example::bench
