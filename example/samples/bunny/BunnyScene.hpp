#pragma once

#include <glm/gtc/matrix_transform.hpp>
#include <usoralis/Renderer.hpp>

#include <algorithm>

namespace samples::bunny
{
using namespace usoralis;

/// @brief Bunnyの頂点属性。
struct BunnyVertexIn
{
  glm::vec3 position;
  glm::vec3 normal;
};

/// @brief クリップ座標と視点空間の法線。
struct BunnyVertexOut
{
  Vec4 clipPosition;
  glm::vec3 normal;
};

/// @brief 透視補正付きの法線。
struct BunnyPixelIn
{
  USORALIS_INTERPOLATION(Perspective) glm::vec3 normal;
};

/// @brief 頂点変換用の行列。
struct BunnyVertexUniform
{
  glm::mat4 mvp;
  glm::mat3 normalMatrix;
};

/// @brief 視点空間の光源方向。
struct BunnyPixelUniform
{
  glm::vec3 lightDirection;
};

/// @brief 頂点をクリップ座標へ変換する。
inline BunnyVertexOut BunnyVertexMain(const BunnyVertexIn& in,
                                      const BunnyVertexUniform& uniform)
{
  const auto Clip = uniform.mvp * glm::vec4(in.position, 1.0f);
  return {Clip, uniform.normalMatrix * in.normal};
}

/// @brief 補間法線を正規化し、Lambert反射を求める。
inline Color BunnyPixelMain(const BunnyPixelIn& in,
                            const BunnyPixelUniform& uniform)
{
  const float LengthSquared = glm::dot(in.normal, in.normal);
  float diffuse = 0.0f;
  if (LengthSquared > 0.0f)
  {
    diffuse = std::max(
        0.0f, glm::dot(glm::normalize(in.normal), uniform.lightDirection));
  }
  const float Light = 0.18f + 0.82f * diffuse;
  return {static_cast<uint8_t>(230.0f * Light),
          static_cast<uint8_t>(213.0f * Light),
          static_cast<uint8_t>(184.0f * Light)};
}

/// @brief Bunnyの準備と描画を共通化する。
template <size_t V, size_t I, typename Render>
void RenderBunnyScene(float angle, const glm::vec3 (&positions)[V],
                      const glm::vec3 (&normals)[V],
                      const uint16_t (&indices)[I], float aspect, Render render,
                      float pitch = 0, float distance = 3.6f, float offsetX = 0)
{
  const glm::vec3 Center(-0.0168404f, 0.1101542f, -0.00153695f);
  const auto Rotation = glm::rotate(glm::mat4(1.0f), glm::radians(pitch),
                                    glm::vec3(1.0f, 0.0f, 0.0f)) *
                        glm::rotate(glm::mat4(1.0f), glm::radians(angle),
                                    glm::vec3(0.0f, 1.0f, 0.0f));
  const auto Model = Rotation *
                     glm::scale(glm::mat4(1.0f), glm::vec3(2.0f / 0.155699f)) *
                     glm::translate(glm::mat4(1.0f), -Center);
  const auto View =
      glm::lookAt(glm::vec3(offsetX, 0.18f, distance),
                  glm::vec3(offsetX, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
  const auto Projection =
      glm::perspective(glm::radians(40.0f), aspect, 0.1f, 10.0f);
  const auto ModelView = View * Model;
  const auto NormalMatrix = glm::mat3(View * Rotation);
  const BunnyVertexUniform VertexUniform{Projection * ModelView, NormalMatrix};
  const BunnyPixelUniform PixelUniform{
      glm::normalize(glm::vec3(-0.45f, 0.75f, 1.0f))};

  Stream streams[] = {SoA("position", positions), SoA("normal", normals)};
  const Mesh BunnyMesh{streams, indices, V};
  render(BunnyMesh, VertexUniform, PixelUniform);
}

/// @brief 同じメッシュ・PSの繰り返し描画でリンク結果を再利用する。
class DrawState
{
 public:
  /// @param variant アプリ側でVSとPSの組を識別する値。同じ番号は同じ組を表す。
  /// @note このサンプルでは各LODの頂点・属性・インデックスは不変であり、
  /// インデックスの先頭アドレスが一つのメッシュを識別する。
  template <class Pixel>
  DrawResult RenderFrame(RenderContext& ctx, const Mesh& mesh, int variant,
                         BoundVertexShader vs, BoundPixelShader<Pixel> ps,
                         BufferView<Pixel> color, const DepthBufferView& depth)
  {
    if (variant != variant_ || mesh.indices.data() != indices_)
    {
      if (variant != variant_)
      {
        const auto Result = PreparePipeline(pipeline_, vs, ps);
        if (Result != DrawResult::Success)
        {
          return Result;
        }
      }
      const auto Result = BindMesh(binding_, pipeline_, mesh);
      if (Result != DrawResult::Success)
      {
        return Result;
      }
      indices_ = mesh.indices.data();
      variant_ = variant;
    }
    return Draw(ctx, pipeline_, binding_, vs, ps, color, &depth);
  }

 private:
  Pipeline pipeline_;
  MeshBinding binding_;
  const std::uint16_t* indices_ = nullptr;
  int variant_ = -1;
};
}  // namespace samples::bunny
