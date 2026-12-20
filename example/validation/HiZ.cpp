#include <array>
#include <iostream>
#include <samples/hiz/HiZ.hpp>
#include "BmpWriter.hpp"

namespace
{
using namespace samples::hiz;
constexpr int Width = 256;
constexpr int Height = 192;
constexpr uint16_t FarDepth = 0xffff;
using ZBuffer = std::array<uint16_t, Width * Height>;
using Image = std::array<Rgb8, Width * Height>;

}  // namespace

/// @brief Hi-Zによる投入削減と、不使用時との画素・深度一致を確認する。
int main()
try
{
  RenderStorage<8192, 16> storage;
  auto context = storage.Context();
  const Uniform State{};
  Pipeline pipeline;
  if (PreparePipeline(pipeline, MakeVertexShader<Vertex>()(State),
                      MakePixelShader<Pixel>()(State)) != DrawResult::Success)
  {
    return 1;
  }
  Image baseImage;
  ZBuffer baseDepth;
  baseImage.fill({22, 35, 58});
  baseDepth.fill(FarDepth);
  const BufferView<Rgb8> baseView{baseImage, Width, Height, Width};
  const DepthBufferView baseZ{baseDepth, Width, Height, Width};
  Submit({{22, 27, 119, 160}, -0.40f, {52, 124, 145}, false}, context, pipeline,
         baseView, baseZ);
  Submit({{141, 27, 234, 160}, -0.37f, {52, 124, 145}, false}, context,
         pipeline, baseView, baseZ);

  const auto HiZ = BuildHiZ(baseZ);
  Image reference = baseImage;
  Image culled = baseImage;
  ZBuffer refZ = baseDepth;
  ZBuffer culledZ = baseDepth;
  const BufferView<Rgb8> referenceView{reference, Width, Height, Width};
  const DepthBufferView referenceDepth{refZ, Width, Height, Width};
  const BufferView<Rgb8> culledView{culled, Width, Height, Width};
  const DepthBufferView culledDepth{culledZ, Width, Height, Width};
  int rejected = 0;
  int submitted = 0;
  for (int y = 18; y < Height - 10; y += 20)
  {
    for (int x = 15; x < Width - 10; x += 20)
    {
      const bool Front = ((x + y) / 20) % 5 == 0;
      const Cluster Item{{x - 8, y - 8, x + 9, y + 9},
                         Front ? -0.65f : 0.30f,
                         Front ? Rgb8{249, 192, 96} : Rgb8{219, 108, 128},
                         true};
      if (DrawCluster(Item, context, pipeline, HiZ, referenceView,
                      referenceDepth, culledView, culledDepth))
      {
        ++submitted;
      }
      else
      {
        ++rejected;
      }
    }
  }
  for (std::size_t i = 0; i < reference.size(); ++i)
  {
    const auto& a = reference[i];
    const auto& b = culled[i];
    if (a.red != b.red || a.green != b.green || a.blue != b.blue ||
        refZ[i] != culledZ[i])
    {
      std::cerr << "reference mismatch at pixel " << i << '\n';
      return 1;
    }
  }
  std::cout << "meshlets rejected=" << rejected << ", submitted=" << submitted
            << ", reference RGB/D16 identical\n";
  return rejected > 0 && submitted > 0 &&
                 usoralis::example::WriteBmp24(
                     "hiz.bmp", {culled.begin(), culled.end()}, Width, Height)
             ? 0
             : 1;
}
catch (const std::exception& error)
{
  std::cerr << error.what() << '\n';
  return 1;
}
