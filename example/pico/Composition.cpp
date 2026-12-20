#include <samples/composition/Composition.hpp>
#include "SampleDisplay.hpp"

/// @brief 投影デカールまたは奥から手前への半透明合成を表示する。
int main()
{
  using namespace usoralis;
  using namespace usoralis::example;
  using namespace samples::composition;
  static LcdPixels pixels;
  static LcdDepth depth;
  static RenderStorage<2048, 16> scratch;
  auto context = scratch.Context();
  pixels.fill({17, 24, 37});
  depth.fill(0xffffu);
  const auto Target = LcdView(pixels);
  const auto Depth = LcdDepthView(depth);
#if defined(SAMPLE_COMPOSITION_DECAL)
  if (!RenderDecalReceivers(context, Target, Depth) ||
      ProjectDecal(Target, Depth) <= 0)
  {
    return 1;
  }
#else
  if (!DrawPanel(context, Panel(-.10f, -.82f, .08f, .78f, -.61f, -.61f),
                 {220, 230, 246}, Target, Depth))
  {
    return 1;
  }
  constexpr int BandRows = 16;
  static std::array<uint8_t, LcdWidth * BandRows> coverage;
  const std::array Layers{
      Layer{Panel(-.90f, -.32f, .41f, .66f, .45f, .45f), {244, 88, 148}, .45f},
      Layer{Panel(-.73f, -.54f, .61f, .52f, .06f, .06f), {74, 207, 236}, .06f},
      Layer{
          Panel(-.50f, -.69f, .80f, .33f, -.30f, -.30f), {249, 190, 71}, -.30f},
  };
  if (!BlendLayersInBands(context, Layers, Target, Depth,
                          {coverage, LcdWidth, BandRows, LcdWidth}))
  {
    return 1;
  }
#endif
  ShowFrame(pixels);
}
