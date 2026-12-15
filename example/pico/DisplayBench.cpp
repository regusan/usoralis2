#include "Benchmark.hpp"

#include <algorithm>

namespace usoralis::example::bench
{

void RunDisplay(pico::Display& display, FramebufferView target)
{
  constexpr size_t Pixels = FramebufferView::Width * FramebufferView::Height;
  for (size_t i = 0; i < Pixels; ++i)
  {
    target.pixels[i] = {static_cast<uint8_t>(i % FramebufferView::Width),
                        static_cast<uint8_t>(i / FramebufferView::Width), 128};
  }
  Measure(
      "lcd_cpu", 0, "bytes", Pixels * 2,
      [&]
      {
        display.PresentSpi(target.pixels, false);
      },
      0, 0, 1, 60);
  Measure(
      "lcd_dma_frame", 0, "bytes", Pixels * 2,
      [&]
      {
        display.PresentSpi(target.pixels, true);
      },
      0, 0, 1, 60);
  Measure(
      "lcd_pio_dma", 0, "bytes", Pixels * 2,
      [&]
      {
        display.Present(target.pixels);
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
