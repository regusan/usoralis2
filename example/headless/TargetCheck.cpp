#include <samples/triangle/Triangle.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>

namespace
{
namespace tri = samples::triangle;
using namespace usoralis;

/// @brief 比較用の16ビット書き込み。RGB888の中間面は介さない。
Rgb565 Shade565(const tri::Empty& in, const tri::Tone& tone)
{
  return Rgb565(tri::Shade(in, tone));
}

/// @brief 同じジオメトリでRGB888とRGB565の全画素・行パディングを照合する。
template <int Width, int Height, int Stride>
bool Check()
{
  static std::array<Color, Stride * Height> rgb;
  static std::array<Rgb565, Stride * Height> packed;
  static RenderStorage<8192, 16> storage;
  auto ctx = storage.Context();
  constexpr Color Background{18, 25, 38};
  constexpr Color Padding{0, 255, 0};
  const tri::Tone Orange{{253, 155, 69}};
  const auto Ps = MakePixelShader<tri::Shade>()(Orange);
  const auto Ps565 = MakePixelShader<Shade565>()(Orange);
  const BufferView A{rgb, Width, Height, Stride};
  const BufferView B{packed, Width, Height, Stride};
  rgb.fill(Padding);
  packed.fill(Rgb565(Padding));
  for (int y = 0; y < Height; ++y)
  {
    std::fill_n(rgb.data() + y * Stride, Width, Background);
    std::fill_n(packed.data() + y * Stride, Width, Rgb565(Background));
  }

  tri::Scene first, second;
  if (first.Prepare(tri::Geometry(), Ps) != DrawResult::Success ||
      second.Prepare(tri::Geometry(), Ps565) != DrawResult::Success ||
      first.RenderFrame(ctx, A, Ps) != DrawResult::Success ||
      second.RenderFrame(ctx, B, Ps565) != DrawResult::Success)
  {
    return false;
  }
  for (int y = 0; y < Height; ++y)
  {
    for (int x = 0; x < Stride; ++x)
    {
      const auto Index = y * Stride + x;
      const auto Value = packed[Index].value;
      if (Rgb565(rgb[Index]).value != Value ||
          (x >= Width && Value != Rgb565(Padding).value))
      {
        return false;
      }
    }
  }
  return packed[Height / 2 * Stride + Width / 2].value ==
             Rgb565(Orange.color).value &&
         packed[0].value == Rgb565(Background).value;
}
}  // namespace

/// @brief 解像度と画素形式を共通コードから独立して選べることを確認する。
int main()
{
  return Check<240, 240, 240>() && Check<127, 83, 132>() ? EXIT_SUCCESS
                                                         : EXIT_FAILURE;
}
