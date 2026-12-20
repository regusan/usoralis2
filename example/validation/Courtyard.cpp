#include "../samples/courtyard/Courtyard.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>
#include "../samples/courtyard/Geometry.hpp"
#include "../samples/courtyard/SeaReflection.hpp"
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

/// @brief Host設定に加え、LCDと同じ固定メモリ構成で統合デモを検証する。
template <bool PicoProfile>
int RenderFrames(samples::courtyard::Detail detail, bool ssr, bool textured)
{
  using namespace samples::courtyard;
  constexpr int Width = PicoProfile ? 240 : 720;
  constexpr int Height = PicoProfile ? 240 : 448;
  constexpr int MapWidth = PicoProfile ? 60 : 142;
  constexpr int MapHeight = PicoProfile ? 60 : 110;
  constexpr int MapSize = PicoProfile ? 96 : 224;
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
  const auto TestCamera = MakeCamera(Width, Height, Times[1]);
  (void)BuildCourt(world, TestCamera, Times[1], Detail::Low);
  const size_t LowTriangles = world.indexCount / 3;
  if (world.full)
  {
    return EXIT_FAILURE;
  }
  (void)BuildCourt(world, TestCamera, Times[1], Detail::Full);
  const size_t FullTriangles = world.indexCount / 3;
  if (world.full || LowTriangles >= FullTriangles)
  {
    std::cerr << "LODで面数が減らないか、固定長領域を超えた\n";
    return EXIT_FAILURE;
  }
  std::cout << "LOD: " << FullTriangles << " -> " << LowTriangles
            << " triangles\n";
  std::vector<Rgb565> source;
  size_t totalChanged = 0;
  bool sawMixedDetail = false;
  for (const float Time : Times)
  {
    const auto Camera = MakeCamera(Width, Height, Time);
    DrawSky(Frame);
    eyeDepth.fill(0xffffu);
    lightDepth.fill(0xffffu);
    const unsigned DetailMask = BuildCourt(world, Camera, Time, detail);
    sawMixedDetail |= DetailMask != 0 && DetailMask != 31;
    const auto WorldStreams = world.Streams();
    const Mesh Scene = world.View(WorldStreams);
    const auto TriangleCount = Scene.indices.size() / 3;
    if (world.full ||

        !RenderCourt(context, Scene, Camera, Frame, FrameDepth, Dummy,
                     LightDepth, {textured, !PicoProfile}))
    {
      return EXIT_FAILURE;
    }
    const auto Covered = [](uint16_t z)
    {
      return z != 0xffffu;
    };
    if (std::count_if(eyeDepth.begin(), eyeDepth.end(), Covered) < 1000 ||
        std::count_if(lightDepth.begin(), lightDepth.end(), Covered) < 100)
    {
      return EXIT_FAILURE;
    }
    ReflectionStats stats;
    if (ssr)
    {
      source.assign(colorPixels.begin(), colorPixels.end());
      const BufferView<const Rgb565> Source{source, Width, Height, Width};
      stats = ReflectSea(Camera, Source, FrameDepth, Frame, textured);
      totalChanged += stats.changed;
    }
    const Rgb565 Neighbor = colorPixels[InsetOffset - 1];
    if (!RenderMap(context, Scene, Inset, lightDepth) ||
        colorPixels[InsetOffset].value != Rgb565{0xe1, 0xc6, 0xa1}.value ||
        colorPixels[InsetOffset - 1].value != Neighbor.value)
    {
      return EXIT_FAILURE;
    }
    const std::string Suffix =
        std::to_string(static_cast<int>(Time * 100 + 0.5f)) + ".bmp";
    const std::string Name =
        (PicoProfile ? "offshore_pico_"
                     : (textured ? "offshore_" : "offshore_flat_")) +
        Suffix;
    Save(Name.c_str(), colorPixels, Width, Height);
    if (ssr)
    {
      for (int y = 0; y < MapHeight; ++y)
      {
        const auto Begin = InsetOffset + y * Width;
        std::copy_n(colorPixels.begin() + Begin, MapWidth,
                    source.begin() + Begin);
      }
      Save(("offshore_no_ssr_" + Suffix).c_str(), source, Width, Height);
    }
    std::cout << Name << ": " << TriangleCount << " triangles, detail "
              << DetailMask << ", SSR " << stats.hits << " hits, "
              << stats.changed << " changed pixels\n";
  }
  const bool LodWorked = detail != Detail::Adaptive || sawMixedDetail;
  return LodWorked && (!ssr || totalChanged > 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}

}  // namespace

/// @brief 引数でPico相当、LOD、SSRなしの比較を切り替える。
int main(int argc, char** argv)
{
  using namespace samples::courtyard;
  bool pico = false, ssr = true, textured = true;
  Detail detail = Detail::Adaptive;
  for (int i = 1; i < argc; ++i)
  {
    const std::string_view Arg{argv[i]};
    if (Arg == "--pico")
    {
      pico = true;
    }
    else if (Arg == "--no-ssr")
    {
      ssr = false;
    }
    else if (Arg == "--flat")
    {
      textured = false;
    }
    else if (Arg == "--lod=low")
    {
      detail = Detail::Low;
    }
    else if (Arg == "--lod=full")
    {
      detail = Detail::Full;
    }
    else
    {
      return EXIT_FAILURE;
    }
  }
  return pico ? RenderFrames<true>(detail, false, textured)
              : RenderFrames<false>(detail, ssr, textured);
}
