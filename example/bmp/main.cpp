#include "../samples/mesh/MeshScene.hpp"
#include "BmpWriter.hpp"

#include <iostream>
#include <vector>

using namespace usoralis;
using namespace usoralis::example;

/// @brief 実行入口。
int main()
{
  using namespace samples::mesh;
  const PixelUniform PsUniform{1};

  static RenderStorage<8192, 16> storage;
  auto context = storage.Context();

  constexpr int Width = 320, Height = 240;
  // 実行時に同じ型のMesh/BoundShaderを切り替える
  const char* paths[] = {"mesh_a_uv.bmp", "mesh_a_lit.bmp", "mesh_b_lit.bmp"};
  for (int i = 0; i < 3; ++i)
  {
    const auto Mesh = Geometry(i == 2);
    auto pixel = i == 0 ? PixelUv(PsUniform) : PixelLit(PsUniform);
    std::array<Color, Width * Height> targetPixels{};
    const BufferView Target{targetPixels, Width, Height, Width};
    if (RenderFrame(context, Mesh, pixel, Target) != DrawResult::Success)
    {
      std::cerr << "Draw failed\n";
      return 1;
    }
    std::cout << "Mesh " << (i == 2 ? 'B' : 'A') << " / Pixel "
              << (i == 0 ? "Uv" : "Lit") << '\n';
    // レンダラーのRGB888をBMPライターの形式に変換する。
    std::vector<Rgb8> pixels;
    pixels.reserve(Target.pixels.size());
    for (const auto& color : Target.pixels)
    {
      pixels.push_back({color.r, color.g, color.b});
    }
    const auto Result = WriteBmp24(paths[i], pixels, Width, Height);
    if (!Result)
    {
      std::cerr << BmpErrorMessage(Result.error()) << '\n';
      return 1;
    }
    std::cout << "Saved: " << paths[i] << '\n';
  }
  return 0;
}
