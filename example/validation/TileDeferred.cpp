#include <iostream>
#include <samples/tile_deferred/TileDeferred.hpp>
#include "BmpWriter.hpp"

namespace
{
using namespace samples::tile_deferred;
constexpr int Width = 256;
constexpr int Height = 192;
constexpr int Side = 32;
constexpr int Nx = 1 + (Width - 1) / Side;
constexpr int Ny = 1 + (Height - 1) / Side;
constexpr int Pixels = Width * Height;
constexpr int TilePixels = Side * Side;
}  // namespace

/// @brief タイル描画と全画面描画のRGB/D16を全画素で比較する。
int main()
try
{
  const auto Primitives = MakeScene(Width, Height);
  const auto Bins = BuildBins(Primitives, Width, Height, Side);
  RenderStorage<8192, 16> storage;
  auto context = storage.Context();
  Pipeline pipeline;
  Pipeline visibilityPipeline;
  std::size_t forwardCalls = 0;
  std::size_t tileForwardCalls = 0;
  std::size_t deferredCalls = 0;
  const Material Setup{Backdrop, 0, &forwardCalls};
  if (PreparePipeline(pipeline, MakeVertexShader<MaterialVertex>()(Setup),
                      MakePixelShader<LitPixel>()(Setup)) !=
          DrawResult::Success ||
      PreparePipeline(
          visibilityPipeline, MakeVertexShader<MaterialVertex>()(Setup),
          MakePixelShader<Visibility>()(Setup)) != DrawResult::Success)
  {
    return 1;
  }
  std::array<Rgb8, Pixels> reference;
  std::array<uint16_t, Pixels> refZ;
  reference.fill(Backdrop);
  refZ.fill(Far);
  const DepthBufferView ReferenceDepth{refZ, Width, Height, Width};
  for (const auto& t : Primitives)
  {
    Submit<MaterialVertex, LitPixel>(
        t, context, pipeline, BufferView{reference, Width, Height, Width},
        ReferenceDepth, {0, 0, Width, Height},
        Material{t.color, 0, &forwardCalls});
  }
  std::array<Rgb8, TilePixels> tileColor;
  std::array<uint16_t, TilePixels> tileZ;
  const DepthBufferView TileDepth{tileZ, Side, Side, Side};
  std::array<uint16_t, TilePixels> tileIds, deferredZ;
  const DepthBufferView DeferredDepth{deferredZ, Side, Side, Side};
  // 完成画像はファイル出力用。描画ターゲットとしては使わない。
  std::vector<Rgb8> composed(Pixels);
  std::size_t draws = 0;
  for (int ty = 0; ty < Ny; ++ty)
  {
    for (int tx = 0; tx < Nx; ++tx)
    {
      tileColor.fill(Backdrop);
      tileZ.fill(Far);
      tileIds.fill(0);
      deferredZ.fill(Far);
      const auto& ids = Bins[ty * Nx + tx];
      RenderVisibilityTile(Primitives, ids, context, pipeline,
                           visibilityPipeline,
                           BufferView{tileColor, Side, Side, Side}, TileDepth,
                           BufferView{tileIds, Side, Side, Side}, DeferredDepth,
                           tx, ty, Side, Width, Height, tileForwardCalls);
      draws += ids.size();
      for (int y = 0; y < std::min(Side, Height - ty * Side); ++y)
      {
        for (int x = 0; x < std::min(Side, Width - tx * Side); ++x)
        {
          const int Src = y * Side + x;
          const int Dst = (ty * Side + y) * Width + tx * Side + x;
          const auto A = tileColor[Src];
          const auto B = reference[Dst];
          if (A.red != B.red || A.green != B.green || A.blue != B.blue ||
              tileZ[Src] != refZ[Dst])
          {
            std::cerr << "RGB/D16 mismatch at " << Dst << ": " << tileZ[Src]
                      << " vs " << refZ[Dst] << '\n';
            return 1;
          }
          const Rgb8 resolved =
              Resolve(Primitives, tileIds[Src], deferredCalls);
          if (resolved.red != B.red || resolved.green != B.green ||
              resolved.blue != B.blue || deferredZ[Src] != refZ[Dst])
          {
            std::cerr << "Deferred RGB/D16 mismatch at " << Dst << '\n';
            return 1;
          }
          composed[Dst] = resolved;
        }
      }
    }
  }
  std::cout << "Full/tile render targets (bytes): "
            << sizeof(reference) + sizeof(refZ) << '/'
            << sizeof(tileColor) + sizeof(tileZ)
            << ", full/binned/unbinned draws: " << Primitives.size() << '/'
            << draws << '/' << Primitives.size() * Bins.size()
            << ", RGB/D16 identical\n";
  std::cout << "Deferred target (ID+D16) bytes: "
            << sizeof(tileIds) + sizeof(deferredZ)
            << ", shading full/tile/deferred: " << forwardCalls << '/'
            << tileForwardCalls << '/' << deferredCalls << '\n';
  if (forwardCalls != tileForwardCalls || deferredCalls >= forwardCalls)
  {
    return 1;
  }
  return usoralis::example::WriteBmp24("tile-deferred.bmp", composed, Width,
                                       Height)
             ? 0
             : 1;
}
catch (const std::exception& error)
{
  std::cerr << error.what() << '\n';
  return 1;
}
