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
  const Mesh MeshA{StreamsA, IndicesA, std::size(PositionsA)};
  const Mesh MeshB{StreamsB, IndicesB, std::size(PositionsB)};
  const VertexUniform VsUniform{0, 2};
  const PixelUniform PsUniform{1};

  static RenderStorage<8192, 16> storage;
  auto context = storage.Context();

  constexpr int Width = 320, Height = 240;
  const auto Vs = Vertex(VsUniform);
  const auto UvStage = PixelUv(PsUniform);
  const auto LitStage = PixelLit(PsUniform);
  const auto CustomStage = MakeTriangleRasterizer<RasterUv<Color>>()(PsUniform);
  Pipeline uvPipe, litPipe, customPipe;
  if (PreparePipeline(uvPipe, Vs, UvStage) != DrawResult::Success ||
      PreparePipeline(litPipe, Vs, LitStage) != DrawResult::Success ||
      PreparePipeline(customPipe, Vs, CustomStage) != DrawResult::Success)
  {
    std::cerr << "PreparePipeline failed\n";
    return 1;
  }
  struct Pass
  {
    const char* path;
    const Mesh& mesh;
    const Pipeline& pipeline;
    BoundPixelShader<Color> stage;
  };
  const Pass Passes[] = {
      {"mesh_a_uv.bmp", MeshA, uvPipe, UvStage},
      {"mesh_a_lit.bmp", MeshA, litPipe, LitStage},
      {"mesh_b_lit.bmp", MeshB, litPipe, LitStage},
      {"mesh_a_uv_raster.bmp", MeshA, customPipe, CustomStage},
  };
  for (const auto& pass : Passes)
  {
    std::array<Color, Width * Height> targetPixels{};
    const BufferView Target{targetPixels, Width, Height, Width};
    MeshBinding binding;
    if (BindMesh(binding, pass.pipeline, pass.mesh) != DrawResult::Success ||
        Draw(context, pass.pipeline, binding, Vs, pass.stage, Target) !=
            DrawResult::Success)
    {
      std::cerr << "Draw failed: " << pass.path << '\n';
      return 1;
    }
    // レンダラーのRGB888をBMPライターの形式に変換する。
    std::vector<Rgb8> pixels;
    pixels.reserve(Target.pixels.size());
    for (const auto& color : Target.pixels)
    {
      pixels.push_back({color.r, color.g, color.b});
    }
    const auto Result = WriteBmp24(pass.path, pixels, Width, Height);
    if (!Result)
    {
      std::cerr << BmpErrorMessage(Result.error()) << '\n';
      return 1;
    }
    std::cout << "Saved: " << pass.path << '\n';
  }
  return 0;
}
