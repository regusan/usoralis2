// 自作の採光スタジオをキューブに焼く。外部アセットやライブラリは不要。
// c++ -std=c++20 -O2 BakeStudio.cpp -o bake && ./bake > StudioProbe.inc
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>

namespace
{
using V = std::array<double, 3>;
V operator+(V a, V b)
{
  return {a[0] + b[0], a[1] + b[1], a[2] + b[2]};
}
V operator*(V a, double b)
{
  return {a[0] * b, a[1] * b, a[2] * b};
}
double Dot(V a, V b)
{
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
V Unit(V v)
{
  return v * (1 / std::sqrt(Dot(v, v)));
}
V Cross(V a, V b)
{
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
          a[0] * b[1] - a[1] * b[0]};
}
V Direction(int face, double u, double v)
{
  const V faces[] = {{1, -v, -u}, {-1, -v, u}, {u, 1, v},
                     {u, -1, -v}, {u, -v, 1},  {-u, -v, -1}};
  return Unit(faces[face]);
}

/// @brief 室内から箱を見渡す。窓枠、木の壁、天井灯、床はすべて一次生成する。
V Studio(V d)
{
  const V extents{4.0, d[1] > 0 ? 2.5 : 1.3, 4.3};
  int axis = 0;
  for (int i = 1; i < 3; ++i)
  {
    if (std::abs(d[i]) * extents[axis] > std::abs(d[axis]) * extents[i])
    {
      axis = i;
    }
  }
  const auto [x, y, z] = d * (extents[axis] / std::abs(d[axis]));
  if (axis == 1 && y > 0)
  {
    if (std::abs(z + .35) < 3.2 && std::abs(std::abs(x) - 1.53) < .19)
    {
      return {5.4, 4.3, 3.25};
    }
    return std::abs(std::remainder(z, 1.24)) < .045 ? V{.09, .08, .07}
                                                    : V{.33, .31, .28};
  }
  if (axis == 1)
  {
    const bool grout = std::abs(std::remainder(x, 1.25)) < .018 ||
                       std::abs(std::remainder(z, 1.25)) < .018;
    return grout ? V{.042, .043, .046} : V{.15, .145, .135};
  }
  const double u = axis == 2 ? x : z;
  if ((axis == 2 && z < 0) || (axis == 0 && x < 0))
  {
    if (std::abs(u + .4) < 2.7 && y > -.45 && y < 2.06)
    {
      if (std::abs(std::remainder(u + .4 + .675, 1.35)) < .068 ||
          std::abs(y - .78) < .085)
      {
        return {.085, .09, .11};
      }
      const auto sky = std::clamp((y + .45) / 2.51, 0.0, 1.0);
      return axis == 2
                 ? V{3.8, 4.35, 4.75} * (1 - sky) + V{1.15, 2.35, 4.1} * sky
                 : V{4.8, 3.05, 1.6} * (1 - sky) + V{3.8, 3.45, 2.85} * sky;
    }
    return {.16, .18, .19};
  }
  if (axis == 0)
  {
    const double lath = std::abs(std::remainder(u, .46)) < .035
                            ? .25
                            : .9 + .1 * std::sin(u * 3.2);
    return V{.82, .38, .155} * lath;
  }
  if (y > .15 && y < 1.5 && std::abs(u - 1.5) < .40)
  {
    return {2.6, 2.1, 1.45};
  }
  return y > -.8 ? V{.075, .12, .135} : V{.125, .135, .14};
}

/// @brief 同一の光源から拡散半球平均または粗さに応じた鏡面円錐平均を積分する。
V Integrate(V n, double roughness, bool diffuse)
{
  const auto t = Unit(Cross(std::abs(n[1]) > .9 ? V{1, 0, 0} : V{0, 1, 0}, n));
  const auto b = Cross(n, t);
  V sum{};
  const int count = diffuse ? 8192 : 512;
  for (int i = 0; i < count; ++i)
  {
    const double u = (i + .5) / count, phi = i * 2.399963229728653;
    const double z =
        diffuse ? std::sqrt(1 - u) : 1 - u * roughness * roughness * .86;
    const auto ray =
        n * z + (t * std::cos(phi) + b * std::sin(phi)) * std::sqrt(1 - z * z);
    sum = sum + Studio(ray);
  }
  return sum * (1.0 / count);
}
}  // namespace

int main()
{
  std::puts(
      "// BakeStudio.cpp で生成。格納順: +X, -X, +Y, -Y, +Z, -Z。\nconstexpr "
      "Vec3 Ambient[6] = {");
  for (int face = 0; face < 6; ++face)
  {
    const auto [r, g, b] = Integrate(Direction(face, 0, 0), 1, true);
    std::printf("  {%.8ff, %.8ff, %.8ff},\n", r, g, b);
  }
  std::puts("};\nconstexpr unsigned char Specular[] = {");
  for (int level = 0; level < 5; ++level)
  {
    const int size = 32 >> level;
    for (int face = 0; face < 6; ++face)
    {
      for (int y = -1; y <= size; ++y)
      {
        for (int x = -1; x <= size; ++x)
        {
          V c{};
          if (level == 0)
          {
            for (int j = 0; j < 4; ++j)
            {
              for (int i = 0; i < 4; ++i)
              {
                c = c +
                    Studio(Direction(face, 2 * (x + (i + .5) / 4) / size - 1,
                                     2 * (y + (j + .5) / 4) / size - 1)) *
                        (1. / 16);
              }
            }
          }
          else
          {
            c = Integrate(Direction(face, 2 * (x + .5) / size - 1,
                                    2 * (y + .5) / size - 1),
                          level / 4., false);
          }
          for (auto channel : c)
          {
            std::printf("%d,", static_cast<int>(std::lround(
                                   std::clamp(channel / 6., 0., 1.) * 255)));
          }
        }
        std::putchar('\n');
      }
    }
  }
  std::puts("};");
}
