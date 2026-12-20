#include "../samples/ibl/Ibl.hpp"
#include "BmpWriter.hpp"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace
{
using namespace usoralis;

template <std::size_t N>
bool Save(const char* path, const std::array<Color, N>& pixels, int width,
          int height)
{
  std::vector<example::Rgb8> out;
  out.reserve(pixels.size());
  for (const auto& pixel : pixels)
  {
    out.push_back({pixel.r, pixel.g, pixel.b});
  }
  return example::WriteBmp24(path, out, width, height).has_value();
}

/// @brief 六主軸と斜め方向の拡散照度、および粗面でのピーク減衰を検査する。
bool CheckProbe()
{
  namespace ibl = samples::ibl;
  for (int face = 0; face < 6; ++face)
  {
    const auto d = ibl::FaceDirection(face, Vec2{0});
    if (glm::length(ibl::DiffuseLight(d) - ibl::AmbientCube[face]) > 1.e-5f)
    {
      return false;
    }
  }
  const auto diagonal = glm::normalize(Vec3{-1, 1, -1});
  const auto expected =
      (ibl::AmbientCube[1] + ibl::AmbientCube[2] + ibl::AmbientCube[5]) / 3.f;
  float sharpPeak = 0, roughPeak = 0;
  for (int face = 0; face < 6; ++face)
  {
    for (int y = 0; y < 32; ++y)
    {
      for (int x = 0; x < 32; ++x)
      {
        const auto uv = (Vec2{x, y} + .5f) / 16.f - 1.f;
        const auto d = ibl::FaceDirection(face, uv);
        sharpPeak = std::max(sharpPeak, ibl::Reflection(d, 0).g);
        roughPeak = std::max(roughPeak, ibl::Reflection(d, ibl::Levels - 1).g);
      }
    }
  }
  return glm::length(ibl::DiffuseLight(diagonal) - expected) < 1.e-5f &&
         sharpPeak > 2 * roughPeak;
}

/// @brief 背景が深度に触れず、6個すべての球の中心が描画されたことを確かめる。
bool CheckDepth(const usoralis::DepthBufferView& target)
{
  if (target.pixels.front() != 0xffffu || target.pixels.back() != 0xffffu)
  {
    return false;
  }
  for (const float y : {.52f, -.46f})
  {
    for (const float x : {-1.02f, 0.f, 1.02f})
    {
      const int px = static_cast<int>((target.width + x * target.height) * .5f);
      const int py = static_cast<int>((1 - y) * target.height * .5f);
      if (target.pixels[py * target.stride + px] == 0xffffu)
      {
        return false;
      }
    }
  }
  return true;
}

}  // namespace

int main()
{
  namespace ibl = samples::ibl;
  using namespace usoralis;
  constexpr int Width = 640, Height = 360, Tile = 96;
  static std::array<Color, Width * Height> color;
  static std::array<uint16_t, Width * Height> depth;
  static std::array<Color, 6 * Tile * Tile> faces;
  static ibl::SphereGeometry geometry;
  static RenderStorage<4096, 16> scratch;
  auto context = scratch.Context();
  if (!CheckProbe())
  {
    std::fputs("照度または鏡面キューブの検査に失敗しました\n", stderr);
    return EXIT_FAILURE;
  }
  geometry.Build();
  depth.fill(0xffff);
  const auto Encode = [](Color value)
  {
    return value;
  };
  if (!ibl::RenderScene(geometry, context,
                        BufferView{color, Width, Height, Width},
                        {depth, Width, Height, Width}, Encode,
                        MakePixelShader<ibl::SpherePixel>()) ||
      !CheckDepth({depth, Width, Height, Width}) ||
      !Save("ibl.bmp", color, Width, Height) ||
      !ibl::VisualizeEnvironment(
          BufferView{faces, 3 * Tile, 2 * Tile, 3 * Tile}, Encode) ||
      !Save("ibl_cube_faces.bmp", faces, 3 * Tile, 2 * Tile))
  {
    std::fputs("描画またはBMP保存に失敗しました\n", stderr);
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
