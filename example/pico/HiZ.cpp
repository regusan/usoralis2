#include <samples/hiz/HiZ.hpp>

#include "SampleDisplay.hpp"

namespace
{
using namespace samples::hiz;
using namespace usoralis::example;
constexpr int Cell = 8;

/// @brief LCDへの最終結果だけをRGB565にする。
Rgb565 Pixel565(const Empty& in, const Uniform& state)
{
  const auto color = Pixel(in, state);
  return {color.red, color.green, color.blue};
}

/// @brief 元シーンの矩形をLCDの画素へ写す。
Box ScreenBox(Box b)
{
  return {b.x0 * LcdWidth / 256, b.y0 * LcdHeight / 192, b.x1 * LcdWidth / 256,
          b.y1 * LcdHeight / 192};
}
}  // namespace

/// @brief 8×8画素の最大深度を起点に保守的なクラスタ遮蔽判定を行う。
int main()
{
  static LcdPixels pixels;
  static LcdDepth depth;
  static RenderStorage<8192, 16> storage;
  static Pipeline pipeline;
  auto context = storage.Context();
  const Uniform state{};
  if (PreparePipeline(pipeline, MakeVertexShader<Vertex>()(state),
                      MakePixelShader<Pixel565>()(state)) !=
      DrawResult::Success)
  {
    return 1;
  }
  pixels.fill({22, 35, 58});
  depth.fill(0xffff);
  const auto target = LcdView(pixels);
  const auto z = LcdDepthView(depth);
  Submit<Pixel565>(
      {ScreenBox({22, 27, 119, 160}), -.40f, {52, 124, 145}, false}, context,
      pipeline, target, z);
  Submit<Pixel565>(
      {ScreenBox({141, 27, 234, 160}), -.37f, {52, 124, 145}, false}, context,
      pipeline, target, z);
  // 全解像度D16の複製は持たない。セル境界では棄却を見送る場合がある。
  const auto hierarchy = BuildHiZ(z, Cell);
  for (int y = 18; y < 192 - 10; y += 20)
  {
    for (int x = 15; x < 256 - 10; x += 20)
    {
      const bool front = ((x + y) / 20) % 5 == 0;
      const auto b = ScreenBox({x - 8, y - 8, x + 9, y + 9});
      const Cluster item{b, front ? -.65f : .30f,
                         front ? Rgb8{249, 192, 96} : Rgb8{219, 108, 128},
                         true};
      const Box cells{b.x0 / Cell, b.y0 / Cell, (b.x1 + Cell - 1) / Cell,
                      (b.y1 + Cell - 1) / Cell};
      const auto nearest =
          static_cast<uint16_t>(std::floor((item.z + 1) * 32767.5f - 2));
      if (!Occluded(hierarchy, cells, nearest,
                    static_cast<int>(hierarchy.size()) - 1, 0, 0))
      {
        Submit<Pixel565>(item, context, pipeline, target, z);
      }
    }
  }
  ShowFrame(pixels);
}
