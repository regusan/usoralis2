#include "Tile.hpp"

namespace samples::tile
{
/// @brief 背景の山とカラフルな小片を生成する。
std::vector<Triangle> MakeScene(int width, int height)
{
  std::vector<Triangle> scene{
      {{-15, 54, 120}, {170, 28, 170}, 0.51f, {57, 105, 155}},
      {{39, 145, 234}, {170, 12, 170}, 0.46f, {70, 147, 178}},
      {{133, 209, 270}, {170, 62, 170}, 0.25f, {42, 91, 144}},
      {{2, 137, 253}, {177, 127, 179}, -0.18f, {89, 69, 126}}};
  const Rgb8 Palette[]{
      {252, 174, 102}, {252, 213, 126}, {209, 100, 145}, {113, 211, 182}};
  for (int i = 0; i < 48; ++i)
  {
    const int X = (37 * i + 5) % 256;
    const int Y = (29 * i + 7) % 192;
    const int Size = 4 + i % 11;
    scene.push_back({{X - Size, X + Size / 2, X + Size},
                     {Y + Size, Y - Size, Y + Size / 2},
                     -0.79f + 0.026f * static_cast<float>(i),
                     Palette[i % 4]});
  }
  // アートを作成した基準解像度から実際の描画先へスケールする。
  for (auto& triangle : scene)
  {
    for (int i = 0; i < 3; ++i)
    {
      triangle.x[i] = triangle.x[i] * width / 256;
      triangle.y[i] = triangle.y[i] * height / 192;
    }
  }
  return scene;
}

BinList BuildBins(std::span<const Triangle> scene, int width, int height,
                  int side)
{
  if (width <= 0 || height <= 0 || side <= 0)
  {
    throw std::invalid_argument("positive tile and frame extents required");
  }
  const int nx = 1 + (width - 1) / side;
  std::vector<std::vector<std::size_t>> bins(static_cast<std::size_t>(nx) *
                                             (1 + (height - 1) / side));
  for (std::size_t i = 0; i < scene.size(); ++i)
  {
    const auto& t = scene[i];
    const auto [Left, Right] = std::ranges::minmax(t.x);
    const auto [Top, Bottom] = std::ranges::minmax(t.y);
    if (Right < 0 || Left >= width || Bottom < 0 || Top >= height)
    {
      continue;
    }
    for (int y = std::max(Top, 0) / side;
         y <= std::min(Bottom, height - 1) / side; ++y)
    {
      for (int x = std::max(Left, 0) / side;
           x <= std::min(Right, width - 1) / side; ++x)
      {
        bins[y * nx + x].push_back(i);
      }
    }
  }
  return bins;
}

}  // namespace samples::tile
