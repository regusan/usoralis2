#include <samples/deferred/Deferred.hpp>

#include "Board.hpp"
#include "ScanlineDisplay.hpp"

#include <array>
#include <limits>

/// @brief 4バイトのG-bufferを描き、照明結果をRGB565でLCDへ逐次転送する。
int main()
{
  using namespace usoralis;
  namespace deferred = samples::deferred;
  using Panel = example::ScanlineDisplay;
  constexpr auto Pixels = Panel::Width * Panel::Height;
  static_assert(sizeof(deferred::GPixel) == 4);
  static std::array<deferred::GPixel, Pixels> gBuffer{};
  static std::array<uint16_t, Pixels> depth{};
  static std::array<Panel::Row, 2> rows{};
  static RenderStorage<8192, 16> storage;

  static const auto Geometry = deferred::MakeScene();
  std::array<Stream, 3> streams;
  const auto SceneMesh = Geometry.View(streams);
  static deferred::Scene scene;
  auto ctx = storage.Context();
  depth.fill(std::numeric_limits<uint16_t>::max());
  if (!scene.Prepare(SceneMesh) ||
      !scene.DrawGeometry(
          ctx, BufferView{gBuffer, Panel::Width, Panel::Height, Panel::Width},
          DepthBufferView{depth, Panel::Width, Panel::Height, Panel::Width}))
  {
    return 1;
  }

  Panel display(example::BoardDisplayConfig());
  display.Begin();
  for (int y = 0; y < Panel::Height; ++y)
  {
    // 前行のDMAと照明を重ねる。2行前のDMAは直前のSubmitで完了済み。
    auto& row = rows[y % rows.size()];
    const auto Src = std::span{gBuffer}.subspan(y * Panel::Width, Panel::Width);
    if (!deferred::ResolveRow(Src, std::span<Rgb565>{row},
                              [](Color color)
                              {
                                return Rgb565(color);
                              }))
    {
      return 1;
    }
    display.Submit(row);
  }
  display.End();
  for (;;)
  {
    sleep_ms(1000);
  }
}
