#include <iostream>
#include <samples/tile/Tile.hpp>
#include "BmpWriter.hpp"

namespace
{
using namespace samples::tile;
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
  if (PreparePipeline(pipeline, MakeVertexShader<Vertex>()(Backdrop),
                      MakePixelShader<Pixel>()(Backdrop)) !=
      DrawResult::Success)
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
    Submit<Vertex, Pixel>(t, context, pipeline,
                          BufferView{reference, Width, Height, Width},
                          ReferenceDepth, {0, 0, Width, Height}, t.color);
  }
  std::array<Rgb8, TilePixels> tileColor;
  std::array<uint16_t, TilePixels> tileZ;
  const DepthBufferView TileDepth{tileZ, Side, Side, Side};
  // 完成画像はファイル出力用。描画ターゲットとしては使わない。
  std::vector<Rgb8> composed(Pixels);
  std::size_t draws = 0;
  for (int ty = 0; ty < Ny; ++ty)
  {
    for (int tx = 0; tx < Nx; ++tx)
    {
      tileColor.fill(Backdrop);
      tileZ.fill(Far);
      const auto& ids = Bins[ty * Nx + tx];
      RenderForwardTile(Primitives, ids, context, pipeline,
                        BufferView{tileColor, Side, Side, Side}, TileDepth, tx,
                        ty, Side, Width, Height);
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
          composed[Dst] = A;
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
  return usoralis::example::WriteBmp24("tile.bmp", composed, Width, Height) ? 0
                                                                            : 1;
}
catch (const std::exception& error)
{
  std::cerr << error.what() << '\n';
  return 1;
}
