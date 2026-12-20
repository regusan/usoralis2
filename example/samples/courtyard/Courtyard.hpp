#pragma once

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <usoralis/Renderer.hpp>
#include "Geometry.hpp"
#include "SurfaceMaterials.hpp"

namespace samples::courtyard
{
using namespace usoralis;

/// @brief 設備ごとの見かけの大きさで選ぶLODと、比較用の固定LOD。
enum class Detail
{
  Adaptive,
  Full,
  Low,
};

/// @brief 本描画・LOD・画面空間反射で共有するカメラ。
struct CameraState
{
  glm::mat4 view, projection;
  Vec3 eye;
  int height;

  [[nodiscard]] glm::mat4 ViewProjection() const
  {
    return projection * view;
  }
};

/// @brief 参照画の俯瞰に合わせ、正方形のLCDでも主要な設備を画角に残す。
inline CameraState MakeCamera(int width, int height, float time)
{
  const Vec3 Eye{8.35f - 3.30f * time, 14.0f - .80f * time, 19.8f};
  constexpr Vec3 Target{-.3f, .85f, -.74f};
  const float Aspect = static_cast<float>(width) / height;
  const float Fov = 2.0f * std::atan(std::max(.306f, .488f / Aspect));
  return {glm::lookAtRH(Eye, Target, Vec3{0, 1, 0}),
          glm::perspectiveRH_NO(Fov, Aspect, .55f, 77.0f), Eye, height};
}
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

/// @brief 素材比較用の切り替えと、ホストで使うフィルタの選択。
struct SurfaceSettings
{
  bool textured;
  bool rich;
};

/// @brief ライトの投影と描画済みD16を参照する。
struct LightUniform
{
  glm::mat4 matrix;
  glm::mat3 normalMatrix;
  Vec3 direction, eye;
  DepthBufferView depth;
  SurfaceSettings surfaces;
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

/// @brief 鉄骨と海面を拡散反射・影・距離フォグで描く。
template <class Pixel>
Pixel CourtyardPixel(const FragmentIn& in, const LightUniform& uniform)
{
  const float Cosine = std::max(glm::dot(in.normal, uniform.direction), 0.0f);
  const float Sun =
      Cosine > 0.0f ? Visibility(in.world, in.normal, Cosine, uniform) : 0.0f;
  const Vec3 EyeVector = uniform.eye - in.world;
  const float Distance = glm::length(EyeVector);
  const Vec3 View = EyeVector / Distance;
  Vec3 color = Expand(in.albedo);
  const SurfaceMaterial Material = MaterialOf(in.albedo);
  if (uniform.surfaces.textured && Material == SurfaceMaterial::Sea)
  {
    color = WaterLighting(SampleWater(in.world, uniform.surfaces.rich), View,
                          uniform.direction, Sun, uniform.surfaces.rich);
  }
  else if (uniform.surfaces.textured)
  {
    if (IsOutpostMaterial(Material))
    {
      color = ShadeOutpost(Material, in.world, in.normal, color,
                           uniform.surfaces.rich);
    }
    else
    {
      color = ShadeStructure(Material, in.world, in.normal, color,
                             uniform.surfaces.rich);
      if (Material == SurfaceMaterial::Deck && in.normal.y > .98f)
      {
        color *= .84f;
        if (uniform.surfaces.rich)
        {
          const float Row = std::floor(in.world.z * .88f);
          const float U = in.world.x * 1.04f + .50f * Row;
          const float V = in.world.z * .88f - Row;
          if (U - std::floor(U) < .032f || V < .029f)
          {
            color *= .70f;
          }
        }
      }
    }

    const float Sky = .5f + .5f * in.normal.y;
    const Vec3 Fill =
        glm::mix(Vec3{.42f, .44f, .49f}, Vec3{.58f, .64f, .70f}, Sky);
    color *= Fill + Vec3{.64f, .61f, .52f} * (Sun * Cosine);
    if (uniform.surfaces.rich && Sun > 0.0f)
    {
      const float HalfDot = std::max(
          glm::dot(in.normal, glm::normalize(View + uniform.direction)), 0.0f);
      const float H2 = HalfDot * HalfDot, H4 = H2 * H2, H8 = H4 * H4;
      const float Glint = Material == SurfaceMaterial::Solar ||
                                  Material == SurfaceMaterial::Glazing
                              ? 32.0f
                              : 12.0f;
      color += Vec3{1.0f, .974f, .89f} * (Glint * H8 * H8 * Sun);
    }
  }
  else
  {
    if (Material == SurfaceMaterial::Sea)
    {
      const auto Wave = [](float x)
      {
        return 1.0f - std::abs(2.0f * (x - std::floor(x)) - 1.0f);
      };
      const float Patches = Wave(in.world.x * .108f - in.world.z * .23f);
      const float Drift = .66f * Wave(in.world.x * .19f + in.world.z * .37f);
      const float Crest = Wave(in.world.x * .27f + in.world.z * 1.79f + Drift);
      color *= .84f + .20f * Patches;
      color += Vec3{12, 19, 24} * Crest * Crest * (.30f + .70f * Patches);
    }
    if (Material == SurfaceMaterial::Deck && in.normal.y > .98f)
    {
      const float U = in.world.x * 1.05f - std::floor(in.world.x * 1.05f);
      const float V = in.world.z * .91f - std::floor(in.world.z * .91f);
      if (U < .037f || V < .037f)
      {
        color *= .80f;
      }
    }
    color *= Vec3{.48f, .52f, .60f} + Vec3{.60f, .50f, .37f} * (Sun * Cosine);
  }
  const float Fog = std::clamp((Distance - 18.0f) * .015f, 0.0f, .31f);
  color = glm::mix(color, Vec3{119, 151, 171}, Fog);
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
bool RenderCourt(RenderContext& context, const Mesh& scene,
                 const CameraState& camera, BufferView<Pixel> frame,
                 DepthBufferView eyeDepth, BufferView<Rgb565> dummy,
                 DepthBufferView lightDepth, SurfaceSettings surfaces)
{
  constexpr ConstantUniform Black{{0, 0, 0}};
  Pipeline shadowPipeline, litPipeline;
  MeshBinding binding;
  constexpr Vec3 Light{-11.5f, 19.0f, 12.0f};
  constexpr Vec3 Target{-0.8f, 0, -0.6f};
  const VertexUniform Camera{camera.ViewProjection()};
  const VertexUniform ShadowView{
      glm::orthoRH_NO(-14.0f, 14.0f, -12.0f, 12.0f, .3f, 46.0f) *
      glm::lookAtRH(Light, Target, Vec3{0, 1, 0})};
  const LightUniform LightState{
      ShadowView.viewProjection,
      glm::transpose(glm::inverse(glm::mat3{ShadowView.viewProjection})),
      glm::normalize(Light - Target),
      camera.eye,
      lightDepth,
      surfaces};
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

/// @brief 同じメッシュを真上から描く。照明パス後の影用深度を再利用する。
template <class Pixel>
bool RenderMap(RenderContext& context, const Mesh& mesh,
               BufferView<Pixel> inset, std::span<uint16_t> reusableDepth)
{
  const int Width = inset.width - 2, Height = inset.height - 2;
  if (Width <= 0 || Height <= 0 ||
      reusableDepth.size() < static_cast<size_t>(Width) * Height)
  {
    return false;
  }
  constexpr Pixel Border{0xe1, 0xc6, 0xa1};
  std::fill_n(inset.pixels.begin(), inset.width, Border);
  std::fill_n(inset.pixels.begin() + (inset.height - 1) * inset.stride,
              inset.width, Border);
  for (int y = 1; y + 1 < inset.height; ++y)
  {
    inset.pixels[y * inset.stride] = Border;
    inset.pixels[y * inset.stride + inset.width - 1] = Border;
  }
  auto depthPixels = reusableDepth.first(static_cast<size_t>(Width) * Height);
  std::fill(depthPixels.begin(), depthPixels.end(), uint16_t{0xffff});
  const BufferView Interior{inset.pixels.subspan(inset.stride + 1), Width,
                            Height, inset.stride};
  const DepthBufferView Depth{depthPixels, Width, Height,
                              static_cast<size_t>(Width)};
  constexpr Empty MapUniform{};
  // 基地の範囲を切らずに収め、余る方向だけ画角を広げる。
  constexpr float SiteHalfWidth = 12.4f, SiteHalfDepth = 8.6f;
  const float HalfWorldPerPixel =
      std::max(SiteHalfWidth / Width, SiteHalfDepth / Height);
  const float HalfWidth = Width * HalfWorldPerPixel;
  const float HalfDepth = Height * HalfWorldPerPixel;
  const VertexUniform Overhead{
      glm::orthoRH_NO(-HalfWidth, HalfWidth, -HalfDepth, HalfDepth, 0.1f,
                      26.0f) *
      glm::lookAtRH(Vec3{-.30f, 20, -.70f}, Vec3{-.30f, 0, -.70f},
                    Vec3{0, 0, -1})};
  Pipeline pipeline;
  MeshBinding binding;
  return PreparePipeline(pipeline, Vertex(Overhead),
                         FlatMap<Pixel>(MapUniform)) == DrawResult::Success &&
         BindMesh(binding, pipeline, mesh) == DrawResult::Success &&
         Draw(context, pipeline, binding, Vertex(Overhead),
              FlatMap<Pixel>(MapUniform), Interior,
              &Depth) == DrawResult::Success;
}
}  // namespace samples::courtyard
