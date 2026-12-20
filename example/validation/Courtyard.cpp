#include "../samples/courtyard/Courtyard.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>
#include "../samples/courtyard/Geometry.hpp"
#include "BmpWriter.hpp"

namespace
{
using namespace usoralis;
/// @brief BMPの作成はホスト側だけで行う。
void Save(const char* name, std::span<const Rgb565> pixels, int width,
          int height)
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
  if (!usoralis::example::WriteBmp24(name, out, width, height))
  {
    std::cerr << "BMPを保存できない: " << name << '\n';
    std::exit(EXIT_FAILURE);
  }
}

/// @brief Host標準とPico 2相当の解像度で、影と平面図まで描画する。
template <bool PicoProfile>
int RenderFrames()
{
  using namespace samples::courtyard;
  constexpr int Width = PicoProfile ? 240 : 400;
  constexpr int Height = PicoProfile ? 240 : 256;
  constexpr int MapWidth = PicoProfile ? 60 : 90;
  constexpr int MapHeight = PicoProfile ? 60 : 70;
  constexpr int MapSize = PicoProfile ? 96 : 128;
  constexpr int Margin = PicoProfile ? 8 : 10;
  constexpr int InsetOffset = Margin * Width + (Width - MapWidth - Margin);
  static Geometry world;
  static std::array<Rgb565, Width * Height> colorPixels;
  static std::array<uint16_t, Width * Height> eyeDepth;
  static std::array<Rgb565, MapSize * MapSize> dummyColor;
  static std::array<uint16_t, MapSize * MapSize> lightDepth;
  static RenderStorage<8192, 16> scratch;
  auto context = scratch.Context();
  const BufferView Frame{colorPixels, Width, Height, Width};
  const BufferView Inset{std::span{colorPixels}.subspan(InsetOffset), MapWidth,
                         MapHeight, Width};
  const DepthBufferView FrameDepth{eyeDepth, Width, Height, Width};
  const BufferView Dummy{dummyColor, MapSize, MapSize, MapSize};
  const DepthBufferView LightDepth{lightDepth, MapSize, MapSize, MapSize};
  constexpr std::array Times{0.0f, 0.42f, 0.84f};
  for (const float Time : Times)
  {
    const auto Cart = CartPosition(Time);
    DrawSky(Frame);
    eyeDepth.fill(0xffffu);
    lightDepth.fill(0xffffu);
    BuildCourt(world, Cart, Time);
    const auto WorldStreams = world.Streams();
    const Mesh Scene = world.View(WorldStreams);
    const auto TriangleCount = Scene.indices.size() / 3;
    if (world.full || !RenderCourt(context, Scene, Time, Frame, FrameDepth,
                                   Dummy, LightDepth))
    {
      return EXIT_FAILURE;
    }
    if (std::count_if(eyeDepth.begin(), eyeDepth.end(),
                      [](uint16_t z)
                      {
                        return z != 0xffffu;
                      }) < 1000)
    {
      std::cerr << "中庭に有効な描画画素がない\n";
      return EXIT_FAILURE;
    }
    if (std::count_if(lightDepth.begin(), lightDepth.end(),
                      [](uint16_t z)
                      {
                        return z != 0xffffu;
                      }) < 100)
    {
      std::cerr << "ライトの深度面に有効な画素がない\n";
      return EXIT_FAILURE;
    }
    const Rgb565 Neighbor = colorPixels[InsetOffset - 1];
    BuildMap(world, Cart);
    const auto MapStreams = world.Streams();
    if (world.full || !RenderMap(context, world.View(MapStreams), Inset) ||
        colorPixels[InsetOffset].value != Rgb565{0xe1, 0xc6, 0xa1}.value ||
        colorPixels[InsetOffset - 1].value != Neighbor.value)
    {
      return EXIT_FAILURE;
    }
    const std::string Name =
        (PicoProfile ? "courtyard_pico_" : "courtyard_") +
        std::to_string(static_cast<int>(Time * 100 + 0.5f)) + ".bmp";
    Save(Name.c_str(), colorPixels, Width, Height);
    std::cout << Name << ": " << TriangleCount << " triangles\n";
  }
  return EXIT_SUCCESS;
}

}  // namespace

/// @brief --picoでPico 2設定の出力もホスト上で再現する。
int main(int argc, char** argv)
{
  if (argc == 1)
  {
    return RenderFrames<false>();
  }
  if (argc == 2 && std::string_view{argv[1]} == "--pico")
  {
    return RenderFrames<true>();
  }
  return EXIT_FAILURE;
}
