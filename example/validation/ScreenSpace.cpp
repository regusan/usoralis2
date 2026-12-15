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
  const auto view = camera.view * Vec4(in.point, 1);
  auto clip = camera.projection * view;
  clip.x += clip.w * (2 * camera.jitter.x / Width);
  clip.y -= clip.w * (2 * camera.jitter.y / Height);
  return {clip, Vec3(view), glm::mat3(camera.view) * in.normal, in.tint,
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
    const auto normal = glm::normalize(glm::cross(b - a, c - a));
    for (auto p : {a, b, c, d})
    {
      points[n] = p;
      normals[n] = normal;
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
    const Vec3 p[] = {{a.x, a.y, a.z}, {b.x, a.y, a.z}, {b.x, b.y, a.z},
                      {a.x, b.y, a.z}, {a.x, a.y, b.z}, {b.x, a.y, b.z},
                      {b.x, b.y, b.z}, {a.x, b.y, b.z}};
    Quad(p[0], p[3], p[2], p[1], c);
    Quad(p[4], p[5], p[6], p[7], c);
    Quad(p[3], p[7], p[6], p[2], c);
    Quad(p[0], p[4], p[7], p[3], c);
    Quad(p[1], p[2], p[6], p[5], c);
  }
};

GBuffer Render(const Geometry& geometry, const Camera& camera)
{
  const Stream streams[] = {
      SoA("point", geometry.points), SoA("normal", geometry.normals),
      SoA("tint", geometry.tints), SoA("mirror", geometry.mirrors)};
  const Mesh mesh{streams, std::span(geometry.indices).first(geometry.count),
                  geometry.n};
  auto vs = MakeVertexShader<Vertex>()(camera);
  const Empty empty{};
  auto ps = MakePixelShader<Pixel>()(empty);
  Pipeline pipeline;
  MeshBinding binding;
  RenderStorage<8192, 16> storage;
  auto context = storage.Context();
  GBuffer result(Count);
  std::vector<uint16_t> depths(Count, 65535);
  const DepthBufferView depth{depths, Width, Height, Width};
  if (PreparePipeline(pipeline, vs, ps) != DrawResult::Success ||
      BindMesh(binding, pipeline, mesh) != DrawResult::Success ||
      Draw(context, pipeline, binding, vs, ps,
           BufferView<Material>{result, Width, Height, Width},
           &depth) != DrawResult::Success)
  {
    throw std::runtime_error("G-buffer draw failed");
  }
  return result;
}

Vec2 Project(Vec3 p, const Camera& camera)
{
  const auto clip = camera.projection * Vec4(p, 1);
  return Vec2((clip.x / clip.w + 1) * Width / 2,
              (1 - clip.y / clip.w) * Height / 2) +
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
  const auto sun = glm::normalize(Vec3(-0.45f, 0.8f, 0.6f));
  return m.albedo * (0.39f + 0.61f * std::max(0.0f, glm::dot(sun, m.facing)));
}

Image Filter(const GBuffer& buffer, const Camera& camera, bool ao, bool ssr)
{
  Image result(Count, {0.085f, 0.12f, 0.19f});
  for (int y = 0; y < Height; ++y)
  {
    for (int x = 0; x < Width; ++x)
    {
      const size_t i = y * Width + x;
      const auto& m = buffer[i];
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
          const float angle = j * 2.39996323f;
          const float r = 25 * std::sqrt(j / 48.0f);
          const auto* s =
              Lookup(buffer, Vec2(x + 0.5f, y + 0.5f) +
                                 r * Vec2(std::cos(angle), std::sin(angle)));
          if (!s)
          {
            continue;
          }
          const auto delta = s->position - m.position;
          const float distance = glm::length(delta);
          if (distance > 0.015f && distance < 0.75f)
          {
            amount +=
                std::max(0.0f, glm::dot(m.facing, delta) / distance - 0.07f) *
                (1 - distance / 0.75f);
          }
        }
        rgb *= 1 - std::min(0.63f, amount / 10.0f);
      }
      if (ssr && m.reflectivity > 0)
      {
        const auto direction =
            glm::reflect(glm::normalize(m.position), m.facing);
        bool wasInFront = false;
        for (int j = 1; j <= 130; ++j)
        {
          const auto probe =
              m.position + 0.025f * m.facing + direction * (j * 0.035f);
          if (probe.z > -0.1f)
          {
            break;
          }
          const auto projected = Project(probe, camera);
          if (projected.x < 0 || projected.x >= Width || projected.y < 0 ||
              projected.y >= Height)
          {
            break;
          }
          const auto* hit = Lookup(buffer, projected);
          if (!hit || hit->reflectivity > 0)
          {
            wasInFront = true;
            continue;
          }
          const float gap = hit->position.z - probe.z;
          if (wasInFront && gap >= 0 && gap < 0.15f)
          {
            const float fade =
                std::clamp(std::min({projected.x, Width - projected.x,
                                     projected.y, Height - projected.y}) /
                               21,
                           0.0f, 1.0f);
            rgb = glm::mix(rgb, Shade(*hit), m.reflectivity * fade);
            break;
          }
          wasInFront = gap < 0;
        }
      }
      result[i] = rgb;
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
  const auto previousFromCurrent =
      previousCamera.view * glm::inverse(camera.view);
  for (size_t i = 0; i < Count; ++i)
  {
    const auto& m = current[i];
    if (m.position.z >= -0.01f)
    {
      continue;
    }
    const auto pv = Vec3(previousFromCurrent * Vec4(m.position, 1));
    if (pv.z >= -0.1f)
    {
      ++rejected;
      continue;
    }
    const auto xy = Project(pv, previousCamera);
    const auto* surface = Lookup(previous, xy);
    if (!surface || std::abs(surface->position.z - pv.z) > 0.045f)
    {
      ++rejected;
      continue;
    }
    const int x = static_cast<int>(xy.x), y = static_cast<int>(xy.y);
    Vec3 low = frame[i], high = frame[i];
    const int cx = static_cast<int>(i % Width),
              cy = static_cast<int>(i / Width);
    for (int dy = -1; dy <= 1; ++dy)
    {
      for (int dx = -1; dx <= 1; ++dx)
      {
        const int sx = std::clamp(cx + dx, 0, Width - 1);
        const int sy = std::clamp(cy + dy, 0, Height - 1);
        low = glm::min(low, frame[sy * Width + sx]);
        high = glm::max(high, frame[sy * Width + sx]);
      }
    }
    resolved[i] =
        glm::mix(frame[i], glm::clamp(history[y * Width + x], low, high), 0.8f);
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
  const auto geometryBuffer = Render(geometry, camera);
  const auto base = Filter(geometryBuffer, camera, false, false);
  Write("screen-base.ppm", base);
  Write("screen-ssao.ppm", Filter(geometryBuffer, camera, true, false));
  Write("screen-ssr.ppm", Filter(geometryBuffer, camera, true, true));

  // 同じ画素をサブピクセルジッターで再サンプルする静止カメラのTAA例。
  // 動きベクトル、移動物体、履歴の色クランプはこの例の対象外。
  Image history(Count, Vec3(0));
  const Vec2 sequence[] = {{-.375f, -.125f}, {.125f, -.375f}, {-.125f, .375f},
                           {.375f, .125f},   {-.375f, .375f}, {.375f, -.375f},
                           {-.125f, -.125f}, {.125f, .125f}};
  for (const auto jitter : sequence)
  {
    camera.jitter = jitter;
    const auto sample = Filter(Render(geometry, camera), camera, false, false);
    for (size_t i = 0; i < Count; ++i)
    {
      history[i] += sample[i] / float(std::size(sequence));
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
    const Vec3 shift((frame - 23) * 0.012f, 0, 0);
    camera.view = glm::lookAt(Vec3(3.2f, 2.05f, 5.0f) + shift,
                              Vec3(0, 0.65f, 0) + shift, Vec3(0, 1, 0));
    camera.jitter = sequence[frame % std::size(sequence)];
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
