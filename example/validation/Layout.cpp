#include "../samples/layout/Layout.hpp"
#include "BmpWriter.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <vector>

namespace
{
using namespace samples::layout;
constexpr int Width = 160, Height = 120, ShadowSize = 64;
constexpr Rgb565 Background{18, 30, 47};
using FramePixels = std::array<Rgb565, Width * Height>;
using FrameDepth = std::array<uint16_t, Width * Height>;
/// @brief 色をまとめて書く。BMPはホスト側だけで生成する。
void Save(const char* name, const FramePixels& pixels)
{
  std::vector<usoralis::example::Rgb8> out;
  out.reserve(pixels.size());
  for (const Rgb565 Pixel : pixels)
  {
    out.push_back(
        {static_cast<uint8_t>(((Pixel.value >> 11) & 31u) * 255u / 31u),
         static_cast<uint8_t>(((Pixel.value >> 5) & 63u) * 255u / 63u),
         static_cast<uint8_t>((Pixel.value & 31u) * 255u / 31u)});
  }
  const auto Result = usoralis::example::WriteBmp24(name, out, Width, Height);
  if (!Result)
  {
    std::cerr << usoralis::example::BmpErrorMessage(Result.error()) << '\n';
    std::exit(EXIT_FAILURE);
  }
  std::cout << name << '\n';
}

bool CheckMinimap(RenderContext& context)
{
  static FramePixels pixels;
  pixels.fill(Background);
  constexpr int ViewX = 106, ViewY = 7, ViewWidth = 47, ViewHeight = 40;
  constexpr int Offset = ViewY * Width + ViewX;
  if (!Minimap(context, BufferView{pixels, Width, Height, Width},
               BufferView{std::span{pixels}.subspan(Offset), ViewWidth,
                          ViewHeight, Width},
               {7, 7, 90, 106}, {2, 2, 43, 36}))
  {
    return false;
  }
  const bool Valid =
      pixels[Offset].value == Rgb565{23, 99, 91}.value &&
      pixels[Offset - 1].value == Background.value &&
      pixels[Offset + ViewWidth].value == Background.value &&
      pixels[Offset + Width * ViewHeight].value == Background.value &&
      std::count_if(pixels.begin(), pixels.end(),
                    [](Rgb565 p)
                    {
                      return p.value == Rgb565{251, 185, 77}.value;
                    }) > 0;
  Save("minimap.bmp", pixels);
  return Valid;
}

bool CheckShadow(RenderContext& context)
{
  static FramePixels pixels;
  static FrameDepth depth;
  static std::array<Rgb565, ShadowSize * ShadowSize> dummy;
  static std::array<uint16_t, ShadowSize * ShadowSize> shadowDepth;
  pixels.fill(Background);
  depth.fill(0xffffu);
  shadowDepth.fill(0xffffu);
  if (!CastShadow(context, BufferView{pixels, Width, Height, Width},
                  {depth, Width, Height, Width},
                  BufferView{dummy, ShadowSize, ShadowSize, ShadowSize},
                  {shadowDepth, ShadowSize, ShadowSize, ShadowSize}))
  {
    return false;
  }
  constexpr Rgb565 ShadowedStep{79, 59, 35}, LitStep{237, 178, 105};
  const auto Shadows = std::count_if(pixels.begin(), pixels.end(),
                                     [](Rgb565 p)
                                     {
                                       return p.value == ShadowedStep.value;
                                     });
  const auto Lit = std::count_if(pixels.begin(), pixels.end(),
                                 [](Rgb565 p)
                                 {
                                   return p.value == LitStep.value;
                                 });
  std::cout << "段差の影画素: " << Shadows << " / 照明画素: " << Lit << '\n';
  Save("shadow.bmp", pixels);
  return Shadows > 5 && Lit > 5;
}

bool CheckPortal(RenderContext& context)
{
  static FramePixels pixels, remote;
  static FrameDepth depth;
  pixels.fill({54, 42, 52});
  remote.fill({49, 113, 139});
  depth.fill(0xffffu);
  if (!Portal(context, BufferView{pixels, Width, Height, Width},
              BufferView{remote, Width, Height, Width},
              {depth, Width, Height, Width}))
  {
    return false;
  }
  int changed = 0, rejected = 0;
  for (int y = 0; y < Height; ++y)
  {
    for (int x = 0; x < Width; ++x)
    {
      if (Arch(x, y, 30))
      {
        if (depth[y * Width + x] <= 0x8000u)
        {
          ++rejected;
        }
        else
        {
          ++changed;
        }
      }
    }
  }
  std::cout << "合成: " << changed << "画素 / 前景の遮蔽: " << rejected
            << "画素\n";
  Save("portal_arch.bmp", pixels);
  return changed > 100 && rejected > 30;
}
}  // namespace

/// @brief 引数で独立したデモを切り替える。
int main(int argc, char** argv)
{
  if (argc != 2)
  {
    std::cerr << "Usage: layout_demos minimap|shadow|portal\n";
    return EXIT_FAILURE;
  }
  static usoralis::RenderStorage<8192, 16> storage;
  auto context = storage.Context();
  const std::string_view Mode{argv[1]};
  if (Mode == "minimap")
  {
    return CheckMinimap(context) ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  if (Mode == "shadow")
  {
    return CheckShadow(context) ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  if (Mode == "portal")
  {
    return CheckPortal(context) ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  std::cerr << "Unknown demo: " << Mode << '\n';
  return EXIT_FAILURE;
}
