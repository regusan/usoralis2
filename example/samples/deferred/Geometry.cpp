#include "Deferred.hpp"

namespace samples::deferred
{
void Geometry::Gem(Vec2 center, Vec2 scale, float front, uint32_t id)
{
  constexpr int Sides = 6;
  const Vec2 Outline[Sides]{{-.7f, .8f},   {.6f, .8f}, {1, .1f},
                            {.35f, -.92f}, {-.4f, -1}, {-1, -.15f}};
  const Vec3 Tip{center + Vec2{-.12f, .08f} * scale, front - .24f};
  for (int i = 0; i < Sides; ++i)
  {
    const Vec3 A{center + Outline[i] * scale, front};
    const Vec3 B{center + Outline[(i + 1) % Sides] * scale, front};
    const Vec3 N = glm::normalize(glm::cross(A - Tip, B - Tip));
    for (const Vec3 P : {Tip, A, B})
    {
      positions[used] = P;
      normals[used] = N;
      ids[used] = id;
      indices[used] = static_cast<uint16_t>(used);
      ++used;
    }
  }
}
}  // namespace samples::deferred
