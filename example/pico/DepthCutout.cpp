#include <samples/depth_cutout/DepthCutout.hpp>

#include "SampleDisplay.hpp"

namespace
{
using namespace samples::depth_cutout;

/// @brief discardの意味を保ち、可視カードを書き込む面を最終出力と共用する。
std::optional<Rgb565> Mark565(const FragmentInput& in, const Uniform& params)
{
  if (const auto color = Mark(in, params))
  {
    return Rgb565{color->red, color->green, color->blue};
  }
  return std::nullopt;
}

/// @brief PSの有効な色だけを表示形式に変換する。
std::optional<Rgb565> Shade565(const FragmentInput& in, const Uniform& params)
{
  if (const auto color = ShadeVisible(in, params))
  {
    return Rgb565{color->red, color->green, color->blue};
  }
  return std::nullopt;
}
}  // namespace

/// @brief 一枚の色面とD16で切り抜き付きの深度プリパスを表示する。
int main()
{
  using namespace usoralis::example;
  static LcdPixels pixels;
  static LcdDepth depth;
  static RenderStorage<8192, 16> storage;
  pixels.fill({Background.red, Background.green, Background.blue});
  depth.fill(FarDepth);
  auto context = storage.Context();
  std::size_t shaded = 0;
  if (!Prepass<Mark565>(context, LcdView(pixels), LcdDepthView(depth)) ||
      !ColorPass<Shade565>(context, LcdView(pixels), LcdDepthView(depth),
                           shaded))
  {
    return 1;
  }
  ShowFrame(pixels);
}
