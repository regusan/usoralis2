#include <samples/ibl/Ibl.hpp>
#include "SampleDisplay.hpp"

namespace
{
using namespace usoralis;
namespace ibl = samples::ibl;

/// @brief 照明結果をPicoのRGB565へ変換する。
Rgb565 Shade(const ibl::SurfaceIn& in, const ibl::Material& material)
{
  return Rgb565{ibl::SpherePixel(in, material)};
}
}  // namespace

/// @brief 事前計算済みのスタジオ照明で6個の材質球を照明する。
int main()
{
  using namespace usoralis;
  using namespace usoralis::example;
  static ibl::SphereGeometry geometry;
  static LcdPixels pixels;
  static LcdDepth depth;
  static RenderStorage<4096, 16> scratch;
  auto context = scratch.Context();
  geometry.Build();
  depth.fill(0xffffu);
  const auto Encode = [](Color value)
  {
    return Rgb565{value};
  };
  if (!ibl::RenderScene(geometry, context, LcdView(pixels), LcdDepthView(depth),
                        Encode, MakePixelShader<Shade>()))
  {
    return 1;
  }
  ShowFrame(pixels);
}
