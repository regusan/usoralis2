#include "Board.hpp"
#include "Scene.hpp"

#include <pico/stdlib.h>

#include <cstdio>

using namespace usoralis;
using namespace usoralis::example;

int main()
{
  stdio_init_all();
  pico::Display display(BoardDisplayConfig());
  static Framebuffer target;
  const Vec2 Positions[] = {{-0.85f, -0.8f}, {0.85f, -0.8f}, {0, 0.85f}};
  const Uv Uvs[] = {{0, 0}, {1, 0}, {0.5f, 1}};
  const uint16_t Indices[] = {0, 1, 2};
  const Stream Streams[] = {SoA("position", Positions), SoA("uv", Uvs)};
  const Mesh Triangle{Streams, Indices, 3};
  const VertexUniform VsUniform{0, 2};
  const PixelUniform PsUniform{1};
  while (true)
  {
    target.pixels.fill({0, 0, 0});
    const auto Start = time_us_64();
    Draw(Triangle, Vertex(VsUniform), PixelUv(PsUniform), target);
    const auto RenderEnd = time_us_64();
    display.Present(target);
    printf("draw_us=%llu present_us=%llu\n",
           static_cast<unsigned long long>(RenderEnd - Start),
           static_cast<unsigned long long>(time_us_64() - RenderEnd));
    sleep_ms(1000);
  }
}
