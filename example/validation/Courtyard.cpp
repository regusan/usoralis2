#include "../samples/courtyard/Courtyard.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>
#include "../samples/courtyard/Geometry.hpp"
#include "BmpWriter.hpp"

namespace
{
using namespace usoralis;
constexpr int Width = 400;
constexpr int Height = 256;
constexpr int MapWidth = 90;
constexpr int MapHeight = 70;
constexpr int MapSize = 128;
constexpr int InsetX = Width - MapWidth - 10;
constexpr int InsetY = 10;
constexpr int InsetOffset = InsetY * Width + InsetX;
/// @brief BMPの作成はホスト側だけで行う。
void Save(const char* name, std::span<const Rgb565> pixels)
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
  if (!usoralis::example::WriteBmp24(name, out, Width, Height))
  {
    std::cerr << "BMPを保存できない: " << name << '\n';
    std::exit(EXIT_FAILURE);
  }
}

}  // namespace

/// @brief 3つの時刻でカメラと人物・光源を動かす。
int main()
{
  using namespace samples::courtyard;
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
    const auto Actor = ActorPosition(Time);
    DrawSky(Frame);
    eyeDepth.fill(0xffffu);
    lightDepth.fill(0xffffu);
    BuildCourt(world, Actor);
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
    BuildMap(world, Actor);
    const auto MapStreams = world.Streams();
    if (world.full || !RenderMap(context, world.View(MapStreams), Inset))
    {
      return EXIT_FAILURE;
    }
    const std::string Name =
        "courtyard_" + std::to_string(static_cast<int>(Time * 100 + 0.5f)) +
        ".bmp";
    Save(Name.c_str(), colorPixels);
    std::cout << Name << ": " << TriangleCount << " triangles\n";
  }
  return EXIT_SUCCESS;
}
