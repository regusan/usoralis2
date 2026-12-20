#pragma once
#include <cmath>
#include "../bunny/BunnyScene.hpp"
#include "../mesh/MeshScene.hpp"

namespace samples::bench_shaders
{
using namespace usoralis;
using namespace samples::mesh;
using namespace samples::bunny;
struct Empty
{
};

inline Color Unlit(const Empty&, const PixelUniform&)
{
  return {230, 160, 60};
}

struct TriOut
{
  Vec4 clipPosition;
  float a;
  Uv uv;
  glm::vec4 b, c;
};

inline TriOut TriVertex(const VertexIn& in, const VertexUniform&)
{
  const float W = 1 + in.uv.y * 0.5f;
  return {{in.position.x * W, in.position.y * W, 0, W},
          in.uv.x,
          in.uv,
          glm::vec4(in.uv.x, in.uv.y, 0.5f, 0.25f),
          glm::vec4(in.uv.y, in.uv.x, 0.25f, 0.5f)};
}

struct FlatIn
{
  USORALIS_INTERPOLATION(Flat) float a;
};
struct LinearIn
{
  USORALIS_INTERPOLATION(NoPerspective) float a;
};
struct PerspectiveIn
{
  USORALIS_INTERPOLATION(Perspective) float a;
};
struct FourIn
{
  USORALIS_INTERPOLATION(Perspective) glm::vec4 b;
};
struct EightIn
{
  USORALIS_INTERPOLATION(Perspective) glm::vec4 b, c;
};

inline Color Gray(float x)
{
  const auto Level = static_cast<uint8_t>(std::clamp(x, 0.0f, 1.0f) * 255);
  return {Level, Level, Level};
}

inline Color FlatColor(const FlatIn& in, const PixelUniform&)
{
  return Gray(in.a);
}
inline Color LinearColor(const LinearIn& in, const PixelUniform&)
{
  return Gray(in.a);
}
inline Color PerspectiveColor(const PerspectiveIn& in, const PixelUniform&)
{
  return Gray(in.a);
}
inline Color FourColor(const FourIn& in, const PixelUniform&)
{
  return Gray(glm::dot(in.b, glm::vec4(0.25f)));
}
inline Color EightColor(const EightIn& in, const PixelUniform&)
{
  return Gray(glm::dot(in.b + in.c, glm::vec4(0.125f)));
}

inline Color BunnyUnlit(const Empty&, const BunnyPixelUniform&)
{
  return {230, 213, 184};
}

inline Color BunnyPhong(const BunnyPixelIn& in, const BunnyPixelUniform& u)
{
  const auto N = glm::normalize(in.normal);
  const auto H = glm::normalize(u.lightDirection + glm::vec3(0, 0, 1));
  const float Diffuse = std::max(glm::dot(N, u.lightDirection), 0.0f);
  const float Specular = std::pow(std::max(glm::dot(N, H), 0.0f), 16.0f);
  return Gray(0.12f + 0.65f * Diffuse + 0.45f * Specular);
}

inline Color BunnyPbr(const BunnyPixelIn& in, const BunnyPixelUniform& u)
{
  const auto N = glm::normalize(in.normal);
  const glm::vec3 V(0, 0, 1);
  const auto H = glm::normalize(V + u.lightDirection);
  const float Nl = std::max(glm::dot(N, u.lightDirection), 0.0f);
  const float Nv = std::max(glm::dot(N, V), 0.001f);
  const float Nh = std::max(glm::dot(N, H), 0.0f);
  const float Vh = std::max(glm::dot(V, H), 0.0f);
  constexpr float Alpha2 = 0.0625f;
  const float Denom = Nh * Nh * (Alpha2 - 1) + 1;
  const float D = Alpha2 / (3.14159265f * Denom * Denom);
  const float G = Nl / (Nl * 0.875f + 0.125f) * Nv / (Nv * 0.875f + 0.125f);
  const float F = 0.04f + 0.96f * std::pow(1 - Vh, 5.0f);
  return Gray(0.04f +
              Nl * (0.6f / 3.14159265f + D * G * F / (4 * Nv * Nl + 0.001f)));
}

inline Color BunnyMatcap(const BunnyPixelIn& in, const BunnyPixelUniform&)
{
  // テクスチャを使わない手続き的なMatCap風の比較用シェーダー。
  const auto N = glm::normalize(in.normal);
  return {
      static_cast<uint8_t>(std::clamp(N.x * 0.5f + 0.5f, 0.0f, 1.0f) * 255),
      static_cast<uint8_t>(std::clamp(N.y * 0.5f + 0.5f, 0.0f, 1.0f) * 255),
      static_cast<uint8_t>(std::clamp(N.z * 0.5f + 0.5f, 0.0f, 1.0f) * 255)};
}

struct VertexLitOut
{
  Vec4 clipPosition;
  float light;
};
struct VertexLitIn
{
  USORALIS_INTERPOLATION(Perspective) float light;
};

template <bool Phong>
inline VertexLitOut BunnyVertexLit(const BunnyVertexIn& in,
                                   const BunnyVertexUniform& uniform)
{
  const auto Out = BunnyVertexMain(in, uniform);
  const auto N = glm::normalize(Out.normal);
  const auto L = glm::normalize(glm::vec3(-0.45f, 0.75f, 1.0f));
  float light = 0.18f + 0.82f * std::max(glm::dot(N, L), 0.0f);
  if constexpr (Phong)
  {
    const auto H = glm::normalize(L + glm::vec3(0, 0, 1));
    light = 0.12f + 0.65f * std::max(glm::dot(N, L), 0.0f) +
            0.45f * std::pow(std::max(glm::dot(N, H), 0.0f), 16.0f);
  }
  return {Out.clipPosition, light};
}

inline Color BunnyVertexColor(const VertexLitIn& in, const BunnyPixelUniform&)
{
  return Gray(in.light);
}

}  // namespace samples::bench_shaders
