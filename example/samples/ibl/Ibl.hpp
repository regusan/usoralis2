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

/// @brief 焼き込み済みの拡散照度。法線の符号で各軸の片側だけを選ぶ。
extern const std::array<Vec3, 6> AmbientCube;
inline Vec3 DiffuseLight(Vec3 unitNormal)
{
  const Vec3 weights = unitNormal * unitNormal;
  return AmbientCube[unitNormal.x < 0 ? 1 : 0] * weights.x +
         AmbientCube[unitNormal.y < 0 ? 3 : 2] * weights.y +
         AmbientCube[unitNormal.z < 0 ? 5 : 4] * weights.z;
}

/// @brief 指定した粗さの事前フィルタ済みキューブを1回バイリニア参照する。
Vec3 Reflection(Vec3 direction, int level);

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
struct Material
{
  Vec3 baseColor;
  int reflectionLevel;
  float metalness;
};

inline SphereOut SphereVertex(const SphereIn& in, const Transform& transform)
{
  const Vec2 XY = transform.center + Vec2{in.normal} * transform.radius;
  return {{XY.x * transform.aspect, XY.y, in.normal.z * .28f, 1}, in.normal};
}

/// @brief 拡散はAmbient Cubeの3項和、鏡面だけをキューブから読む。
inline Color SpherePixel(const SurfaceIn& in, const Material& material)
{
  const Vec3 n = glm::normalize(in.normal);
  constexpr Vec3 ToEye{0, 0, -1};
  const Vec3 reflected = glm::reflect(-ToEye, n);
  const float grazing = 1 - std::clamp(glm::dot(n, ToEye), 0.0f, 1.0f);
  const float squared = grazing * grazing;
  const Vec3 f0 = glm::mix(Vec3{.04f}, material.baseColor, material.metalness);
  const Vec3 fresnel = f0 + (Vec3{1} - f0) * (squared * squared * grazing);
  const Vec3 diffuse =
      DiffuseLight(n) * material.baseColor * (1 - material.metalness);
  return Tonemap(diffuse * (Vec3{1} - fresnel) +
                 Reflection(reflected, material.reflectionLevel) * fresnel);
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
template <class Pixel, class Encode, class Shader>
bool RenderScene(const SphereGeometry& geometry, RenderContext& context,
                 BufferView<Pixel> target, const DepthBufferView& depthTarget,
                 Encode encode, Shader shader)
{
  if (!HasSpace(target) || target.width != depthTarget.width ||
      target.height != depthTarget.height)
  {
    return false;
  }
  const int Width = target.width, Height = target.height;
  const Stream Streams[] = {SoA("normal", geometry.positions)};
  const Mesh Geometry{Streams, geometry.indices, std::size(geometry.positions)};
  const float Aspect = float(Height) / Width;
  constexpr auto Vs = MakeVertexShader<SphereVertex>();
  // 上段: 同じ銀の鏡面→サテン→粗面。下段: 銅、青磁、漆のような暗色樹脂。
  Transform placed[] = {
      {{-1.02f, .52f}, .38f, Aspect}, {{0, .52f}, .38f, Aspect},
      {{1.02f, .52f}, .38f, Aspect},  {{-1.02f, -.46f}, .38f, Aspect},
      {{0, -.46f}, .38f, Aspect},     {{1.02f, -.46f}, .38f, Aspect}};
  const float fit = std::min(1.0f, 1.0f / (1.5f * Aspect));
  for (auto& placement : placed)
  {
    placement.center.x *= fit;
    placement.radius *= fit;
  }
  const Vec3 silver{.9f, .92f, .96f};
  const Material Materials[] = {{silver, 0, 1},
                                {silver, 2, 1},
                                {silver, 4, 1},
                                {{.96f, .41f, .18f}, 1, 1},
                                {{.095f, .62f, .49f}, 1, 0},
                                {{.12f, .025f, .016f}, 0, 0}};
  // 無地の撮影台。背景の描画にも環境テクスチャは読まない。
  for (int y = 0; y < Height; ++y)
  {
    const float v = (y + .5f) / Height;
    const Vec3 row =
        glm::mix(Vec3{.075f, .100f, .115f}, Vec3{.26f, .235f, .196f}, v);
    const auto pixel = encode(Tonemap(row));
    std::fill_n(target.pixels.begin() + y * target.stride, Width, pixel);
  }
  // 楕円の接地影だけを局所的に重ねて材質球を撮影台に置く。
  for (const auto& placement : placed)
  {
    const float cx = Width * .5f + placement.center.x * Height * .5f;
    const float cy =
        (.5f - (placement.center.y - .96f * placement.radius) * .5f) * Height;
    const float rx = placement.radius * Height * .57f,
                ry = std::max(1.0f, rx * .15f);
    for (int y = std::max(0, static_cast<int>(cy - ry));
         y < Height && y < cy + ry; ++y)
    {
      const float dy = (y + .5f - cy) / ry;
      const Vec3 row = glm::mix(Vec3{.075f, .100f, .115f},
                                Vec3{.26f, .235f, .196f}, (y + .5f) / Height);
      for (int x = std::max(0, static_cast<int>(cx - rx));
           x < Width && x < cx + rx; ++x)
      {
        const float dx = (x + .5f - cx) / rx;
        const float shadow = std::max(0.0f, 1 - dx * dx - dy * dy);
        target.pixels[y * target.stride + x] =
            encode(Tonemap(row * (1 - .74f * shadow * shadow)));
      }
    }
  }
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
bool VisualizeEnvironment(BufferView<Pixel> target, Encode encode)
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
                      x] = encode(Tonemap(Reflection(Direction, 0)));
      }
    }
  }
  return true;
}
}  // namespace samples::ibl
