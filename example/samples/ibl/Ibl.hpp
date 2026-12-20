#pragma once

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <usoralis/Renderer.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace samples::ibl
{
using namespace usoralis;
constexpr int Levels = 5;

/// @brief 主軸から面を選び、面内の座標を[-1, 1]に求める。
struct CubeAddress
{
  int face;
  Vec2 uv;
};

inline CubeAddress FaceAddress(Vec3 d)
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

inline Vec3 FaceDirection(int face, Vec2 uv)
{
  const Vec3 Directions[] = {{1, -uv.y, -uv.x}, {-1, -uv.y, uv.x},
                             {uv.x, 1, uv.y},   {uv.x, -1, -uv.y},
                             {uv.x, -uv.y, 1},  {-uv.x, -uv.y, -1}};
  return glm::normalize(Directions[face]);
}

/// @brief 6面の環境マップと、粗さごとに拡散した簡易反射マップ。
template <int FaceSize>
struct EnvironmentMap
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
    const int X = static_cast<int>(Texel.x), Y = static_cast<int>(Texel.y);
    const Vec2 T = Texel - Vec2{X, Y};
    const int X1 = std::min(X + 1, FaceSize - 1);
    const int Y1 = std::min(Y + 1, FaceSize - 1);
    const auto& texels = faces[face];
    const Vec3 Top =
        glm::mix(texels[Y * FaceSize + X], texels[Y * FaceSize + X1], T.x);
    const Vec3 Bottom =
        glm::mix(texels[Y1 * FaceSize + X], texels[Y1 * FaceSize + X1], T.x);
    return glm::mix(Top, Bottom, T.y);
  }

  /// @brief 環境マップを事前計算する。格納領域は呼び出し側が所有する。
  void Bake();

  Vec3 Reflection(Vec3 direction, float roughness) const
  {
    const float Level = roughness * (Levels - 1);
    const auto Lo = static_cast<int>(Level);
    const int Hi = std::min(Lo + 1, Levels - 1);
    return glm::mix(Sample(maps[Lo], direction), Sample(maps[Hi], direction),
                    Level - Lo);
  }
};

using Environment = EnvironmentMap<32>;
using CompactEnvironment = EnvironmentMap<16>;

inline Color Tonemap(Vec3 linear)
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
  float aspect;
};
template <class EnvironmentType>
struct MaterialFor
{
  const EnvironmentType* env;
  Vec3 baseColor;
  float roughness;
  float metalness;
};

using Material = MaterialFor<Environment>;

inline SphereOut SphereVertex(const SphereIn& in, const Transform& transform)
{
  const Vec2 XY = transform.center + Vec2{in.normal} * transform.radius;
  return {{XY.x * transform.aspect, XY.y, in.normal.z * .28f, 1}, in.normal};
}

/// @brief 法線と反射方向から環境の拡散・鏡面成分を読む。
template <class EnvironmentType>
inline Color ShadeSphere(const SurfaceIn& in,
                         const MaterialFor<EnvironmentType>& material)
{
  const Vec3 N = glm::normalize(in.normal);
  constexpr Vec3 ToEye{0, 0, -1};
  const Vec3 Reflection = glm::reflect(-ToEye, N);
  const float NoV = std::max(0.0f, glm::dot(N, ToEye));
  const Vec3 F0 = glm::mix(Vec3{.04f}, material.baseColor, material.metalness);
  const Vec3 Fresnel = F0 + (Vec3{1} - F0) * std::pow(1 - NoV, 5.0f);
  const Vec3 Diffuse = EnvironmentType::Sample(material.env->irradiance, N);
  const Vec3 Specular =
      material.env->Reflection(Reflection, material.roughness);
  return Tonemap(Diffuse * material.baseColor * (1 - material.metalness) *
                     (Vec3{1} - Fresnel) +
                 Specular * Fresnel);
}

inline Color SpherePixel(const SurfaceIn& in, const Material& material)
{
  return ShadeSphere(in, material);
}

/// @brief アプリ側が組み立てて保持する球メッシュ。
struct SphereGeometry
{
  static constexpr int Rings = 28;
  static constexpr int Segments = 48;
  Vec3 positions[(Rings + 1) * Segments];
  uint16_t indices[Rings * Segments * 6];
  void Build();
};

/// @brief 検査に先立ってビューの最終行まで書けることを確認する。
template <class Pixel>
bool HasSpace(BufferView<Pixel> target)
{
  if (target.width <= 0 || target.height <= 0)
  {
    return false;
  }
  const auto width = static_cast<size_t>(target.width);
  return target.stride >= width && target.pixels.size() >= width &&
         static_cast<size_t>(target.height - 1) <=
             (target.pixels.size() - width) / target.stride;
}

/// @brief
/// 呼び出し側のPS・対象ビューにIBLの材質球を描く。深度クリアは呼び出し側。
template <class EnvironmentType, class Pixel, class Encode, class Shader>
bool RenderScene(const EnvironmentType& env, const SphereGeometry& geometry,
                 RenderContext& context, BufferView<Pixel> target,
                 const DepthBufferView& depthTarget, Encode encode,
                 Shader shader)
{
  if (!HasSpace(target) || target.width != depthTarget.width ||
      target.height != depthTarget.height)
  {
    return false;
  }
  const int Width = target.width, Height = target.height;
  for (int y = 0; y < Height; ++y)
  {
    for (int x = 0; x < Width; ++x)
    {
      const Vec2 Uv{(2.0f * x - Width) / Height, 1 - 2.0f * y / Height};
      const Vec3 Direction = glm::normalize(Vec3{Uv.x * .35f, Uv.y * .35f, 1});
      target.pixels[y * target.stride + x] = encode(
          Tonemap(.13f * EnvironmentType::Sample(env.maps[0], Direction)));
    }
  }
  const Stream Streams[] = {SoA("normal", geometry.positions)};
  const Mesh Geometry{Streams, geometry.indices, std::size(geometry.positions)};
  const float Aspect = float(Height) / Width;
  constexpr auto Vs = MakeVertexShader<SphereVertex>();
  Transform placed[] = {
      {{-1.21f, .27f}, .35f, Aspect}, {{-.40f, .27f}, .35f, Aspect},
      {{.40f, .27f}, .35f, Aspect},   {{1.21f, .27f}, .35f, Aspect},
      {{-.45f, -.52f}, .26f, Aspect}, {{.45f, -.52f}, .26f, Aspect}};
  const Vec3 Silver{.9f, .92f, .96f};
  // 横幅が狭い画面でも粗さ比較の球をすべて残す。
  const float Fit = std::min(1.0f, 1.0f / (1.6f * Aspect));
  for (auto& placement : placed)
  {
    placement.center.x *= Fit;
    placement.radius *= Fit;
  }
  const MaterialFor<EnvironmentType> Materials[] = {
      {&env, Silver, .05f, 1},          {&env, Silver, .3f, 1},
      {&env, Silver, .6f, 1},           {&env, Silver, .95f, 1},
      {&env, {1, .45f, .15f}, .35f, 1}, {&env, {.05f, .48f, .7f}, .7f, 0}};
  Pipeline pipeline;
  MeshBinding binding;
  if (PreparePipeline(pipeline, Vs(placed[0]), shader(Materials[0])) !=
          DrawResult::Success ||
      BindMesh(binding, pipeline, Geometry) != DrawResult::Success)
  {
    return false;
  }

  for (std::size_t i = 0; i < std::size(placed); ++i)
  {
    if (Draw(context, pipeline, binding, Vs(placed[i]), shader(Materials[i]),
             target, &depthTarget) != DrawResult::Success)
    {
      return false;
    }
  }
  return true;
}

/// @brief 6面のキューブマップを3×2のビューに可視化する。
template <class Pixel, class Encode>
bool VisualizeEnvironment(const Environment& env, BufferView<Pixel> target,
                          Encode encode)
{
  if (!HasSpace(target) || target.width % 3 || target.height % 2 ||
      target.width / 3 != target.height / 2)
  {
    return false;
  }
  const int Tile = target.width / 3;
  for (int face = 0; face < 6; ++face)
  {
    for (int y = 0; y < Tile; ++y)
    {
      for (int x = 0; x < Tile; ++x)
      {
        const Vec2 Uv = 2.0f * (Vec2{x, y} + .5f) / float(Tile) - 1.0f;
        const Vec3 Direction = FaceDirection(face, Uv);
        target.pixels[(face / 3 * Tile + y) * target.stride + face % 3 * Tile +
                      x] =
            encode(Tonemap(Environment::Sample(env.maps[0], Direction)));
      }
    }
  }
  return true;
}
}  // namespace samples::ibl
