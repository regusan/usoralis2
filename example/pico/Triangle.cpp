#include <samples/triangle/Triangle.hpp>
#include "Board.hpp"

#include <pico/stdlib.h>
#include <array>

namespace
{
namespace tri = samples::triangle;
/// @brief LCD向けのPSだけが16ビット形式へ変換する。
usoralis::Rgb565 Shade565(const tri::Empty& in, const tri::Tone& tone)
{
  return usoralis::Rgb565(tri::Shade(in, tone));
}
}  // namespace

/// @brief 定格クロックで三角形を直接RGB565に描いてLCDに表示する。
int main()
{
  using namespace usoralis;
  using pico::Display;
  static std::array<Rgb565, Display::PixelCount> pixels;
  static RenderStorage<8192, 16> storage;
  auto ctx = storage.Context();
  const BufferView Target{pixels, Display::Width, Display::Height,
                          Display::Width};
  const auto Ps = MakePixelShader<Shade565>()(tri::Material());
  static tri::Scene scene;
  if (scene.Prepare(tri::Geometry(), Ps) != DrawResult::Success)
  {
    return 1;
  }
  pixels.fill(Rgb565(tri::Background()));
  if (scene.RenderFrame(ctx, Target, Ps) != DrawResult::Success)
  {
    return 1;
  }
  Display display(example::BoardDisplayConfig());
  display.Present(pixels);  // 同期転送。静止画なので再描画も再転送もしない。
  for (;;)
  {
    sleep_ms(1000);
  }
}
