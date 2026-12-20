#include <samples/vertex/Vertex.hpp>
#include "SampleDisplay.hpp"

/// @brief 頂点処理の各例をRGB565の単一カラー面に描く。
int main()
{
  using namespace usoralis;
  using namespace usoralis::example;
  namespace vertex = samples::vertex;
  constexpr Rgb565 Background{18, 25, 38};
  static LcdPixels pixels;
  static RenderStorage<8192, 16> scratch;
  auto context = scratch.Context();
  const auto Target = LcdView(pixels);
  pico::Display display(BoardDisplayConfig());

#if defined(SAMPLE_VERTEX_ARM)
  static vertex::ArmScene<Rgb565> scene;
  if (!scene.Prepare())
  {
    return 1;
  }
  constexpr int Steps = 11;
  for (;;)
  {
    for (int frame = 0; frame < 2 * Steps; ++frame)
    {
      const int Step = frame <= Steps ? frame : 2 * Steps - frame;
      pixels.fill(Background);
      if (!scene.RenderFrame(context, Target, static_cast<float>(Step) / Steps))
      {
        return 1;
      }
      display.Present(pixels);
      sleep_ms(45);
    }
  }
#elif defined(SAMPLE_VERTEX_TEXTURE)
  const auto& Texture = vertex::LandingPad();
  constexpr int Side = 28;
  constexpr Viewport Fine{LcdWidth / 3 - Side / 2, LcdHeight / 2 - Side / 2,
                          Side, Side};
  constexpr Viewport Auto{LcdWidth * 2 / 3 - Side / 2, Fine.y, Side, Side};
  for (;;)
  {
    for (int frame = 0; frame < 3; ++frame)
    {
      pixels.fill(Background);
      const bool ok = frame == 2 ? vertex::RenderTextureSwatch(
                                       context, Target, Texture, Fine, false) &&
                                       vertex::RenderTextureSwatch(
                                           context, Target, Texture, Auto, true)
                                 : vertex::RenderTexture(context, Target,
                                                         Texture, frame == 0);
      if (!ok)
      {
        return 1;
      }
      display.Present(pixels);
      sleep_ms(frame == 2 ? 2300 : 1500);
    }
  }
#else
  bool first = true;
  for (;;)
  {
    pixels.fill(Background);
    if (!vertex::RenderPacked(context, Target, first))
    {
      return 1;
    }
    display.Present(pixels);
    sleep_ms(first ? 1100 : 1900);
    first = !first;
  }
#endif
}
