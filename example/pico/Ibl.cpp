#include <samples/ibl/Ibl.hpp>
#include "SampleDisplay.hpp"

namespace
{
using namespace usoralis;
namespace ibl = samples::ibl;

/// @brief 照明結果をPicoのRGB565へ変換する。
Rgb565 Shade(const ibl::SurfaceIn& in,
             const ibl::MaterialFor<ibl::CompactEnvironment>& material)
{
  return Rgb565{ibl::ShadeSphere(in, material)};
}
}  // namespace

/// @brief 16角の環境マップで6個の材質球を照明する。
int main()
{
  using namespace usoralis;
  using namespace usoralis::example;
  static ibl::CompactEnvironment environment;
  static ibl::SphereGeometry geometry;
  static LcdPixels pixels;
  static LcdDepth depth;
  static RenderStorage<4096, 16> scratch;
  auto context = scratch.Context();
  environment.Bake();
  geometry.Build();
  depth.fill(0xffffu);
  const auto Encode = [](Color value)
  {
    return Rgb565{value};
  };
  if (!ibl::RenderScene(environment, geometry, context, LcdView(pixels),
                        LcdDepthView(depth), Encode, MakePixelShader<Shade>()))
  {
    return 1;
  }
  ShowFrame(pixels);
}
