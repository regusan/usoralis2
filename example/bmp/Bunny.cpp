#include "Bunny.hpp"
#include "BunnyScene.hpp"
#include "BmpWriter.hpp"

#include <chrono>
#include <iostream>
#include <vector>

namespace usoralis::example
{

/// @brief 全解像度のBunnyを描画し、BMPを出力する。
bool RenderBunny(float angle, const char* path)
{
  Framebuffer target;
  target.pixels.fill({24, 32, 44});
  std::chrono::steady_clock::duration elapsed{};
  RenderBunnyScene(angle, bunny::Positions, bunny::Normals, bunny::Indices,
                   [&](const Mesh& mesh, BoundVertexShader vs,
                       BoundPixelShader ps)
                   {
                     const auto Start = std::chrono::steady_clock::now();
                     Draw(mesh, vs, ps, target);
                     elapsed = std::chrono::steady_clock::now() - Start;
                   });
  std::vector<Rgb8> pixels;
  pixels.reserve(target.pixels.size());
  size_t covered = 0;
  for (const auto& color : target.pixels)
  {
    if (color.r != 24 || color.g != 32 || color.b != 44)
    {
      ++covered;
    }
    pixels.push_back({color.r, color.g, color.b});
  }
  if (covered < 1000)
  {
    std::cerr << "Bunny coverage too small: " << covered << '\n';
    return false;
  }
  const auto Result =
      WriteBmp24(path, pixels, Framebuffer::Width, Framebuffer::Height);
  if (!Result)
  {
    std::cerr << BmpErrorMessage(Result.error()) << '\n';
    return false;
  }

  std::cout
      << "Bunny: vertices=" << bunny::VertexCount
      << " triangles=" << bunny::TriangleCount << " covered=" << covered
      << " draw_us="
      << std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count()
      << " " << path << '\n';
  return true;
}

}  // namespace usoralis::example

int main()
{
  using usoralis::example::RenderBunny;
  return RenderBunny(0.0f, "bunny_front.bmp") &&
                 RenderBunny(55.0f, "bunny_side.bmp") &&
                 RenderBunny(135.0f, "bunny_back.bmp")
             ? 0
             : 1;
}
