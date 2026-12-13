#include "Benchmark.hpp"

#include <memory>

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
  auto packed = std::make_unique<uint8_t[]>(Pixels * 2);
  std::span bytes(packed.get(), Pixels * 2);
  Measure("rgb_pack", 0, "pixels", Pixels,
          [&]
          {
            pico::Display::Pack(target.pixels, bytes);
          });
  Measure("lcd_cpu", 0, "bytes", Pixels * 2,
          [&]
          {
            display.PresentPacked(bytes, false);
          });
  Measure("lcd_dma_frame", 0, "bytes", Pixels * 2,
          [&]
          {
            display.PresentPacked(bytes, true);
          });
  Measure("lcd_pack_dma_line", 0, "frames", 1,
          [&]
          {
            display.Present(target);
          });
}

}  // namespace usoralis::example::bench
