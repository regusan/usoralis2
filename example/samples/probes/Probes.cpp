#include "Probes.hpp"
#include <cmath>
#include <glm/geometric.hpp>
namespace samples::probes
{
namespace
{
/// @brief w=1の座標をバッファ全体の画素座標に写す。
Vec2 Screen(Vec4 p, int width, int height)
{
  return {(p.x + 1) * width * .5f, (1 - p.y) * height * .5f};
}

/// @brief 三角形頂点から対辺までの画素距離。
float Altitude(Vec2 a, Vec2 b, Vec2 c)
{
  const Vec2 Edge = c - b;
  const Vec2 Offset = a - b;
  return std::abs(Edge.x * Offset.y - Edge.y * Offset.x) / glm::length(Edge);
}

}  // namespace
WireGeometry MakeWire(int width, int height)
{
  const Vec4 Corners[] = {{-.70f, -.45f, -.30f, 1}, {0, .82f, -.10f, 1},
                          {.70f, -.36f, -.25f, 1},  {-.08f, -.71f, .55f, 1},
                          {.05f, -.10f, -.84f, 1},  {0, .17f, .70f, 1}};
  // 6頂点の八面体。辺距離は三角形ごとに異なるため頂点を展開する。
  const uint16_t Faces[] = {0, 1, 4, 1, 2, 4, 2, 3, 4, 3, 0, 4,
                            0, 1, 5, 1, 2, 5, 2, 3, 5, 3, 0, 5};
  WireGeometry wire;
  for (int face = 0; face < 24; face += 3)
  {
    for (int i = 0; i < 3; ++i)
    {
      const Vec4 A = Corners[Faces[face + i]];
      const Vec4 B = Corners[Faces[face + (i + 1) % 3]];
      const Vec4 C = Corners[Faces[face + (i + 2) % 3]];
      wire.positions[face + i] = A;
      wire.distances[face + i] = Vec3{0};
      wire.distances[face + i][i] =
          Altitude(Screen(A, width, height), Screen(B, width, height),
                   Screen(C, width, height));
      wire.indices[face + i] = static_cast<uint16_t>(face + i);
    }
  }
  return wire;
}
}  // namespace samples::probes
