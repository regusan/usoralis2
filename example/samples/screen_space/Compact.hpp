#pragma once

#include "ScreenSpace.hpp"

#include <glm/gtc/matrix_inverse.hpp>

namespace samples::screen_space::compact
{
inline constexpr int Extent = 128;
inline constexpr int Pixels = Extent * Extent;
inline constexpr uint16_t ClearDepth = std::numeric_limits<uint16_t>::max();

/// @brief 照明済みのRGB565、oct法線の2バイト、反射の有無を保持する。
struct Surface
{
  Rgb565 color{};
  std::array<uint8_t, 2> normal{};
  bool mirror = false;
};
static_assert(sizeof(Surface) == 6);

using Depth = std::array<uint16_t, Pixels>;
using Image = std::array<Rgb565, Pixels>;

/// @brief 画素当たり14バイト。位置はD16から復元し、履歴には色と深度だけを残す。
struct Buffers
{
  std::array<Surface, Pixels> surface;
  std::array<Depth, 2> depth;
  std::array<Image, 2> color;
};
static_assert(sizeof(Buffers) == Pixels * 14);

enum class View
{
  Base,
  AmbientOcclusion,
  Reflection,
  TemporalRaw,
  TemporalResolved,
};

struct Statistics
{
  size_t ambientPixels{}, reflectedPixels{}, accepted{}, rejected{}, blended{};
};

/// @brief 0〜1の線形色をRGB565の最も近い値に丸める。
inline Rgb565 Pack(Vec3 value)
{
  const auto C = glm::clamp(value, Vec3(0), Vec3(1));
  Rgb565 out;
  out.value =
      static_cast<uint16_t>((static_cast<unsigned>(C.r * 31 + .5f) << 11) |
                            (static_cast<unsigned>(C.g * 63 + .5f) << 5) |
                            static_cast<unsigned>(C.b * 31 + .5f));
  return out;
}

inline Vec3 Unpack(Rgb565 value)
{
  return Vec3((value.value >> 11) * (1.0f / 31),
              ((value.value >> 5) & 63) * (1.0f / 63),
              (value.value & 31) * (1.0f / 31));
}

inline Rgb565 DisplayColor(Rgb565 value)
{
  const auto C = Unpack(value);
  return Pack({std::sqrt(C.x), std::sqrt(C.y), std::sqrt(C.z)});
}

inline float Sign(float value)
{
  return value < 0 ? -1.0f : 1.0f;
}

/// @brief 折り返した八面体法線を8ビット×2で保持する。
inline std::array<uint8_t, 2> Encode(Vec3 n)
{
  n /= std::abs(n.x) + std::abs(n.y) + std::abs(n.z);
  const Vec2 Oct = n.z < 0 ? Vec2((1 - std::abs(n.y)) * Sign(n.x),
                                  (1 - std::abs(n.x)) * Sign(n.y))
                           : Vec2(n);
  const auto Bits = glm::clamp(Oct * .5f + .5f, Vec2(0), Vec2(1)) * 255.0f;
  return {static_cast<uint8_t>(Bits.x + .5f),
          static_cast<uint8_t>(Bits.y + .5f)};
}

inline Vec3 Decode(std::array<uint8_t, 2> value)
{
  const Vec2 Oct = Vec2(value[0], value[1]) * (2.0f / 255) - 1.0f;
  Vec3 n{Oct, 1 - std::abs(Oct.x) - std::abs(Oct.y)};
  const float Fold = std::max(0.0f, -n.z);
  n.x -= Sign(n.x) * Fold;
  n.y -= Sign(n.y) * Fold;
  return glm::normalize(n);
}

inline const Rgb565 Background = Pack({0.085f, 0.12f, 0.19f});

/// @brief 格納に使わないビュー空間位置をVS出力に作らない。
struct Varyings
{
  Vec4 clipPosition;
  Vec3 facing;
  Vec3 albedo;
  float reflectivity;
};

inline Varyings Vertex(const Input& in, const Camera& camera)
{
  auto clip = camera.projection * (camera.view * Vec4(in.point, 1));
  clip.x += clip.w * (2 * camera.jitter.x / Extent);
  clip.y -= clip.w * (2 * camera.jitter.y / Extent);
  return {clip, glm::mat3(camera.view) * in.normal, in.tint, in.mirror};
}

inline Surface Pixel(const Varyings& in, const Empty&)
{
  const auto Normal = glm::normalize(in.facing);
  constexpr Vec3 Sun{-0.4103647f, 0.7295372f, 0.5471529f};
  const auto Irradiance = .39f + .61f * std::max(0.0f, glm::dot(Sun, Normal));
  return {Pack(in.albedo * Irradiance), Encode(Normal), in.reflectivity > 0};
}

/// @brief 標準GLの透視投影。D16は[-1,1]のNDC zを65535段に量子化した値。
inline float ViewZ(uint16_t depth, const Camera& camera)
{
  const float NdcZ = depth * (2.0f / 65535) - 1;
  return -camera.projection[3][2] / (NdcZ + camera.projection[2][2]);
}

inline Vec3 Position(int x, int y, uint16_t depth, const Camera& camera)
{
  const auto Ndc =
      (Vec2(x + 0.5f, y + 0.5f) - camera.jitter) * (2.0f / Extent) - 1.0f;
  const float Z = ViewZ(depth, camera);
  return {-Z * Ndc.x / camera.projection[0][0],
          Z * Ndc.y / camera.projection[1][1], Z};
}

inline int Index(int x, int y)
{
  return y * Extent + x;
}

inline bool Inside(Vec2 at)
{
  return at.x >= 0 && at.y >= 0 && at.x < Extent && at.y < Extent;
}

/// @brief 近傍D16から地形の盛り上がりを見て接触部を暗くする。
inline float Visibility(int x, int y, Vec3 position, Vec3 normal,
                        const Depth& depth, const Camera& camera)
{
  constexpr int Offsets[][2] = {{-3, -2}, {2, -3}, {3, 2},  {-2, 3},
                                {-8, -5}, {5, -8}, {8, 5},  {-5, 8},
                                {0, -11}, {11, 0}, {0, 11}, {-11, 0}};
  float occlusion = 0;
  for (const auto& offset : Offsets)
  {
    const int X = x + offset[0], Y = y + offset[1];
    if (!Inside(Vec2(X, Y)) || depth[Index(X, Y)] == ClearDepth)
    {
      continue;
    }
    const auto Delta = Position(X, Y, depth[Index(X, Y)], camera) - position;
    const float Distance2 = glm::dot(Delta, Delta);
    constexpr float Radius = .95f;
    if (Distance2 > .000225f && Distance2 < Radius * Radius)
    {
      const float Distance = std::sqrt(Distance2);
      occlusion += std::max(0.0f, glm::dot(normal, Delta) / Distance - .08f) *
                   (1 - Distance / Radius);
    }
  }
  return 1 - std::min(.65f, occlusion * .28f);
}

/// @brief 反射方向を投影してD16と比較し、現在画面に見える面を探す。
inline Vec3 Reflect(Vec3 rgb, Vec3 position, Vec3 normal,
                    const Buffers& buffers, const Camera& camera,
                    Statistics& stats)
{
  const auto Step = glm::reflect(glm::normalize(position), normal) * .10f;
  auto probe = position + normal * .05f;
  bool wasInFront = false;
  for (int j = 0; j < 45; ++j)
  {
    probe += Step;
    if (probe.z >= -.1f)
    {
      break;
    }
    const auto At = Project(probe, camera);
    if (!Inside(At))
    {
      break;
    }
    const int I = Index(static_cast<int>(At.x), static_cast<int>(At.y));
    const auto Z = buffers.depth[0][I];
    if (Z == ClearDepth || buffers.surface[I].mirror)
    {
      wasInFront = true;
      continue;
    }
    const float Gap = ViewZ(Z, camera) - probe.z;
    if (wasInFront && Gap >= 0 && Gap < .23f)
    {
      const float Fade = std::min(
          1.0f, std::min({At.x, Extent - At.x, At.y, Extent - At.y}) / 10);
      ++stats.reflectedPixels;
      return glm::mix(rgb, Unpack(buffers.surface[I].color), .72f * Fade);
    }
    wasInFront = Gap < 0;
  }
  return rgb;
}

/// @brief 同一の深度面から無加工、SSAO、SSAO+SSRを順に生成する。
inline void Filter(const Buffers& buffers, const Camera& camera, View view,
                   Image& image, Statistics& stats)
{
  const auto& Depths = buffers.depth[0];
  for (int y = 0; y < Extent; ++y)
  {
    for (int x = 0; x < Extent; ++x)
    {
      const int I = Index(x, y);
      const auto& Surface = buffers.surface[I];
      const auto Z = Depths[I];
      image[I] = Surface.color;
      if (Z == ClearDepth || view == View::Base)
      {
        continue;
      }
      const auto P = Position(x, y, Z, camera);
      const auto N = Decode(Surface.normal);
      const auto V = Visibility(x, y, P, N, Depths, camera);
      auto rgb = Unpack(Surface.color) * V;
      if (view == View::AmbientOcclusion)
      {
        stats.ambientPixels += Pack(rgb).value != image[I].value;
      }
      if (view == View::Reflection && Surface.mirror)
      {
        rgb = Reflect(rgb, P, N, buffers, camera, stats);
      }
      image[I] = Pack(rgb);
    }
  }
}

/// @brief 深度が一致する履歴だけを再投影し、現在の近傍色へクランプする。
inline void Reproject(Buffers& buffers, size_t current, const Camera& camera,
                      const Camera& previous, Statistics& stats)
{
  const auto Old = current ^ 1;
  const auto CurrentToOld = previous.view * glm::affineInverse(camera.view);
  for (int y = 0; y < Extent; ++y)
  {
    for (int x = 0; x < Extent; ++x)
    {
      const int I = Index(x, y);
      const auto Raw = buffers.surface[I].color;
      buffers.color[current][I] = Raw;
      if (buffers.depth[current][I] == ClearDepth)
      {
        continue;
      }
      const auto P = Position(x, y, buffers.depth[current][I], camera);
      const auto OldP = Vec3(CurrentToOld * Vec4(P, 1));
      if (OldP.z >= -.1f)
      {
        ++stats.rejected;
        continue;
      }
      const auto At = Project(OldP, previous);
      if (!Inside(At))
      {
        ++stats.rejected;
        continue;
      }
      const int J = Index(static_cast<int>(At.x), static_cast<int>(At.y));
      const auto OldZ = buffers.depth[Old][J];
      if (OldZ == ClearDepth || std::abs(ViewZ(OldZ, previous) - OldP.z) > .09f)
      {
        ++stats.rejected;
        continue;
      }
      const auto Now = Unpack(Raw);
      auto lo = Now;
      auto hi = Now;
      for (int dy = -1; dy <= 1; ++dy)
      {
        for (int dx = -1; dx <= 1; ++dx)
        {
          const unsigned N = Index(std::clamp(x + dx, 0, Extent - 1),
                                   std::clamp(y + dy, 0, Extent - 1));
          const auto C = Unpack(buffers.surface[N].color);
          lo = glm::min(lo, C);
          hi = glm::max(hi, C);
        }
      }
      const auto Color = Pack(glm::mix(
          Now, glm::clamp(Unpack(buffers.color[Old][J]), lo, hi), .75f));
      buffers.color[current][I] = Color;
      ++stats.accepted;
      stats.blended += Color.value != Raw.value;
    }
  }
}

/// @brief 同じ小規模シーンを使い、比較用の5画面を呼び出し側へ渡す。
template <class Output>
bool Run(const Geometry& geometry, RenderContext& context, Buffers& buffers,
         Output&& output, Statistics& stats)
{
  Camera camera{
      glm::lookAt(Vec3(3.2f, 2.05f, 5.0f), Vec3(0, .65f, 0), Vec3(0, 1, 0)),
      glm::perspective(.86f, 1.0f, .1f, 20.0f),
      {0, 0},
      Extent,
      Extent};
  const Stream Streams[] = {
      SoA("point", geometry.points), SoA("normal", geometry.normals),
      SoA("tint", geometry.tints), SoA("mirror", geometry.mirrors)};
  const Mesh SceneMesh{
      Streams, std::span(geometry.indices).first(geometry.count), geometry.n};
  const Empty Uniform{};
  const auto Vs = MakeVertexShader<Vertex>()(camera);
  const auto Ps = MakePixelShader<Pixel>()(Uniform);
  Pipeline pipeline;
  MeshBinding binding;
  stats = {};
  if (PreparePipeline(pipeline, Vs, Ps) != DrawResult::Success ||
      BindMesh(binding, pipeline, SceneMesh) != DrawResult::Success)
  {
    return false;
  }

  const auto Render = [&](size_t current)
  {
    buffers.surface.fill({Background, {}, false});
    auto& depth = buffers.depth[current];
    depth.fill(ClearDepth);
    const DepthBufferView Z{depth, Extent, Extent, Extent};
    return Draw(context, pipeline, binding, Vs, Ps,
                BufferView{buffers.surface, Extent, Extent, Extent},
                &Z) == DrawResult::Success;
  };
  if (!Render(0))
  {
    return false;
  }
  for (const auto Mode : {View::Base, View::AmbientOcclusion, View::Reflection})
  {
    Filter(buffers, camera, Mode, buffers.color[0], stats);
    output(Mode, buffers.color[0]);
  }

  constexpr Vec2 Jitter[] = {{-.375f, -.125f}, {.125f, -.375f}, {-.125f, .375f},
                             {.375f, .125f},   {-.375f, .375f}, {.375f, -.375f},
                             {-.125f, -.125f}, {.125f, .125f}};
  auto previous = camera;
  constexpr size_t Frames = 12;
  for (size_t frame = 0; frame < Frames; ++frame)
  {
    const auto Shift =
        Vec3((static_cast<float>(frame) - Frames + 1) * .04f, 0, 0);
    camera.view = glm::lookAt(Vec3(3.2f, 2.05f, 5.0f) + Shift,
                              Vec3(0, .65f, 0) + Shift, Vec3(0, 1, 0));
    camera.jitter = Jitter[frame % std::size(Jitter)];
    const size_t Current = frame % 2;
    if (!Render(Current))
    {
      return false;
    }
    if (frame == 0)
    {
      for (int i = 0; i < Pixels; ++i)
      {
        buffers.color[Current][i] = buffers.surface[i].color;
      }
    }
    else
    {
      Reproject(buffers, Current, camera, previous, stats);
    }
    previous = camera;
  }

  constexpr size_t Last = (Frames - 1) % 2;
  auto& raw = buffers.color[Last ^ 1];
  for (int i = 0; i < Pixels; ++i)
  {
    raw[i] = buffers.surface[i].color;
  }
  output(View::TemporalRaw, raw);
  output(View::TemporalResolved, buffers.color[Last]);
  return true;
}
}  // namespace samples::screen_space::compact
