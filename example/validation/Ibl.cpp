#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <usoralis/Renderer.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numbers>
#include <vector>

#include "BmpWriter.hpp"

namespace app_ibl
{
using namespace usoralis;

constexpr int Width = 640, Height = 360;
constexpr int FaceSize = 32, Levels = 5;
constexpr float Pi = std::numbers::pi_v<float>;

/// @brief 主軸から面を選び、面内の座標を[-1, 1]に求める。
struct CubeAddress
{
  int face;
  Vec2 uv;
};

CubeAddress FaceAddress(Vec3 d)
{
  const Vec3 A = glm::abs(d);
  if (A.x >= A.y && A.x >= A.z)
  {
    return d.x >= 0 ? CubeAddress{0, {-d.z / A.x, -d.y / A.x}}
                    : CubeAddress{1, {d.z / A.x, -d.y / A.x}};
  }
  if (A.y >= A.z)
  {
    return d.y >= 0 ? CubeAddress{2, {d.x / A.y, d.z / A.y}}
                    : CubeAddress{3, {d.x / A.y, -d.z / A.y}};
  }
  return d.z >= 0 ? CubeAddress{4, {d.x / A.z, -d.y / A.z}}
                  : CubeAddress{5, {-d.x / A.z, -d.y / A.z}};
}

Vec3 FaceDirection(int face, Vec2 uv)
{
  const Vec3 Directions[] = {{1, -uv.y, -uv.x}, {-1, -uv.y, uv.x},
                             {uv.x, 1, uv.y},   {uv.x, -1, -uv.y},
                             {uv.x, -uv.y, 1},  {-uv.x, -uv.y, -1}};
  return glm::normalize(Directions[face]);
}

/// @brief HDRのスタジオ環境。暖色窓、寒色パネル、床をアセットなしで作る。
Vec3 Studio(Vec3 d)
{
  const float Sky = std::clamp(d.y * 2 + .15f, 0.0f, 1.0f);
  const Vec3 WarmDirection = glm::normalize(Vec3{-.56f, .48f, -.68f});
  const Vec3 CoolDirection = glm::normalize(Vec3{.65f, .28f, -.68f});
  const float Warm = std::max(glm::dot(WarmDirection, d), 0.0f);
  const float Cool = std::max(glm::dot(CoolDirection, d), 0.0f);
  return glm::mix(Vec3{.025f, .036f, .057f}, Vec3{.21f, .34f, .56f}, Sky) +
         Vec3{7.0f, 4.2f, 1.55f} * std::pow(Warm, 100.0f) +
         Vec3{.6f, 2.0f, 4.6f} * std::pow(Cool, 45.0f);
}

/// @brief 6面の環境マップと、粗さごとに拡散した簡易反射マップ。
struct Environment
{
  using Face = std::array<Vec3, FaceSize * FaceSize>;
  std::array<std::array<Face, 6>, Levels> maps;
  std::array<Face, 6> irradiance;

  /// @brief 面内でバイリニア補間する。境界では同じ面の端を使う。
  static Vec3 Sample(const std::array<Face, 6>& faces, Vec3 direction)
  {
    const auto [face, uv] = FaceAddress(direction);
    const Vec2 Texel =
        glm::clamp((uv * .5f + .5f) * static_cast<float>(FaceSize) - .5f,
                   Vec2{0}, Vec2{FaceSize - 1});
    const int x = static_cast<int>(Texel.x), y = static_cast<int>(Texel.y);
    const Vec2 T = Texel - Vec2{x, y};
    const int X1 = std::min(x + 1, FaceSize - 1);
    const int Y1 = std::min(y + 1, FaceSize - 1);
    const auto& texels = faces[face];
    const Vec3 Top =
        glm::mix(texels[y * FaceSize + x], texels[y * FaceSize + X1], T.x);
    const Vec3 Bottom =
        glm::mix(texels[Y1 * FaceSize + x], texels[Y1 * FaceSize + X1], T.x);
    return glm::mix(Top, Bottom, T.y);
  }

  void Bake()
  {
    constexpr int Samples = 384;
    constexpr float GoldenAngle = 2.39996323f;
    for (int face = 0; face < 6; ++face)
    {
      for (int y = 0; y < FaceSize; ++y)
      {
        for (int x = 0; x < FaceSize; ++x)
        {
          const Vec2 Uv = 2.0f * (Vec2{x, y} + .5f) / float(FaceSize) - 1.0f;
          maps[0][face][y * FaceSize + x] = Studio(FaceDirection(face, Uv));
        }
      }
    }
    for (int face = 0; face < 6; ++face)
    {
      for (int y = 0; y < FaceSize; ++y)
      {
        for (int x = 0; x < FaceSize; ++x)
        {
          const Vec2 Uv = 2.0f * (Vec2{x, y} + .5f) / float(FaceSize) - 1.0f;
          const Vec3 N = FaceDirection(face, Uv);
          const Vec3 T = glm::normalize(glm::cross(
              std::abs(N.y) > .95f ? Vec3{1, 0, 0} : Vec3{0, 1, 0}, N));
          const Vec3 B = glm::cross(N, T);
          std::array<Vec3, Levels> sums{};
          sums.fill(Vec3{0});
          Vec3 diffuse{0};
          for (int i = 0; i < Samples; ++i)
          {
            const float U = (i + .5f) / Samples;
            const float Phi = i * GoldenAngle;
            const Vec3 Radial = std::cos(Phi) * T + std::sin(Phi) * B;
            // コサイン重み付き半球。平均入射光として扱い、簡易Lambertに使う。
            diffuse +=
                Sample(maps[0], std::sqrt(1 - U) * N + std::sqrt(U) * Radial);
            for (int level = 1; level < Levels; ++level)
            {
              const float R = float(level) / (Levels - 1);
              const float Z = 1 - U * R * R * .9f;
              sums[level] +=
                  Sample(maps[0], Z * N + std::sqrt(1 - Z * Z) * Radial);
            }
          }
          irradiance[face][y * FaceSize + x] = diffuse / float(Samples);
          for (int level = 1; level < Levels; ++level)
          {
            maps[level][face][y * FaceSize + x] = sums[level] / float(Samples);
          }
        }
      }
    }
  }

  Vec3 Reflection(Vec3 direction, float roughness) const
  {
    const float Level = roughness * (Levels - 1);
    const auto Lo = static_cast<int>(Level);
    const int Hi = std::min(Lo + 1, Levels - 1);
    return glm::mix(Sample(maps[Lo], direction), Sample(maps[Hi], direction),
                    Level - Lo);
  }
};

Color Tonemap(Vec3 linear)
{
  const Vec3 Mapped = linear / (Vec3{1} + linear);
  const Vec3 Encoded = glm::sqrt(glm::clamp(Mapped, Vec3{0}, Vec3{1}));
  return {static_cast<uint8_t>(Encoded.r * 255),
          static_cast<uint8_t>(Encoded.g * 255),
          static_cast<uint8_t>(Encoded.b * 255)};
}

struct SphereIn
{
  Vec3 normal;
};
struct SphereOut
{
  Vec4 clipPosition;
  Vec3 normal;
};
struct SurfaceIn
{
  USORALIS_INTERPOLATION(NoPerspective) Vec3 normal;
};
struct Transform
{
  Vec2 center;
  float radius;
};
struct Material
{
  const Environment* env;
  Vec3 baseColor;
  float roughness;
  float metalness;
};

SphereOut SphereVertex(const SphereIn& in, const Transform& transform)
{
  constexpr float Aspect = float(Height) / Width;
  const Vec2 XY = transform.center + Vec2{in.normal} * transform.radius;
  return {{XY.x * Aspect, XY.y, in.normal.z * .28f, 1}, in.normal};
}

/// @brief 法線と反射方向から環境の拡散・鏡面成分を読む。
Color SpherePixel(const SurfaceIn& in, const Material& material)
{
  const Vec3 N = glm::normalize(in.normal);
  constexpr Vec3 ToEye{0, 0, -1};
  const Vec3 Reflection = glm::reflect(-ToEye, N);
  const float NoV = std::max(0.0f, glm::dot(N, ToEye));
  const Vec3 F0 = glm::mix(Vec3{.04f}, material.baseColor, material.metalness);
  const Vec3 Fresnel = F0 + (Vec3{1} - F0) * std::pow(1 - NoV, 5.0f);
  const Vec3 Diffuse = Environment::Sample(material.env->irradiance, N);
  const Vec3 Specular =
      material.env->Reflection(Reflection, material.roughness);
  return Tonemap(Diffuse * material.baseColor * (1 - material.metalness) *
                     (Vec3{1} - Fresnel) +
                 Specular * Fresnel);
}

template <std::size_t N>
bool Save(const char* path, const std::array<Color, N>& pixels, int width,
          int height)
{
  std::vector<example::Rgb8> out;
  out.reserve(pixels.size());
  for (const auto& pixel : pixels)
  {
    out.push_back({pixel.r, pixel.g, pixel.b});
  }
  return example::WriteBmp24(path, out, width, height).has_value();
}

bool RenderScene(const Environment& env)
{
  constexpr int Rings = 28, Segments = 48;
  Vec3 positions[(Rings + 1) * Segments];
  uint16_t indices[Rings * Segments * 6];
  static std::array<Color, Width * Height> color;
  static std::array<uint16_t, Width * Height> depth;
  for (int y = 0; y < Height; ++y)
  {
    for (int x = 0; x < Width; ++x)
    {
      const Vec2 Uv{(2.0f * x - Width) / Height, 1 - 2.0f * y / Height};
      const Vec3 Direction = glm::normalize(Vec3{Uv.x * .35f, Uv.y * .35f, 1});
      color[y * Width + x] =
          Tonemap(.13f * Environment::Sample(env.maps[0], Direction));
    }
  }
  depth.fill(0xffff);
  for (int ring = 0; ring <= Rings; ++ring)
  {
    const float Theta = Pi * ring / Rings;
    for (int segment = 0; segment < Segments; ++segment)
    {
      const float Phi = 2 * Pi * segment / Segments;
      positions[ring * Segments + segment] = {std::sin(Theta) * std::cos(Phi),
                                              std::cos(Theta),
                                              std::sin(Theta) * std::sin(Phi)};
    }
  }
  int count = 0;
  for (uint16_t r = 0; r < Rings; ++r)
  {
    for (uint16_t s = 0; s < Segments; ++s)
    {
      const uint16_t A = r * Segments + s;
      const uint16_t B = r * Segments + ((s + 1) % Segments);
      for (const uint16_t Id : {A, B, static_cast<uint16_t>(A + Segments), B,
                                static_cast<uint16_t>(B + Segments),
                                static_cast<uint16_t>(A + Segments)})
      {
        indices[count++] = Id;
      }
    }
  }

  const Stream Streams[] = {SoA("normal", positions)};
  const Mesh Geometry{Streams, indices, std::size(positions)};
  static RenderStorage<4096, 16> scratch;
  auto context = scratch.Context();
  const BufferView Target{color, Width, Height, Width};
  const DepthBufferView DepthTarget{depth, Width, Height, Width};
  constexpr auto Vs = MakeVertexShader<SphereVertex>();
  constexpr auto Ps = MakePixelShader<SpherePixel>();
  const Transform Placed[] = {{{-1.21f, .27f}, .35f}, {{-.40f, .27f}, .35f},
                              {{.40f, .27f}, .35f},   {{1.21f, .27f}, .35f},
                              {{-.45f, -.52f}, .26f}, {{.45f, -.52f}, .26f}};
  const Vec3 Silver{.9f, .92f, .96f};
  const Material Materials[] = {
      {&env, Silver, .05f, 1},          {&env, Silver, .3f, 1},
      {&env, Silver, .6f, 1},           {&env, Silver, .95f, 1},
      {&env, {1, .45f, .15f}, .35f, 1}, {&env, {.05f, .48f, .7f}, .7f, 0}};
  Pipeline pipeline;
  MeshBinding binding;
  if (PreparePipeline(pipeline, Vs(Placed[0]), Ps(Materials[0])) !=
          DrawResult::Success ||
      BindMesh(binding, pipeline, Geometry) != DrawResult::Success)
  {
    return false;
  }

  for (std::size_t i = 0; i < std::size(Placed); ++i)
  {
    if (Draw(context, pipeline, binding, Vs(Placed[i]), Ps(Materials[i]),
             Target, &DepthTarget) != DrawResult::Success)
    {
      return false;
    }
  }
  return Save("ibl.bmp", color, Width, Height);
}

bool VisualizeEnvironment(const Environment& env)
{
  constexpr int Tile = 96, W = 3 * Tile, H = 2 * Tile;
  static std::array<Color, W * H> pixels;
  for (int face = 0; face < 6; ++face)
  {
    for (int y = 0; y < Tile; ++y)
    {
      for (int x = 0; x < Tile; ++x)
      {
        const Vec2 Uv = 2.0f * (Vec2{x, y} + .5f) / float(Tile) - 1.0f;
        const Vec3 Direction = FaceDirection(face, Uv);
        pixels[(face / 3 * Tile + y) * W + face % 3 * Tile + x] =
            Tonemap(Environment::Sample(env.maps[0], Direction));
      }
    }
  }
  return Save("ibl_cube_faces.bmp", pixels, W, H);
}
}  // namespace app_ibl

int main()
{
  static app_ibl::Environment environment;
  environment.Bake();
  if (!app_ibl::RenderScene(environment) ||
      !app_ibl::VisualizeEnvironment(environment))
  {
    std::fputs("描画またはBMP保存に失敗しました\n", stderr);
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
