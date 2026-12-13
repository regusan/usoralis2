#include "Benchmark.hpp"

namespace usoralis::example::bench
{

void RunDisplay(pico::Display& display, Framebuffer& target)
{
  constexpr size_t Pixels = Framebuffer::Width * Framebuffer::Height;
  for (size_t i = 0; i < Pixels; ++i)
  {
    target.pixels[i] = {static_cast<uint8_t>(i % Framebuffer::Width),
                        static_cast<uint8_t>(i / Framebuffer::Width), 128};
  }
  Measure("lcd_cpu", 0, "bytes", Pixels * 2,
          [&]
          {
            display.PresentSpi(target, false);
          },
          0, 0, 1, 60);
  Measure("lcd_dma_frame", 0, "bytes", Pixels * 2,
          [&]
          {
            display.PresentSpi(target, true);
          },
          0, 0, 1, 60);
  Measure("lcd_pio_dma", 0, "bytes", Pixels * 2,
          [&]
          {
            display.Present(target);
          },
          0, 0, 1, 60);
  Measure("rgb565_clear", 0, "pixels", Pixels,
          [&]
          {
            target.pixels.fill({12, 30, 56});
            asm volatile("" : : "r"(target.pixels.data()) : "memory");
          });
}

}  // namespace usoralis::example::bench
