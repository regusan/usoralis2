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

}  // namespace

int main()
{
  namespace ibl = samples::ibl;
  using namespace usoralis;
  constexpr int Width = 640, Height = 360, Tile = 96;
  static std::array<Color, Width * Height> color;
  static std::array<uint16_t, Width * Height> depth;
  static std::array<Color, 6 * Tile * Tile> faces;
  static ibl::Environment environment;
  static ibl::SphereGeometry geometry;
  static RenderStorage<4096, 16> scratch;
  auto context = scratch.Context();
  environment.Bake();
  geometry.Build();
  depth.fill(0xffff);
  const auto Encode = [](Color value)
  {
    return value;
  };
  if (!ibl::RenderScene(environment, geometry, context,
                        BufferView{color, Width, Height, Width},
                        {depth, Width, Height, Width}, Encode,
                        MakePixelShader<ibl::SpherePixel>()) ||
      !Save("ibl.bmp", color, Width, Height) ||
      !ibl::VisualizeEnvironment(
          environment, BufferView{faces, 3 * Tile, 2 * Tile, 3 * Tile},
          Encode) ||
      !Save("ibl_cube_faces.bmp", faces, 3 * Tile, 2 * Tile))
  {
    std::fputs("描画またはBMP保存に失敗しました\n", stderr);
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
