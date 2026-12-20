#include <array>
#include <cstdio>
#include <cstdlib>
#include <samples/probes/Probes.hpp>
#include <string_view>
#include <vector>
#include "BmpWriter.hpp"

namespace
{
using namespace usoralis;
constexpr int Width = 384, Height = 256;
constexpr int Pixels = Width * Height;
constexpr Color Background{18, 26, 39};
constexpr Color Warm{244, 138, 77}, NearColor{42, 219, 168};
using Image = std::array<Color, Pixels>;
using Depth = std::array<uint16_t, Pixels>;

struct Canvas
{
  Image pixels;
  Depth depth;
  RenderStorage<4096, 16> scratch;
  RenderContext context = scratch.Context();

  void Clear()
  {
    pixels.fill(Background);
    depth.fill(0xffff);
  }

  samples::probes::Target<Color> View()
  {
    return {
        context, {pixels, Width, Height, Width}, {depth, Width, Height, Width}};
  }

  bool Save(const char* path) const
  {
    std::vector<example::Rgb8> out;
    out.reserve(pixels.size());
    for (const auto& p : pixels)
    {
      out.push_back({p.r, p.g, p.b});
    }
    return example::WriteBmp24(path, out, Width, Height).has_value();
  }
};

bool CheckDepth(Canvas& canvas)
{
  constexpr std::size_t RowTop = 77 * Width, RowBottom = 204 * Width;
  const Color Samples[] = {
      canvas.pixels[RowTop + 90], canvas.pixels[RowTop + 280],
      canvas.pixels[RowBottom + 90], canvas.pixels[RowBottom + 280]};
  const uint16_t Values[] = {
      canvas.depth[RowTop + 90], canvas.depth[RowTop + 280],
      canvas.depth[RowBottom + 90], canvas.depth[RowBottom + 280]};
  std::printf("Overlap depths: %u, %u, %u, %u\n", Values[0], Values[1],
              Values[2], Values[3]);
  return Samples[0].r == Warm.r && Samples[1].r == NearColor.r &&
         Samples[2].r == NearColor.r && Samples[3].r == NearColor.r &&
         Values[0] == 40000 && Values[1] == 39998 && Values[2] == 40000 &&
         Values[3] == 39998 && canvas.Save("d16_precision.bmp");
}
}  // namespace

int main(int argc, char** argv)
{
  static Canvas canvas;
  canvas.Clear();
  const std::string_view Mode = argc == 2 ? argv[1] : "";
  if (Mode == "wire")
  {
    const auto Geometry = samples::probes::MakeWire(Width, Height);
    return samples::probes::Wireframe(canvas.View(), Geometry) &&
                   canvas.Save("wireframe.bmp")
               ? EXIT_SUCCESS
               : EXIT_FAILURE;
  }
  if (Mode == "d16")
  {
    return samples::probes::Precision(canvas.View()) && CheckDepth(canvas)
               ? EXIT_SUCCESS
               : EXIT_FAILURE;
  }
  std::fputs("Usage: app_probes_demo wire|d16\n", stderr);
  return EXIT_FAILURE;
}
