#include "HiZ.hpp"

namespace samples::hiz
{
std::vector<Level> BuildHiZ(const DepthBufferView& z, int cell)
{
  if (cell < 1 || z.width < 1 || z.height < 1)
  {
    Fail<std::invalid_argument>("positive Hi-Z extents required");
  }
  const int baseWidth = 1 + (z.width - 1) / cell;
  const int baseHeight = 1 + (z.height - 1) / cell;
  std::vector<Level> levels;
  levels.emplace_back(baseWidth, baseHeight,
                      std::vector<uint16_t>(baseWidth * baseHeight));
  auto& base = levels.front().maxDepth;
  for (int y0 = 0; y0 < z.height; y0 += cell)
  {
    for (int x0 = 0; x0 < z.width; x0 += cell)
    {
      uint16_t farthest = 0;
      for (int y = y0; y < std::min(z.height, y0 + cell); ++y)
      {
        const auto row =
            z.pixels.subspan(y * z.stride + x0, std::min(cell, z.width - x0));
        farthest = std::max(farthest, std::ranges::max(row));
      }
      base[(y0 / cell) * baseWidth + x0 / cell] = farthest;
    }
  }
  while (levels.back().width > 1 || levels.back().height > 1)
  {
    const auto& prev = levels.back();
    auto width = (prev.width + 1) / 2;
    auto height = (prev.height + 1) / 2;
    Level next{width, height, std::vector<uint16_t>(width * height)};
    for (int y = 0; y < prev.height; ++y)
    {
      for (int x = 0; x < prev.width; ++x)
      {
        auto& dst = next.maxDepth[(y / 2) * width + x / 2];
        dst = std::max(dst, prev.maxDepth[y * prev.width + x]);
      }
    }
    levels.push_back(std::move(next));
  }
  return levels;
}

}  // namespace samples::hiz
