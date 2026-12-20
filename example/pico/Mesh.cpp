#include <samples/mesh/MeshScene.hpp>
#include "SampleDisplay.hpp"

namespace
{
using namespace usoralis;
using namespace samples::mesh;

/// @brief サンプル共通のUV描画結果を色バッファの形式にする。
Rgb565 Uv565(const UvIn& in, const PixelUniform& u)
{
  return Rgb565{UvMain(in, u)};
}

/// @brief サンプル共通のライティング結果を色バッファの形式にする。
Rgb565 Lit565(const LitIn& in, const PixelUniform& u)
{
  return Rgb565{LitMain(in, u)};
}
}  // namespace

/// @brief 頂点属性の異なるMeshと二つのPSを切り替える。
int main()
{
  using namespace usoralis::example;
  static LcdPixels pixels;
  static RenderStorage<8192, 16> storage;
  auto context = storage.Context();
  const auto Target = LcdView(pixels);
  constexpr PixelUniform Uniform{1};
  pico::Display display(BoardDisplayConfig());
  for (;;)
  {
    for (int mode = 0; mode < 3; ++mode)
    {
      pixels.fill({});
      const auto Ps = mode == 0 ? MakePixelShader<Uv565>()(Uniform)
                                : MakePixelShader<Lit565>()(Uniform);
      if (RenderFrame(context, Geometry(mode == 2), Ps, Target) !=
          DrawResult::Success)
      {
        return 1;
      }
      display.Present(pixels);
      sleep_ms(1400);
    }
  }
}
