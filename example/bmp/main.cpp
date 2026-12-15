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
  const Vec2 PositionsA[] = {{-0.85f, -0.8f}, {0.85f, -0.8f}, {0, 0.85f}};
  const Vec2 PositionsB[] = {
      {-0.7f, -0.7f}, {0.7f, -0.7f}, {0.7f, 0.7f}, {-0.7f, 0.7f}};
  const Uv UvA[] = {{0, 0}, {1, 0}, {0.5f, 1}};
  const Uv UvB[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  const float Unused[] = {1, 1, 1};
  const uint16_t IndicesA[] = {0, 1, 2};
  const uint16_t IndicesB[] = {0, 1, 2, 0, 2, 3};
  const Stream StreamsA[] = {SoA("position", PositionsA), SoA("unused", Unused),
                             SoA("uv", UvA)};
  const Stream StreamsB[] = {SoA("uv", UvB), SoA("position", PositionsB)};
  const Mesh MeshA{StreamsA, IndicesA, 3}, MeshB{StreamsB, IndicesB, 4};
  const VertexUniform VsUniform{0, 2};
  const PixelUniform PsUniform{1};

  static RenderStorage<8192, 16> storage;
  auto context = storage.Context();

  // 実行時に同じ型のMesh/BoundShaderを切り替える
  const char* paths[] = {"mesh_a_uv.bmp", "mesh_a_lit.bmp", "mesh_b_lit.bmp"};
  for (int i = 0; i < 3; ++i)
  {
    const Mesh& mesh = i == 2 ? MeshB : MeshA;
    auto pixel = i == 0 ? PixelUv(PsUniform) : PixelLit(PsUniform);
    std::array<FramebufferView::Pixel, FramebufferView::PixelCount>
        targetPixels{};
    const FramebufferView Target{targetPixels};
    Pipeline pipeline;
    MeshBinding binding;
    const auto Vs = Vertex(VsUniform);
    if (PreparePipeline(pipeline, Vs, pixel) != DrawResult::Success ||
        BindMesh(binding, pipeline, mesh) != DrawResult::Success ||
        Draw(context, pipeline, binding, Vs, pixel, Target) !=
            DrawResult::Success)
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
    const auto Result = WriteBmp24(paths[i], pixels, FramebufferView::Width,
                                   FramebufferView::Height);
    if (!Result)
    {
      std::cerr << BmpErrorMessage(Result.error()) << '\n';
      return 1;
    }
    std::cout << "Saved: " << paths[i] << '\n';
  }
  return 0;
}
