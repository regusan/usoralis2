#include <samples/screen_space/Compact.hpp>

#include "Board.hpp"
#include "ScanlineDisplay.hpp"

#include <cstdio>

namespace
{
namespace compact = samples::screen_space::compact;
using Panel = usoralis::example::ScanlineDisplay;

/// @brief 128角の画像を最近傍でLCDへ拡大し、2走査線で送る。
void Present(Panel& panel, const compact::Image& image)
{
  static std::array<Panel::Row, 2> rows;
  int previousY = -1;
  panel.Begin();
  for (int y = 0; y < Panel::Height; ++y)
  {
    auto& row = rows[y % rows.size()];
    const int SourceY = (2 * y + 1) * compact::Extent / (2 * Panel::Height);
    if (SourceY != previousY)
    {
      int previousX = -1;
      usoralis::Rgb565 color;
      for (int x = 0; x < Panel::Width; ++x)
      {
        const int SourceX = (2 * x + 1) * compact::Extent / (2 * Panel::Width);
        if (SourceX != previousX)
        {
          color =
              compact::DisplayColor(image[compact::Index(SourceX, SourceY)]);
          previousX = SourceX;
        }
        row[x] = color;
      }
      previousY = SourceY;
    }
    else
    {
      row = rows[(y - 1) % rows.size()];
    }
    panel.Submit(row);
  }
  panel.End();
}
}  // namespace

/// @brief 無加工、SSAO、SSR、未処理と処理済みのTAAを順番に表示する。
int main()
{
  static usoralis::RenderStorage<8192, 16> scratch;
  static compact::Buffers buffers;
  static const auto Geometry = samples::screen_space::MakeGeometry();
  auto context = scratch.Context();
  Panel panel(usoralis::example::BoardDisplayConfig());
  compact::Statistics stats;
  const auto Output = [&](compact::View view, const compact::Image& image)
  {
    constexpr const char* Names[] = {"Base", "SSAO", "SSAO + SSR", "TAA raw",
                                     "TAA resolved"};
    std::puts(Names[static_cast<size_t>(view)]);
    Present(panel, image);
    sleep_ms(2400);
  };
  for (;;)
  {
    if (!compact::Run(Geometry, context, buffers, Output, stats))
    {
      return 1;
    }
  }
}
