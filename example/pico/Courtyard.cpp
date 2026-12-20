#include <samples/courtyard/Courtyard.hpp>
#include <samples/courtyard/Geometry.hpp>
#include "SampleDisplay.hpp"

/// @brief プラットフォームを描き、同じメッシュを真上から重ねる。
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
  const auto Camera = MakeCamera(LcdWidth, LcdHeight, Time);
  DrawSky(Target);
  depth.fill(0xffffu);
  shadowDepth.fill(0xffffu);
  (void)BuildCourt(geometry, Camera, Time, Detail::Adaptive);
  const auto World = geometry.Streams();
  const auto Scene = geometry.View(World);
  if (geometry.full ||
      !RenderCourt(context, Scene, Camera, Target, LcdDepthView(depth),
                   {dummy, ShadowSize, ShadowSize, ShadowSize},
                   {shadowDepth, ShadowSize, ShadowSize, ShadowSize},
                   {true, false}))
  {
    return 1;
  }
  if (!RenderMap(context, Scene, Inset, shadowDepth))
  {
    return 1;
  }
  ShowFrame(pixels);
}
