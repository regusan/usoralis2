#include "Bunny.hpp"
#include <samples/bunny/BunnyScene.hpp>
#include "SampleDisplay.hpp"

namespace
{
using namespace usoralis;
using namespace samples::bunny;

/// @brief 共通の照明計算を行い、RGB565へ直接出力する。
Rgb565 Shade565(const BunnyPixelIn& in, const BunnyPixelUniform& u)
{
  return Rgb565{BunnyPixelMain(in, u)};
}
}  // namespace

/// @brief 低ポリゴンのBunnyを既存の三方向から描く。
int main()
{
  using namespace usoralis::example;
  namespace lod = bunny::lod3;
  static LcdPixels pixels;
  static LcdDepth depth;
  static RenderStorage<8192, 16> storage;
  static DrawState state;
  auto context = storage.Context();
  const auto Target = LcdView(pixels);
  const auto Depth = LcdDepthView(depth);
  pico::Display display(BoardDisplayConfig());
  constexpr std::array Angles{0.0f, 55.0f, 135.0f};
  for (;;)
  {
    for (const auto Angle : Angles)
    {
      pixels.fill({24, 32, 44});
      depth.fill(0xffffu);
      auto result = DrawResult::InvalidMesh;
      RenderBunnyScene(Angle, lod::Positions, lod::Normals, lod::Indices,
                       static_cast<float>(LcdWidth) / LcdHeight,
                       [&](const Mesh& mesh, const BunnyVertexUniform& vertex,
                           const BunnyPixelUniform& pixel)
                       {
                         result = state.RenderFrame(
                             context, mesh, 0,
                             MakeVertexShader<BunnyVertexMain>()(vertex),
                             MakePixelShader<Shade565>()(pixel), Target, Depth);
                       });
      if (result != DrawResult::Success)
      {
        return 1;
      }
      display.Present(pixels);
      sleep_ms(1400);
    }
  }
}
