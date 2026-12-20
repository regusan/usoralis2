#include <samples/layout/Layout.hpp>
#include "SampleDisplay.hpp"

/// @brief ミニマップ、シャドウマップ、またはポータルをLCDに表示する。
int main()
{
  using namespace usoralis;
  using namespace usoralis::example;
  namespace layout = samples::layout;
  static LcdPixels pixels;
  static RenderStorage<8192, 16> scratch;
  auto context = scratch.Context();
  const auto Target = LcdView(pixels);

#if defined(SAMPLE_LAYOUT_MINIMAP)
  pixels.fill({18, 30, 47});
  constexpr int Side = 76, Left = LcdWidth - Side - 8, Top = 8;
  const BufferView Inset{std::span{pixels}.subspan(Top * LcdWidth + Left), Side,
                         Side, LcdWidth};
  if (!layout::Minimap(context, Target, Inset, {8, 8, 138, LcdHeight - 16},
                       {3, 3, Side - 6, Side - 6}))
#else
  static LcdDepth depth;
  depth.fill(0xffffu);
  const auto Depth = LcdDepthView(depth);
#if defined(SAMPLE_LAYOUT_SHADOW)
  constexpr int Side = 64;
  static std::array<Rgb565, Side * Side> dummy;
  static std::array<uint16_t, Side * Side> lightDepth;
  pixels.fill({18, 30, 47});
  lightDepth.fill(0xffffu);
  if (!layout::CastShadow(context, Target, Depth,
                          BufferView{dummy, Side, Side, Side},
                          {lightDepth, Side, Side, Side}))
#else
  static LcdPixels remote;
  pixels.fill({54, 42, 52});
  remote.fill({49, 113, 139});
  if (!layout::Portal(context, Target, LcdView(remote), Depth))
#endif
#endif
  {
    return 1;
  }
  ShowFrame(pixels);
}
