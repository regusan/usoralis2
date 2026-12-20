#pragma once

#include <array>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <usoralis/Renderer.hpp>

namespace samples::layout
{
using namespace usoralis;
extern const uint16_t QuadIndices[6];
extern const uint16_t BoxIndices[36];
extern const Vec3 Quad[4];
extern const Vec3 Route[4];
extern const Vec3 Player[3];
extern const uint16_t Triangle[3];
extern const Vec3 Ground[4];
extern const Vec3 Foreground[3];
extern const Vec3 Peak[3];

/// @brief 単色で描く頂点。
struct VertexInput
{
  Vec3 position;
};

/// @brief 深度比較用にワールド座標を渡す。
struct VertexOutput
{
  Vec4 clipPosition;
  Vec3 world;
};

/// @brief ビューと投影をまとめた行列。
struct VertexUniform
{
  glm::mat4 matrix;
};

/// @brief 単色のマテリアル。
struct SolidUniform
{
  Color color;
};

/// @brief 影の参照に必要なワールド座標。
struct ShadowInput
{
  Vec3 world;
};

/// @brief ワールド座標を光源の描画先へ変換する。
struct ShadowUniform
{
  glm::mat4 light;
  DepthBufferView depth;
  Color color;
};

/// @brief クリップ座標を計算し、元の位置を後段へ渡す。
inline VertexOutput VertexMain(const VertexInput& in,
                               const VertexUniform& uniform)
{
  return {uniform.matrix * Vec4{in.position, 1.0f}, in.position};
}

/// @brief 属性を読まないシェーダー入力。
struct EmptyInput
{
};

/// @brief デプス付き単色パスの出力色を返す。
template <class Pixel>
Pixel SolidFragment(const EmptyInput&, const SolidUniform& uniform)
{
  return Pixel{uniform.color};
}

/// @brief D16を最近傍で参照して、他の面に遮られた画素を暗くする。
template <class Pixel>
Pixel ShadowFragment(const ShadowInput& in, const ShadowUniform& uniform)
{
  const Vec4 Clip = uniform.light * Vec4{in.world, 1.0f};
  const Vec3 Ndc = Vec3{Clip} / Clip.w;
  const int X = static_cast<int>((Ndc.x + 1.0f) * 0.5f * uniform.depth.width);
  const int Y = static_cast<int>((1.0f - Ndc.y) * 0.5f * uniform.depth.height);
  bool shadow = false;
  if (X >= 0 && X < uniform.depth.width && Y >= 0 && Y < uniform.depth.height &&
      Ndc.z >= -1.0f && Ndc.z <= 1.0f)
  {
    const float Stored =
        static_cast<float>(uniform.depth.pixels[Y * uniform.depth.stride + X]);
    // D16の量子化より大きめのバイアスでサンプル自身の影を抑える。
    shadow = (Ndc.z + 1.0f) * 32767.5f > Stored + 570.0f;
  }
  const Color Base = uniform.color;
  if (shadow)
  {
    return {static_cast<uint8_t>(Base.r / 3), static_cast<uint8_t>(Base.g / 3),
            static_cast<uint8_t>(Base.b / 3)};
  }
  return Pixel{Base};
}

inline constexpr auto Vertex = MakeVertexShader<VertexMain>();
template <class Pixel>
inline constexpr auto Solid = MakePixelShader<SolidFragment<Pixel>>();
template <class Pixel>
inline constexpr auto Shadow = MakePixelShader<ShadowFragment<Pixel>>();
/// @brief 色と深度の範囲を一つの描画に束縛する。
template <class Ps, class Pixel, size_t Count, size_t IndexCount>
bool DrawMesh(RenderContext& context, const Pipeline& pipeline,
              const Vec3 (&positions)[Count],
              const uint16_t (&indices)[IndexCount],
              const VertexUniform& uniform, Ps ps, BufferView<Pixel> color,
              const DepthBufferView* depth = nullptr,
              const std::optional<Viewport>& viewport = std::nullopt)
{
  Stream attributes[] = {SoA("position", positions)};
  const Mesh Source{attributes, indices, Count};
  MeshBinding binding;
  return BindMesh(binding, pipeline, Source) == DrawResult::Success &&
         Draw(context, pipeline, binding, Vertex(uniform), ps, color, depth,
              viewport) == DrawResult::Success;
}

/// @brief 画面内の矩形へ平面図を直接描く。
template <class Pixel>
bool Minimap(RenderContext& context, BufferView<Pixel> full,
             BufferView<Pixel> inset, Viewport mainArea, Viewport routeArea)
{
  constexpr VertexUniform Identity{glm::mat4{1.0f}};
  constexpr SolidUniform Floor{{48, 66, 88}}, Panel{{23, 99, 91}},
      Path{{113, 226, 171}}, Marker{{251, 185, 77}};
  constexpr SolidUniform MainPath{{62, 144, 146}}, MainMarker{{218, 152, 80}};
  Pipeline pipeline;
  return PreparePipeline(pipeline, Vertex(Identity), Solid<Pixel>(Floor)) ==
             DrawResult::Success &&
         DrawMesh(context, pipeline, Quad, QuadIndices, Identity,
                  Solid<Pixel>(Floor), full, nullptr, mainArea) &&
         DrawMesh(context, pipeline, Route, QuadIndices, Identity,
                  Solid<Pixel>(MainPath), full, nullptr, mainArea) &&
         DrawMesh(context, pipeline, Player, Triangle, Identity,
                  Solid<Pixel>(MainMarker), full, nullptr, mainArea) &&
         DrawMesh(context, pipeline, Quad, QuadIndices, Identity,
                  Solid<Pixel>(Panel), inset) &&
         DrawMesh(context, pipeline, Route, QuadIndices, Identity,
                  Solid<Pixel>(Path), inset, nullptr, routeArea) &&
         DrawMesh(context, pipeline, Player, Triangle, Identity,
                  Solid<Pixel>(Marker), inset);
}
/// @brief 箱を組み合わせて段差と柱を描く。
template <class Ps, class Pixel>
bool DrawBox(RenderContext& context, const Pipeline& pipeline, Vec3 lo, Vec3 hi,
             const VertexUniform& uniform, Ps ps, BufferView<Pixel> color,
             const DepthBufferView* depth)
{
  const Vec3 Points[] = {{lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z},
                         {hi.x, lo.y, hi.z}, {lo.x, lo.y, hi.z},
                         {lo.x, hi.y, lo.z}, {hi.x, hi.y, lo.z},
                         {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}};
  return DrawMesh(context, pipeline, Points, BoxIndices, uniform, ps, color,
                  depth);
}

/// @brief 光源からの深度を別パスのシェーダー入力に使う。
template <class Pixel>
bool CastShadow(RenderContext& context, BufferView<Pixel> target,
                DepthBufferView eyeDepth, BufferView<Pixel> dummy,
                DepthBufferView lightDepth)
{
  const VertexUniform Light{
      glm::orthoRH_NO(-4.0f, 4.0f, -4.0f, 4.0f, 0.1f, 20.0f) *
      glm::lookAtRH(Vec3{-5, 8, 4}, Vec3{0, 0, 0}, Vec3{0, 1, 0})};
  const VertexUniform Eye{
      glm::orthoRH_NO(-4.5f, 4.5f, -3.4f, 3.4f, 0.1f, 30.0f) *
      glm::lookAtRH(Vec3{6, 5, 7}, Vec3{0, 0.4f, 0}, Vec3{0, 1, 0})};
  constexpr SolidUniform Zero{{0, 0, 0}};
  const ShadowUniform Bed{Light.matrix, lightDepth, {159, 185, 170}};
  const ShadowUniform LowerStep{Light.matrix, lightDepth, {178, 130, 80}};
  const ShadowUniform Step{Light.matrix, lightDepth, {237, 178, 105}};
  const ShadowUniform Pillar{Light.matrix, lightDepth, {217, 227, 245}};
  // 光源パスは深度だけを使い、色は呼び出し側のダミー面へ書き込む。
  Pipeline lightPipeline, eyePipeline;
  return PreparePipeline(lightPipeline, Vertex(Light), Solid<Pixel>(Zero)) ==
             DrawResult::Success &&
         PreparePipeline(eyePipeline, Vertex(Eye), Shadow<Pixel>(Bed)) ==
             DrawResult::Success &&
         DrawBox(context, lightPipeline, {-3, -0.22f, -2.5f}, {3, 0, 2.5f},
                 Light, Solid<Pixel>(Zero), dummy, &lightDepth) &&
         DrawBox(context, lightPipeline, {-0.9f, 0, -1.8f},
                 {2.55f, 0.18f, 1.55f}, Light, Solid<Pixel>(Zero), dummy,
                 &lightDepth) &&
         DrawBox(context, lightPipeline, {-0.4f, 0.18f, -1.6f},
                 {2.2f, 0.38f, 1.2f}, Light, Solid<Pixel>(Zero), dummy,
                 &lightDepth) &&
         DrawBox(context, lightPipeline, {0.05f, 0.38f, -0.75f},
                 {0.72f, 1.9f, -0.07f}, Light, Solid<Pixel>(Zero), dummy,
                 &lightDepth) &&
         DrawBox(context, eyePipeline, {-3, -0.22f, -2.5f}, {3, 0, 2.5f}, Eye,
                 Shadow<Pixel>(Bed), target, &eyeDepth) &&
         DrawBox(context, eyePipeline, {-0.9f, 0, -1.8f}, {2.55f, 0.18f, 1.55f},
                 Eye, Shadow<Pixel>(LowerStep), target, &eyeDepth) &&
         DrawBox(context, eyePipeline, {-0.4f, 0.18f, -1.6f},
                 {2.2f, 0.38f, 1.2f}, Eye, Shadow<Pixel>(Step), target,
                 &eyeDepth) &&
         DrawBox(context, eyePipeline, {0.05f, 0.38f, -0.75f},
                 {0.72f, 1.9f, -0.07f}, Eye, Shadow<Pixel>(Pillar), target,
                 &eyeDepth);
}
/// @brief ピクセル中心がアーチ内にあるか判定する。
inline bool Arch(int x, int y, int radius)
{
  constexpr int CenterX = 80, Spring = 53, Floor = 102;
  const int Dx = x - CenterX, Dy = y - Spring;
  return std::abs(Dx) <= radius && y <= Floor + radius - 26 &&
         (y >= Spring || Dx * Dx + Dy * Dy <= radius * radius);
}

/// @brief 描画済みの深度を見て、前景を残しながらアーチ内だけ別の絵に置く。
template <class Pixel>
bool Portal(RenderContext& context, BufferView<Pixel> target,
            BufferView<Pixel> remote, DepthBufferView sceneDepth)
{
  constexpr VertexUniform Identity{glm::mat4{1.0f}};
  constexpr SolidUniform Floor{{88, 66, 64}}, Fore{{239, 177, 100}},
      Mountain{{20, 70, 93}};
  Pipeline pipeline;
  if (target.width <= 0 || target.height <= 0 || target.width != remote.width ||
      target.height != remote.height || target.width != sceneDepth.width ||
      target.height != sceneDepth.height ||
      PreparePipeline(pipeline, Vertex(Identity), Solid<Pixel>(Floor)) !=
          DrawResult::Success ||
      !DrawMesh(context, pipeline, Ground, QuadIndices, Identity,
                Solid<Pixel>(Floor), target, &sceneDepth) ||
      !DrawMesh(context, pipeline, Foreground, Triangle, Identity,
                Solid<Pixel>(Fore), target, &sceneDepth) ||
      !DrawMesh(context, pipeline, Peak, Triangle, Identity,
                Solid<Pixel>(Mountain), remote))
  {
    return false;
  }
  constexpr uint16_t PortalDepth = 0x8000u;

  for (int y = 0; y < target.height; ++y)
  {
    for (int x = 0; x < target.width; ++x)
    {
      const int ArchX = static_cast<int>(int64_t{x} * 160 / target.width);
      const int ArchY = static_cast<int>(int64_t{y} * 120 / target.height);
      if (!Arch(ArchX, ArchY, 30))
      {
        continue;
      }

      if (sceneDepth.pixels[y * sceneDepth.stride + x] <= PortalDepth)
      {
        continue;
      }
      target.pixels[y * target.stride + x] =
          Arch(ArchX, ArchY, 26) ? remote.pixels[y * remote.stride + x]
                                 : Pixel{208, 145, 89};
    }
  }
  return true;
}

}  // namespace samples::layout
