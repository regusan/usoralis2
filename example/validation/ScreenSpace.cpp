#include <usoralis/Renderer.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace
{
using namespace usoralis;
constexpr int Width = 400;
constexpr int Height = 270;
constexpr size_t Count = Width * Height;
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
};
struct Empty
{
};
using GBuffer = std::vector<Material>;
using Image = std::vector<Vec3>;

Raster Vertex(const Input& in, const Camera& camera)
{
  const auto View = camera.view * Vec4(in.point, 1);
  auto clip = camera.projection * View;
  clip.x += clip.w * (2 * camera.jitter.x / Width);
  clip.y -= clip.w * (2 * camera.jitter.y / Height);
  return {clip, Vec3(View), glm::mat3(camera.view) * in.normal, in.tint,
          in.mirror};
}

Material Pixel(const Raster& in, const Empty&)
{
  return {in.position, glm::normalize(in.facing), in.albedo, in.reflectivity};
}

struct Geometry
{
  Vec3 points[64]{}, normals[64]{}, tints[64]{};
  float mirrors[64]{};
  std::array<uint16_t, 96> indices;
  size_t n = 0, count = 0;

  void Quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 rgb, float m = 0)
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

  void Box(Vec3 a, Vec3 b, Vec3 c)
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
};

GBuffer Render(const Geometry& geometry, const Camera& camera)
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
  RenderStorage<8192, 16> storage;
  auto context = storage.Context();
  GBuffer result(Count);
  std::vector<uint16_t> depths(Count, 65535);
  const DepthBufferView Depth{depths, Width, Height, Width};
  if (PreparePipeline(pipeline, vs, ps) != DrawResult::Success ||
      BindMesh(binding, pipeline, Mesh) != DrawResult::Success ||
      Draw(context, pipeline, binding, vs, ps,
           BufferView<Material>{result, Width, Height, Width},
           &Depth) != DrawResult::Success)
  {
    throw std::runtime_error("G-buffer draw failed");
  }
  return result;
}

Vec2 Project(Vec3 p, const Camera& camera)
{
  const auto Clip = camera.projection * Vec4(p, 1);
  return Vec2((Clip.x / Clip.w + 1) * Width / 2,
              (1 - Clip.y / Clip.w) * Height / 2) +
         camera.jitter;
}

const Material* Lookup(const GBuffer& buffer, Vec2 p)
{
  if (!(p.x >= 0 && p.x < Width && p.y >= 0 && p.y < Height))
  {
    return nullptr;
  }
  const auto& value =
      buffer[static_cast<int>(p.y) * Width + static_cast<int>(p.x)];
  return value.position.z < -0.01f ? &value : nullptr;
}

Vec3 Shade(const Material& m)
{
  const auto Sun = glm::normalize(Vec3(-0.45f, 0.8f, 0.6f));
  return m.albedo * (0.39f + 0.61f * std::max(0.0f, glm::dot(Sun, m.facing)));
}

Image Filter(const GBuffer& buffer, const Camera& camera, bool ao, bool ssr)
{
  Image result(Count, {0.085f, 0.12f, 0.19f});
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
          const auto* s =
              Lookup(buffer, Vec2(x + 0.5f, y + 0.5f) +
                                 R * Vec2(std::cos(Angle), std::sin(Angle)));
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
          const auto* hit = Lookup(buffer, Projected);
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
  return result;
}

/// @brief 現在の可視点を前フレームに再投影し、対応する履歴のみを混合する。
Image Reproject(const GBuffer& current, const GBuffer& previous,
                const Camera& camera, const Camera& previousCamera,
                const Image& frame, const Image& history, size_t& accepted,
                size_t& rejected)
{
  Image resolved = frame;
  const auto PreviousFromCurrent =
      previousCamera.view * glm::inverse(camera.view);
  for (size_t i = 0; i < Count; ++i)
  {
    const auto& m = current[i];
    if (m.position.z >= -0.01f)
    {
      continue;
    }
    const auto Pv = Vec3(PreviousFromCurrent * Vec4(m.position, 1));
    if (Pv.z >= -0.1f)
    {
      ++rejected;
      continue;
    }
    const auto Xy = Project(Pv, previousCamera);
    const auto* surface = Lookup(previous, Xy);
    if (!surface || std::abs(surface->position.z - Pv.z) > 0.045f)
    {
      ++rejected;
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
    ++accepted;
  }
  return resolved;
}

void Write(const char* name, const Image& image)
{
  std::ofstream out(name, std::ios::binary);
  out << "P6\n" << Width << ' ' << Height << "\n255\n";
  for (auto c : image)
  {
    std::array<unsigned char, 3> bytes{};
    for (int i = 0; i < 3; ++i)
    {
      bytes[i] = static_cast<unsigned char>(
          std::lround(255 * std::sqrt(std::clamp(c[i], 0.0f, 1.0f))));
    }
    out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
  }
  if (!out)
  {
    throw std::runtime_error("image write failed");
  }
}
}  // namespace

int main()
{
  Geometry geometry;
  geometry.Quad({-4, 0, -3}, {-4, 0, 3}, {4, 0, 3}, {4, 0, -3},
                {0.13f, 0.19f, 0.26f}, 0.72f);
  geometry.Quad({-4, 0, -2.5f}, {4, 0, -2.5f}, {4, 3, -2.5f}, {-4, 3, -2.5f},
                {0.21f, 0.29f, 0.40f});
  geometry.Box({-1.3f, 0, -0.6f}, {-0.25f, 1.45f, 0.45f},
               {0.84f, 0.18f, 0.09f});
  geometry.Box({0.22f, 0, -1.08f}, {1.53f, 0.9f, 0.20f}, {0.05f, 0.56f, 0.50f});
  Camera camera{
      glm::lookAt(Vec3(3.2f, 2.05f, 5.0f), Vec3(0, 0.65f, 0), Vec3(0, 1, 0)),
      glm::perspective(0.86f, float(Width) / Height, 0.1f, 20.0f),
      {0, 0}};
  const auto GeometryBuffer = Render(geometry, camera);
  const auto Base = Filter(GeometryBuffer, camera, false, false);
  Write("screen-base.ppm", Base);
  Write("screen-ssao.ppm", Filter(GeometryBuffer, camera, true, false));
  Write("screen-ssr.ppm", Filter(GeometryBuffer, camera, true, true));

  // 同じ画素をサブピクセルジッターで再サンプルする静止カメラのTAA例。
  // 動きベクトル、移動物体、履歴の色クランプはこの例の対象外。
  Image history(Count, Vec3(0));
  const Vec2 Sequence[] = {{-.375f, -.125f}, {.125f, -.375f}, {-.125f, .375f},
                           {.375f, .125f},   {-.375f, .375f}, {.375f, -.375f},
                           {-.125f, -.125f}, {.125f, .125f}};
  for (const auto Jitter : Sequence)
  {
    camera.jitter = Jitter;
    const auto Sample = Filter(Render(geometry, camera), camera, false, false);
    for (size_t i = 0; i < Count; ++i)
    {
      history[i] += Sample[i] / float(std::size(Sequence));
    }
  }
  Write("screen-taa.ppm", history);

  // カメラと注視点を平行移動する。シーンは静止なので、可視点の
  // ワールド位置から前フレームの座標と深度を得られる。
  Camera previousCamera = camera;
  GBuffer previous;
  Image movingHistory, raw;
  size_t accepted = 0, rejected = 0;
  for (int frame = 0; frame < 24; ++frame)
  {
    const Vec3 Shift((frame - 23) * 0.012f, 0, 0);
    camera.view = glm::lookAt(Vec3(3.2f, 2.05f, 5.0f) + Shift,
                              Vec3(0, 0.65f, 0) + Shift, Vec3(0, 1, 0));
    camera.jitter = Sequence[frame % std::size(Sequence)];
    auto current = Render(geometry, camera);
    raw = Filter(current, camera, false, false);
    movingHistory = frame == 0
                        ? raw
                        : Reproject(current, previous, camera, previousCamera,
                                    raw, movingHistory, accepted, rejected);
    previousCamera = camera;
    previous = std::move(current);
  }
  Write("screen-taa-moving-base.ppm", raw);
  Write("screen-taa-moving.ppm", movingHistory);
  std::cout << "Moving TAA accepted: " << accepted << "; rejected: " << rejected
            << '\n';
}
