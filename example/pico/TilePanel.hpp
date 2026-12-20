#pragma once

#include <samples/tile_deferred/TileDeferred.hpp>

#include "Board.hpp"
#include "ScanlineDisplay.hpp"

namespace usoralis::example
{
/// @brief タイル一段だけを保持して、完成した行をLCDへ順番に送る。
template <bool Deferred>
int RunTilePanel()
{
  using namespace ::samples::tile_deferred;
  using Panel = ScanlineDisplay;
  constexpr int Side = 16;
  constexpr int Width = Panel::Width;
  constexpr int Height = Panel::Height;
  constexpr int Columns = (Width + Side - 1) / Side;
  using TargetPixel = std::conditional_t<Deferred, uint16_t, Rgb8>;

  static std::array<TargetPixel, Side * Side> tile{};
  static std::array<uint16_t, Side * Side> depth{};
  static std::array<Panel::Row, Side> band{};
  static std::array<Panel::Row, 2> dmaRows{};
  static RenderStorage<8192, 16> storage;
  static Pipeline pipeline;
  auto context = storage.Context();
  const auto primitives = MakeScene(Width, Height);
  const auto bins = BuildBins(primitives, Width, Height, Side);
  const BufferView<TargetPixel> colors{tile, Side, Side, Side};
  const DepthBufferView z{depth, Side, Side, Side};
  std::size_t shaded = 0;
  if constexpr (Deferred)
  {
    const Material setup{Backdrop, 0, &shaded};
    if (PreparePipeline(pipeline, MakeVertexShader<MaterialVertex>()(setup),
                        MakePixelShader<Visibility>()(setup)) !=
        DrawResult::Success)
    {
      return 1;
    }
  }
  else if (PreparePipeline(pipeline, MakeVertexShader<Vertex>()(Backdrop),
                           MakePixelShader<Pixel>()(Backdrop)) !=
           DrawResult::Success)
  {
    return 1;
  }

  Panel panel(BoardDisplayConfig());
  panel.Begin();
  for (int y0 = 0; y0 < Height; y0 += Side)
  {
    for (int x0 = 0; x0 < Width; x0 += Side)
    {
      const auto& ids = bins[(y0 / Side) * Columns + x0 / Side];
      depth.fill(Far);
      if constexpr (Deferred)
      {
        tile.fill(0);
        RenderTile(
            primitives, ids, x0 / Side, y0 / Side, Side, Width, Height,
            [&](const Triangle& tri, std::size_t id, const Viewport& viewport)
            {
              const Material params{tri.color, static_cast<uint16_t>(id + 1),
                                    &shaded};
              Submit<MaterialVertex, Visibility>(tri, context, pipeline, colors,
                                                 z, viewport, params);
            });
      }
      else
      {
        tile.fill(Backdrop);
        RenderForwardTile(primitives, ids, context, pipeline, colors, z,
                          x0 / Side, y0 / Side, Side, Width, Height);
      }
      for (int y = 0; y < std::min(Side, Height - y0); ++y)
      {
        for (int x = 0; x < std::min(Side, Width - x0); ++x)
        {
          const auto& value = tile[y * Side + x];
          Rgb8 rgb;
          if constexpr (Deferred)
          {
            rgb = Resolve(primitives, value, shaded);
          }
          else
          {
            rgb = value;
          }
          band[y][x0 + x] = {rgb.red, rgb.green, rgb.blue};
        }
      }
    }
    for (int y = 0; y < std::min(Side, Height - y0); ++y)
    {
      // 次の帯を埋め始めてもDMA送信中の行を変更しない。
      auto& row = dmaRows[(y0 + y) % dmaRows.size()];
      row = band[y];
      panel.Submit(row);
    }
  }
  panel.End();
  for (;;)
  {
    sleep_ms(1000);
  }
}
}  // namespace usoralis::example
