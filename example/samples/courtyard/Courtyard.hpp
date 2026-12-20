#pragma once

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <usoralis/Renderer.hpp>

namespace samples::courtyard
{
using namespace usoralis;
inline constexpr uint32_t Ground = 0x9a8d7d;
inline constexpr uint32_t Walk = 0xbbac95;
/// @brief アプリが組み立てる頂点と面情報。
struct VertexIn
{
  Vec3 position, normal;
  uint32_t albedo;
};

/// @brief 影の参照にワールド座標を残す。
struct VertexOut
{
  Vec4 clipPosition;
  Vec3 world, normal;
  uint32_t albedo;
};

/// @brief 変換行列。
struct VertexUniform
{
  glm::mat4 viewProjection;
};

/// @brief 面材質は三角形内で一定。
struct FragmentIn
{
  Vec3 world;
  USORALIS_INTERPOLATION(Flat) Vec3 normal;
  USORALIS_INTERPOLATION(Flat) uint32_t albedo;
};

/// @brief ライトの投影と描画済みD16を参照する。
struct LightUniform
{
  glm::mat4 matrix;
  glm::mat3 normalMatrix;
  Vec3 direction, eye;
  DepthBufferView depth;
};

/// @brief 属性なしの単色パス。
struct Empty
{
};

/// @brief ダミーターゲットに書く色。
struct ConstantUniform
{
  Rgb565 color;
};

/// @brief 公開Drawから使うアプリのシェーダー。
inline VertexOut Transform(const VertexIn& in, const VertexUniform& uniform)
{
  return {uniform.viewProjection * Vec4{in.position, 1}, in.position, in.normal,
          in.albedo};
}

/// @brief 光源の深度パスで未使用の色を返す。
inline Rgb565 ConstantPixel(const Empty&, const ConstantUniform& uniform)
{
  return uniform.color;
}

/// @brief RGB888整数を展開する。
inline Vec3 Expand(uint32_t color)
{
  return {float((color >> 16) & 255u), float((color >> 8) & 255u),
          float(color & 255u)};
}

/// @brief マップは照明を使わず図形の色をそのまま出す。
template <class Pixel>
Pixel MapPixel(const FragmentIn& in, const Empty&)
{
  const Vec3 Color = Expand(in.albedo);
  return {static_cast<uint8_t>(Color.r), static_cast<uint8_t>(Color.g),
          static_cast<uint8_t>(Color.b)};
}

/// @brief 光源のD16から簡単な2×2フィルタで影の割合を求める。
inline float Visibility(Vec3 world, Vec3 normal, float ndotl,
                        const LightUniform& uniform)
{
  const Vec4 Clip = uniform.matrix * Vec4{world, 1};
  const Vec3 Ndc = Vec3{Clip} / Clip.w;
  const Vec2 Map =
      Vec2{Ndc.x + 1.0f, 1.0f - Ndc.y} *
      Vec2{uniform.depth.width * 0.5f, uniform.depth.height * 0.5f};
  if (Map.x < 0 || Map.y < 0 || Map.x >= uniform.depth.width - 1 ||
      Map.y >= uniform.depth.height - 1 || Ndc.z < -1.0f || Ndc.z > 1.0f)
  {
    return 1.0f;
  }
  const int X = static_cast<int>(Map.x), Y = static_cast<int>(Map.y);
  const Vec3 Plane = uniform.normalMatrix * normal;
  const float Bias = 110.0f + (1.0f - ndotl) * 220.0f;
  unsigned n = 0;
  for (int dy = 0; dy < 2; ++dy)
  {
    for (int dx = 0; dx < 2; ++dx)
    {
      const Vec2 Texel{static_cast<float>(X + dx) + 0.5f,
                       static_cast<float>(Y + dy) + 0.5f};
      const Vec2 Delta = (Texel - Map) * Vec2{2.0f / uniform.depth.width,
                                              -2.0f / uniform.depth.height};
      // 面のそのテクセル位置で比較し、斜面自身が作る縞を抑える。
      const float Correction =
          std::abs(Plane.z) > 0.00001f
              ? -(Plane.x * Delta.x + Plane.y * Delta.y) / Plane.z
              : 0.0f;
      const float Ref = (Ndc.z + Correction + 1.0f) * 32767.5f - Bias;
      n +=
          Ref <= uniform.depth.pixels[(Y + dy) * uniform.depth.stride + X + dx];
    }
  }
  return static_cast<float>(n) * 0.25f;
}

/// @brief 石や小物を拡散反射・影・距離フォグで描く。
template <class Pixel>
Pixel CourtyardPixel(const FragmentIn& in, const LightUniform& uniform)
{
  const float Cosine = std::max(glm::dot(in.normal, uniform.direction), 0.0f);
  const float Sun =
      Cosine > 0.0f ? Visibility(in.world, in.normal, Cosine, uniform) : 0.0f;
  Vec3 color = Expand(in.albedo);
  if (in.albedo == Ground || in.albedo == Walk)
  {
    const int X = static_cast<int>(std::floor(in.world.x * 1.2f));
    const int Z = static_cast<int>(std::floor(in.world.z * 1.2f));
    const float U = in.world.x * 1.2f - std::floor(in.world.x * 1.2f);
    const float V = in.world.z * 1.2f - std::floor(in.world.z * 1.2f);
    color *=
        (U < 0.055f || V < 0.055f) ? 0.86f : (((X + Z) & 1) ? 0.94f : 1.0f);
  }
  color *=
      Vec3{0.48f, 0.52f, 0.60f} + Vec3{0.60f, 0.50f, 0.37f} * (Sun * Cosine);
  const float Fog = std::clamp(
      (glm::length(in.world - uniform.eye) - 7.0f) * 0.022f, 0.0f, 0.29f);
  color = glm::mix(color, Vec3{112, 157, 181}, Fog);
  color = glm::clamp(color, Vec3{0}, Vec3{255});
  return {static_cast<uint8_t>(color.r), static_cast<uint8_t>(color.g),
          static_cast<uint8_t>(color.b)};
}

inline constexpr auto Vertex = MakeVertexShader<Transform>();
inline constexpr auto Constant = MakePixelShader<ConstantPixel>();
template <class Pixel>
inline constexpr auto Lit = MakePixelShader<CourtyardPixel<Pixel>>();
template <class Pixel>
inline constexpr auto FlatMap = MakePixelShader<MapPixel<Pixel>>();

/// @brief アニメーションの時刻における人物位置。
inline Vec3 ActorPosition(float time)
{
  return {-0.64f + 1.15f * time, 0, 1.05f - 2.2f * time};
}

/// @brief 呼び出し側のフレームの幅とストライドに沿って空を描く。
template <class Pixel>
void DrawSky(BufferView<Pixel> frame)
{
  for (int y = 0; y < frame.height; ++y)
  {
    const float T = static_cast<float>(y) / frame.height;
    const Pixel Sky{static_cast<uint8_t>(66 + 145 * T),
                    static_cast<uint8_t>(114 + 94 * T),
                    static_cast<uint8_t>(163 + 55 * T)};
    std::fill_n(frame.pixels.begin() + y * frame.stride, frame.width, Sky);
  }
}

/// @brief
/// ライトの深度パスと本描画を行う。深度面は呼び出し側が事前にクリアする。
template <class Pixel>
bool RenderCourt(RenderContext& context, const Mesh& scene, float time,
                 BufferView<Pixel> frame, DepthBufferView eyeDepth,
                 BufferView<Rgb565> dummy, DepthBufferView lightDepth)
{
  constexpr ConstantUniform Black{{0, 0, 0}};
  Pipeline shadowPipeline, litPipeline;
  MeshBinding binding;
  const Vec3 Eye{0.7f - 2.3f * time, 4.15f, 7.85f};
  const Vec3 Light{-5.75f + 8.5f * time, 7.2f, 2.7f - 6.0f * time};
  const VertexUniform Camera{
      glm::perspectiveRH_NO(glm::radians(57.0f),
                            float(frame.width) / frame.height, 0.12f, 32.0f) *
      glm::lookAtRH(Eye, Vec3{0, 1.15f, -1.5f}, Vec3{0, 1, 0})};
  const VertexUniform ShadowView{
      glm::orthoRH_NO(-10.0f, 10.0f, -10.0f, 10.0f, 0.1f, 30.0f) *
      glm::lookAtRH(Light, Vec3{0, 0, -0.5f}, Vec3{0, 1, 0})};
  const LightUniform LightState{
      ShadowView.viewProjection,
      glm::transpose(glm::inverse(glm::mat3{ShadowView.viewProjection})),
      glm::normalize(Light - Vec3{0, 0, -0.5f}), Eye, lightDepth};
  return PreparePipeline(shadowPipeline, Vertex(ShadowView), Constant(Black)) ==
             DrawResult::Success &&
         PreparePipeline(litPipeline, Vertex(Camera), Lit<Pixel>(LightState)) ==
             DrawResult::Success &&
         BindMesh(binding, shadowPipeline, scene) == DrawResult::Success &&
         Draw(context, shadowPipeline, binding, Vertex(ShadowView),
              Constant(Black), dummy, &lightDepth) == DrawResult::Success &&
         Draw(context, litPipeline, binding, Vertex(Camera),
              Lit<Pixel>(LightState), frame, &eyeDepth) == DrawResult::Success;
}

/// @brief 呼び出し側が指定した部分ビューへ平面図を描く。
template <class Pixel>
bool RenderMap(RenderContext& context, const Mesh& mesh,
               BufferView<Pixel> inset)
{
  constexpr Empty MapUniform{};
  constexpr VertexUniform Identity{glm::mat4{1}};
  Pipeline pipeline;
  MeshBinding binding;
  return PreparePipeline(pipeline, Vertex(Identity),
                         FlatMap<Pixel>(MapUniform)) == DrawResult::Success &&
         BindMesh(binding, pipeline, mesh) == DrawResult::Success &&
         Draw(context, pipeline, binding, Vertex(Identity),
              FlatMap<Pixel>(MapUniform), inset) == DrawResult::Success;
}
}  // namespace samples::courtyard
