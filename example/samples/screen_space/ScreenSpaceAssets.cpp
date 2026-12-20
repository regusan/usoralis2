#include "ScreenSpace.hpp"

namespace samples::screen_space
{
void Geometry::Quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 rgb, float m)
{
  const auto Normal = glm::normalize(glm::cross(b - a, c - a));
  for (auto p : {a, b, c, d})
  {
    points[n] = p;
    normals[n] = Normal;
    tints[n] = rgb;
    mirrors[n++] = m;
  }
  for (size_t i : {0, 1, 2, 0, 2, 3})
  {
    indices[count++] = static_cast<uint16_t>(n - 4 + i);
  }
}

void Geometry::Box(Vec3 a, Vec3 b, Vec3 c)
{
  const Vec3 P[] = {{a.x, a.y, a.z}, {b.x, a.y, a.z}, {b.x, b.y, a.z},
                    {a.x, b.y, a.z}, {a.x, a.y, b.z}, {b.x, a.y, b.z},
                    {b.x, b.y, b.z}, {a.x, b.y, b.z}};
  Quad(P[0], P[3], P[2], P[1], c);
  Quad(P[4], P[5], P[6], P[7], c);
  Quad(P[3], P[7], P[6], P[2], c);
  Quad(P[0], P[4], P[7], P[3], c);
  Quad(P[1], P[2], P[6], P[5], c);
}

Geometry MakeGeometry()
{
  Geometry geometry;
  geometry.Quad({-4, 0, -3}, {-4, 0, 3}, {4, 0, 3}, {4, 0, -3},
                {0.13f, 0.19f, 0.26f}, 0.72f);
  geometry.Quad({-4, 0, -2.5f}, {4, 0, -2.5f}, {4, 3, -2.5f}, {-4, 3, -2.5f},
                {0.21f, 0.29f, 0.40f});
  geometry.Box({-1.3f, 0, -0.6f}, {-0.25f, 1.45f, 0.45f},
               {0.84f, 0.18f, 0.09f});
  geometry.Box({0.22f, 0, -1.08f}, {1.53f, 0.9f, 0.20f}, {0.05f, 0.56f, 0.50f});
  return geometry;
}
}  // namespace samples::screen_space
