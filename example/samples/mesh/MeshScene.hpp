#pragma once

#include <algorithm>
#include <usoralis/Renderer.hpp>

namespace samples::mesh
{
using namespace usoralis;

// ---- ユーザーが定義するシェーダー ----
/// @brief サンプルで使うGLMのUV座標。
using Uv = glm::vec2;

/// @brief サンプル頂点シェーダーの入力。
struct VertexIn
{
  Vec2 position;
  Uv uv;
};
/// @brief サンプル頂点シェーダーの出力。
struct VertexOut
{
  Vec4 clipPosition;
  Uv uv;
  float light;
  uint32_t id;
};
/// @brief 透視補正付きUVシェーダーの入力。
struct UvIn
{
  USORALIS_INTERPOLATION(Perspective) Uv uv;
};
/// @brief 線形補間とFlat補間を用いるシェーダーの入力。
struct LitIn
{
  USORALIS_INTERPOLATION(NoPerspective) float light;
  USORALIS_INTERPOLATION(Flat) uint32_t id;
};
/// @brief サンプル頂点シェーダーのUniform。
struct VertexUniform
{
  float offsetX;
  uint32_t id;
};
/// @brief サンプルピクセルシェーダーのUniform。
struct PixelUniform
{
  float brightness;
};

/// @brief サンプル頂点をクリップ座標に変換する。
inline VertexOut VertexMain(const VertexIn& in, const VertexUniform& u)
{
  float w = 1.0f + 0.5f * in.uv.y;
  return {{(in.position.x + u.offsetX) * w, in.position.y * w, 0, w},
          in.uv,
          0.2f + 0.8f * in.uv.y,
          u.id};
}

// UVを透視補正付きで補間し、チェッカーボードを描画する。
/// @brief UV座標からチェッカーボード色を生成する。
inline Color UvMain(const UvIn& in, const PixelUniform& u)
{
  int x = int(in.uv.x * 8), y = int(in.uv.y * 8);
  auto gray = static_cast<uint8_t>(std::clamp(u.brightness, 0.0f, 1.0f) *
                                   (((x + y) & 1) ? 235.0f : 55.0f));
  return {gray, gray, gray};
}

// 明るさは線形補間、IDはFlat補間する。
/// @brief 明るさとIDに応じた色を生成する。
inline Color LitMain(const LitIn& in, const PixelUniform& u)
{
  auto level = std::clamp(in.light * u.brightness, 0.0f, 1.0f);
  auto gray = static_cast<uint8_t>(level * 255);
  return in.id == 2 ? Color{gray, gray, gray} : Color{255, 0, 255};
}

// ---- シェーダー登録 ----
inline constexpr auto Vertex = MakeVertexShader<VertexMain>();
inline constexpr auto PixelUv = MakePixelShader<UvMain>();
inline constexpr auto PixelLit = MakePixelShader<LitMain>();

/// @brief 属性順の異なる、サンプル用三角形または四角形を参照する。
Mesh Geometry(bool quad);

/// @brief アプリが束縛したPSの画素型を保ってMeshを描く。
template <class Pixel>
DrawResult RenderFrame(RenderContext& ctx, const Mesh& mesh,
                       BoundPixelShader<Pixel> ps, BufferView<Pixel> target)
{
  const VertexUniform Transform{0, 2};
  const auto Vs = Vertex(Transform);
  Pipeline pipeline;
  MeshBinding binding;
  auto result = PreparePipeline(pipeline, Vs, ps);
  if (result == DrawResult::Success)
  {
    result = BindMesh(binding, pipeline, mesh);
  }
  return result == DrawResult::Success
             ? Draw(ctx, pipeline, binding, Vs, ps, target)
             : result;
}
}  // namespace samples::mesh
