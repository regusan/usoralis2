#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <limits>
#include <span>
#include <usoralis/Renderer.hpp>

namespace samples::screen_space
{
using namespace usoralis;
struct Input
{
  Vec3 point;
  Vec3 normal;
  Vec3 tint;
  float mirror;
};
struct Raster
{
  Vec4 clipPosition;
  Vec3 position;
  Vec3 facing;
  Vec3 albedo;
  float reflectivity;
};
struct Material
{
  Vec3 position{};
  Vec3 facing{};
  Vec3 albedo{};
  float reflectivity{};
};
struct Camera
{
  glm::mat4 view;
  glm::mat4 projection;
  Vec2 jitter;
  int width;
  int height;
};
struct Empty
{
};

inline Raster Vertex(const Input& in, const Camera& camera)
{
  const auto View = camera.view * Vec4(in.point, 1);
  auto clip = camera.projection * View;
  clip.x += clip.w * (2 * camera.jitter.x / camera.width);
  clip.y -= clip.w * (2 * camera.jitter.y / camera.height);
  return {clip, Vec3(View), glm::mat3(camera.view) * in.normal, in.tint,
          in.mirror};
}

inline Material Pixel(const Raster& in, const Empty&)
{
  return {in.position, glm::normalize(in.facing), in.albedo, in.reflectivity};
}

struct Geometry
{
  Vec3 points[64]{}, normals[64]{}, tints[64]{};
  float mirrors[64]{};
  std::array<uint16_t, 96> indices;
  size_t n = 0, count = 0;

  void Quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 rgb, float m = 0);
  void Box(Vec3 a, Vec3 b, Vec3 c);
};

/// @brief 検証用の床・壁・箱を準備する。
Geometry MakeGeometry();

/// @brief アプリが用意する連続行の作業面。各spanは重ならない。
struct Workspace
{
  std::span<Material> current, previous;
  std::span<Vec3> raw, history, resolved;
  std::span<uint16_t> depth;
};

/// @brief 各処理の結果。保存形式やファイル名は出力側が決める。
enum class Stage
{
  Base,
  AmbientOcclusion,
  Reflection,
  Temporal,
  MovingRaw,
  MovingResolved
};

/// @brief 再投影した履歴の採用・棄却数。
struct Statistics
{
  size_t accepted{}, rejected{};
};

inline bool Render(const Geometry& geometry, const Camera& camera,
                   RenderContext& context, std::span<Material> result,
                   std::span<uint16_t> depths)
{
  const Stream Streams[] = {
      SoA("point", geometry.points), SoA("normal", geometry.normals),
      SoA("tint", geometry.tints), SoA("mirror", geometry.mirrors)};
  const Mesh Mesh{Streams, std::span(geometry.indices).first(geometry.count),
                  geometry.n};
  auto vs = MakeVertexShader<Vertex>()(camera);
  const Empty Empty{};
  auto ps = MakePixelShader<Pixel>()(Empty);
  Pipeline pipeline;
  MeshBinding binding;

  std::ranges::fill(result, Material{});
  std::ranges::fill(depths, uint16_t{65535});
  const int Width = camera.width, Height = camera.height;
  const auto Stride = static_cast<size_t>(Width);
  const DepthBufferView Depth{depths, Width, Height, Stride};
  return PreparePipeline(pipeline, vs, ps) == DrawResult::Success &&
         BindMesh(binding, pipeline, Mesh) == DrawResult::Success &&
         Draw(context, pipeline, binding, vs, ps,
              BufferView<Material>{result, Width, Height, Stride},
              &Depth) == DrawResult::Success;
}

inline Vec2 Project(Vec3 p, const Camera& camera)
{
  const auto Clip = camera.projection * Vec4(p, 1);
  return Vec2((Clip.x / Clip.w + 1) * camera.width / 2,
              (1 - Clip.y / Clip.w) * camera.height / 2) +
         camera.jitter;
}

inline const Material* Lookup(std::span<const Material> buffer, Vec2 p,
                              const Camera& camera)
{
  if (!(p.x >= 0 && p.x < camera.width && p.y >= 0 && p.y < camera.height))
  {
    return nullptr;
  }
  const auto& value =
      buffer[static_cast<int>(p.y) * camera.width + static_cast<int>(p.x)];
  return value.position.z < -0.01f ? &value : nullptr;
}

inline Vec3 Shade(const Material& m)
{
  const auto Sun = glm::normalize(Vec3(-0.45f, 0.8f, 0.6f));
  return m.albedo * (0.39f + 0.61f * std::max(0.0f, glm::dot(Sun, m.facing)));
}

inline void Filter(std::span<const Material> buffer, const Camera& camera,
                   bool ao, bool ssr, std::span<Vec3> result)
{
  const int Width = camera.width, Height = camera.height;
  std::ranges::fill(result, Vec3{0.085f, 0.12f, 0.19f});
  for (int y = 0; y < Height; ++y)
  {
    for (int x = 0; x < Width; ++x)
    {
      const size_t I = y * Width + x;
      const auto& m = buffer[I];
      if (m.position.z >= -0.01f)
      {
        continue;
      }
      auto rgb = Shade(m);
      if (ao)
      {
        float amount = 0;
        for (int j = 1; j <= 48; ++j)
        {
          const float Angle = j * 2.39996323f;
          const float R = 25 * std::sqrt(j / 48.0f);
          const auto* s = Lookup(buffer,
                                 Vec2(x + 0.5f, y + 0.5f) +
                                     R * Vec2(std::cos(Angle), std::sin(Angle)),
                                 camera);
          if (!s)
          {
            continue;
          }
          const auto Delta = s->position - m.position;
          const float Distance = glm::length(Delta);
          if (Distance > 0.015f && Distance < 0.75f)
          {
            amount +=
                std::max(0.0f, glm::dot(m.facing, Delta) / Distance - 0.07f) *
                (1 - Distance / 0.75f);
          }
        }
        rgb *= 1 - std::min(0.63f, amount / 10.0f);
      }
      if (ssr && m.reflectivity > 0)
      {
        const auto Direction =
            glm::reflect(glm::normalize(m.position), m.facing);
        bool wasInFront = false;
        for (int j = 1; j <= 130; ++j)
        {
          const auto Probe =
              m.position + 0.025f * m.facing + Direction * (j * 0.035f);
          if (Probe.z > -0.1f)
          {
            break;
          }
          const auto Projected = Project(Probe, camera);
          if (Projected.x < 0 || Projected.x >= Width || Projected.y < 0 ||
              Projected.y >= Height)
          {
            break;
          }
          const auto* hit = Lookup(buffer, Projected, camera);
          if (!hit || hit->reflectivity > 0)
          {
            wasInFront = true;
            continue;
          }
          const float Gap = hit->position.z - Probe.z;
          if (wasInFront && Gap >= 0 && Gap < 0.15f)
          {
            const float Fade =
                std::clamp(std::min({Projected.x, Width - Projected.x,
                                     Projected.y, Height - Projected.y}) /
                               21,
                           0.0f, 1.0f);
            rgb = glm::mix(rgb, Shade(*hit), m.reflectivity * Fade);
            break;
          }
          wasInFront = Gap < 0;
        }
      }
      result[I] = rgb;
    }
  }
}

/// @brief 現在の可視点を前フレームに再投影し、対応する履歴のみを混合する。
inline void Reproject(std::span<const Material> current,
                      std::span<const Material> previous, const Camera& camera,
                      const Camera& previousCamera, std::span<const Vec3> frame,
                      std::span<const Vec3> history, std::span<Vec3> resolved,
                      Statistics& stats)
{
  const int Width = camera.width, Height = camera.height;
  std::ranges::copy(frame, resolved.begin());
  const auto PreviousFromCurrent =
      previousCamera.view * glm::inverse(camera.view);
  for (size_t i = 0; i < current.size(); ++i)
  {
    const auto& m = current[i];
    if (m.position.z >= -0.01f)
    {
      continue;
    }
    const auto Pv = Vec3(PreviousFromCurrent * Vec4(m.position, 1));
    if (Pv.z >= -0.1f)
    {
      ++stats.rejected;
      continue;
    }
    const auto Xy = Project(Pv, previousCamera);
    const auto* surface = Lookup(previous, Xy, previousCamera);
    if (!surface || std::abs(surface->position.z - Pv.z) > 0.045f)
    {
      ++stats.rejected;
      continue;
    }
    const int X = static_cast<int>(Xy.x), Y = static_cast<int>(Xy.y);
    Vec3 low = frame[i], high = frame[i];
    const int Cx = static_cast<int>(i % Width),
              Cy = static_cast<int>(i / Width);
    for (int dy = -1; dy <= 1; ++dy)
    {
      for (int dx = -1; dx <= 1; ++dx)
      {
        const int Sx = std::clamp(Cx + dx, 0, Width - 1);
        const int Sy = std::clamp(Cy + dy, 0, Height - 1);
        low = glm::min(low, frame[Sy * Width + Sx]);
        high = glm::max(high, frame[Sy * Width + Sx]);
      }
    }
    resolved[i] =
        glm::mix(frame[i], glm::clamp(history[Y * Width + X], low, high), 0.8f);
    ++stats.accepted;
  }
}
/// @brief 入力シーンを6種類の結果に描画し、出力先を選んだ呼び出し側へ渡す。
template <class Output>
bool RenderSequence(const Geometry& geometry, int width, int height,
                    RenderContext& context, Workspace buffers, Output&& output,
                    Statistics& stats)
{
  if (width <= 0 || height <= 0 ||
      width > std::numeric_limits<int>::max() / height)
  {
    return false;
  }
  const auto Count = static_cast<size_t>(width) * height;
  if (buffers.current.size() != Count || buffers.previous.size() != Count ||
      buffers.raw.size() != Count || buffers.history.size() != Count ||
      buffers.resolved.size() != Count || buffers.depth.size() != Count)
  {
    return false;
  }
  auto [current, previous, raw, history, resolved, depth] = buffers;
  stats = {};
  Camera camera{
      glm::lookAt(Vec3(3.2f, 2.05f, 5.0f), Vec3(0, 0.65f, 0), Vec3(0, 1, 0)),
      glm::perspective(0.86f, float(width) / height, 0.1f, 20.0f),
      {0, 0},
      width,
      height};

  if (!Render(geometry, camera, context, current, depth))
  {
    return false;
  }
  Filter(current, camera, false, false, raw);
  output(Stage::Base, std::span<const Vec3>(raw));
  Filter(current, camera, true, false, raw);
  output(Stage::AmbientOcclusion, std::span<const Vec3>(raw));
  Filter(current, camera, true, true, raw);
  output(Stage::Reflection, std::span<const Vec3>(raw));

  std::ranges::fill(history, Vec3{0});
  const Vec2 Sequence[] = {{-.375f, -.125f}, {.125f, -.375f}, {-.125f, .375f},
                           {.375f, .125f},   {-.375f, .375f}, {.375f, -.375f},
                           {-.125f, -.125f}, {.125f, .125f}};
  for (const auto Jitter : Sequence)
  {
    camera.jitter = Jitter;
    if (!Render(geometry, camera, context, current, depth))
    {
      return false;
    }
    Filter(current, camera, false, false, raw);
    for (size_t i = 0; i < Count; ++i)
    {
      history[i] += raw[i] / float(std::size(Sequence));
    }
  }

  output(Stage::Temporal, std::span<const Vec3>(history));

  Camera previousCamera = camera;
  for (int frame = 0; frame < 24; ++frame)
  {
    const Vec3 Shift((frame - 23) * 0.012f, 0, 0);
    camera.view = glm::lookAt(Vec3(3.2f, 2.05f, 5.0f) + Shift,
                              Vec3(0, 0.65f, 0) + Shift, Vec3(0, 1, 0));
    camera.jitter = Sequence[frame % std::size(Sequence)];
    if (!Render(geometry, camera, context, current, depth))
    {
      return false;
    }
    Filter(current, camera, false, false, raw);
    if (frame == 0)
    {
      std::ranges::copy(raw, history.begin());
    }
    else
    {
      Reproject(current, previous, camera, previousCamera, raw, history,
                resolved, stats);
      std::swap(history, resolved);
    }
    previousCamera = camera;
    std::swap(previous, current);
  }

  output(Stage::MovingRaw, std::span<const Vec3>(raw));
  output(Stage::MovingResolved, std::span<const Vec3>(history));
  return true;
}
}  // namespace samples::screen_space
