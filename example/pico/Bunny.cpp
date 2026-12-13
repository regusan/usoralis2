#include "Board.hpp"
#include "Bunny.hpp"
#include "BunnyScene.hpp"

#include <pico/stdlib.h>

#include <cstdio>

using namespace usoralis;
using namespace usoralis::example;

int main()
{
  stdio_init_all();
  pico::Display display(BoardDisplayConfig());
  static Framebuffer target;
  float angle = 0.0f;
  while (true)
  {
    target.pixels.fill({24, 32, 44});
    const auto Start = time_us_64();
    uint64_t drawUs = 0;
    RenderBunnyScene(angle, bunny::lod3::Positions, bunny::lod3::Normals,
                     bunny::lod3::Indices,
                     [&](const Mesh& mesh, BoundVertexShader vs,
                         BoundPixelShader ps)
                     {
                       const auto DrawStart = time_us_64();
                       Draw(mesh, vs, ps, target);
                       drawUs = time_us_64() - DrawStart;
                     });
    const auto RenderEnd = time_us_64();
    display.Present(target);
    printf("prepare_us=%llu draw_us=%llu present_us=%llu\n",
           static_cast<unsigned long long>(RenderEnd - Start - drawUs),
           static_cast<unsigned long long>(drawUs),
           static_cast<unsigned long long>(time_us_64() - RenderEnd));
    angle += 5.0f;
    if (angle >= 360.0f)
    {
      angle -= 360.0f;
    }
  }
}
