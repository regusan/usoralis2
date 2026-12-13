#include "BmpWriter.hpp"
#include "Scene.hpp"

#include <iostream>
#include <vector>

using namespace usoralis;
using namespace usoralis::example;

/// @brief 実行入口。
int main()
{
  // 同じシェーダーを使える、異なる属性構成のMeshを2個用意
  const Vec2 positionsA[] = {{-0.85f, -0.8f}, {0.85f, -0.8f}, {0, 0.85f}};
  const Vec2 positionsB[] = {
      {-0.7f, -0.7f}, {0.7f, -0.7f}, {0.7f, 0.7f}, {-0.7f, 0.7f}};
  const Uv uvA[] = {{0, 0}, {1, 0}, {0.5f, 1}};
  const Uv uvB[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  const float unused[] = {1, 1, 1};
  const uint16_t indicesA[] = {0, 1, 2};
  const uint16_t indicesB[] = {0, 1, 2, 0, 2, 3};
  const Stream streamsA[] = {SoA("position", positionsA), SoA("unused", unused),
                             SoA("uv", uvA)};
  const Stream streamsB[] = {SoA("uv", uvB), SoA("position", positionsB)};
  const Mesh meshA{streamsA, indicesA, 3}, meshB{streamsB, indicesB, 4};
  const VertexUniform vsUniform{0, 2};
  const PixelUniform psUniform{1};

  // 実行時に同じ型のMesh/BoundShaderを切り替える
  const char* paths[] = {"mesh_a_uv.bmp", "mesh_a_lit.bmp", "mesh_b_lit.bmp"};
  for (int i = 0; i < 3; ++i)
  {
    const Mesh& mesh = i == 2 ? meshB : meshA;
    auto pixel = i == 0 ? PixelUv(psUniform) : PixelLit(psUniform);
    Framebuffer target;
    Draw(mesh, Vertex(vsUniform), pixel, target);
    std::cout << "Mesh " << (i == 2 ? 'B' : 'A') << " / Pixel "
              << (i == 0 ? "Uv" : "Lit") << '\n';
    // レンダラーのRGB888をBMPライターの形式に変換する。
    std::vector<Rgb8> pixels;
    pixels.reserve(target.pixels.size());
    for (const auto& color : target.pixels)
    {
      pixels.push_back({color.r, color.g, color.b});
    }
    const auto result =
        WriteBmp24(paths[i], pixels, Framebuffer::Width, Framebuffer::Height);
    if (!result)
    {
      std::cerr << BmpErrorMessage(result.error()) << '\n';
      return 1;
    }
    std::cout << "Saved: " << paths[i] << '\n';
  }
  return 0;
}
