#include <samples/courtyard/Courtyard.hpp>
#include <samples/courtyard/Geometry.hpp>
#include "SampleDisplay.hpp"

/// @brief 中庭を2パスで描き、画面の右上に平面図を重ねる。
int main()
{
  using namespace usoralis;
  using namespace usoralis::example;
  using namespace samples::courtyard;
  constexpr int ShadowSize = 96;
  constexpr int InsetSide = 60;
  constexpr int InsetLeft = LcdWidth - InsetSide - 8;
  constexpr int InsetTop = 8;
  constexpr float Time = .42f;
  static Geometry geometry;
  static LcdPixels pixels;
  static LcdDepth depth;
  static std::array<Rgb565, ShadowSize * ShadowSize> dummy;
  static std::array<uint16_t, ShadowSize * ShadowSize> shadowDepth;
  static RenderStorage<8192, 16> scratch;
  auto context = scratch.Context();
  const auto Target = LcdView(pixels);
  const BufferView Inset{
      std::span{pixels}.subspan(InsetTop * LcdWidth + InsetLeft), InsetSide,
      InsetSide, LcdWidth};
  const auto Cart = CartPosition(Time);
  DrawSky(Target);
  depth.fill(0xffffu);
  shadowDepth.fill(0xffffu);
  BuildCourt(geometry, Cart, Time);
  const auto World = geometry.Streams();
  if (geometry.full ||
      !RenderCourt(context, geometry.View(World), Time, Target,
                   LcdDepthView(depth),
                   {dummy, ShadowSize, ShadowSize, ShadowSize},
                   {shadowDepth, ShadowSize, ShadowSize, ShadowSize}))
  {
    return 1;
  }
  BuildMap(geometry, Cart);
  const auto Map = geometry.Streams();
  if (geometry.full || !RenderMap(context, geometry.View(Map), Inset))
  {
    return 1;
  }
  ShowFrame(pixels);
}
