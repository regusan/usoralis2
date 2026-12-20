#include "Bunny.hpp"
#include "BmpWriter.hpp"
#include "BunnyScene.hpp"

#include <chrono>
#include <iostream>
#include <vector>

namespace usoralis::example
{

/// @brief 全解像度のBunnyを描画し、BMPを出力する。
bool RenderBunny(float angle, const char* path)
{
  constexpr int Width = 320, Height = 240;
  std::array<Color, Width * Height> targetPixels;
  std::array<uint16_t, Width * Height> depthValues;
  const BufferView Target{targetPixels, Width, Height, Width};
  const DepthBufferView Depth{depthValues, Width, Height, Width};
  depthValues.fill(0xffffu);
  targetPixels.fill({24, 32, 44});
  static RenderStorage<8192, 16> storage;
  auto context = storage.Context();
  DrawResult result = DrawResult::InvalidMesh;
  std::chrono::steady_clock::duration elapsed{};
  RenderBunnyScene(
      angle, bunny::Positions, bunny::Normals, bunny::Indices,
      static_cast<float>(Target.width) / static_cast<float>(Target.height),
      [&](const Mesh& mesh, const BunnyVertexUniform& vu,
          const BunnyPixelUniform& pu)
      {
        constexpr auto Vertex = MakeVertexShader<BunnyVertexMain>();
        constexpr auto Pixel = MakePixelShader<BunnyPixelMain>();
        const auto Vs = Vertex(vu);
        const auto Ps = Pixel(pu);
        const auto Start = std::chrono::steady_clock::now();
        Pipeline pipeline;
        MeshBinding binding;
        result = PreparePipeline(pipeline, Vs, Ps);
        if (result == DrawResult::Success)
        {
          result = BindMesh(binding, pipeline, mesh);
        }
        if (result == DrawResult::Success)
        {
          result = Draw(context, pipeline, binding, Vs, Ps, Target, &Depth);
        }
        elapsed = std::chrono::steady_clock::now() - Start;
      });
  if (result != DrawResult::Success)
  {
    std::cerr << "Bunny draw failed\n";
    return false;
  }
  std::vector<Rgb8> pixels;
  pixels.reserve(Target.pixels.size());
  size_t covered = 0;
  for (const auto& color : Target.pixels)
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
  const auto BmpResult = WriteBmp24(path, pixels, Width, Height);
  if (!BmpResult)
  {
    std::cerr << BmpErrorMessage(BmpResult.error()) << '\n';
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
