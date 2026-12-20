#include "HiZ.hpp"

namespace samples::hiz
{
std::vector<Level> BuildHiZ(const DepthBufferView& z)
{
  std::vector<Level> levels{{z.width, z.height, {}}};
  auto& base = levels.front().maxDepth;
  base.reserve(static_cast<std::size_t>(z.width) * z.height);
  for (int y = 0; y < z.height; ++y)
  {
    const auto row = z.pixels.subspan(y * z.stride, z.width);
    base.insert(base.end(), row.begin(), row.end());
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
