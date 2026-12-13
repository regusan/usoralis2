#include "assets/Bunny.hpp"
#include "BmpWriter.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <usoralis/Renderer.hpp>

#include <algorithm>
#include <chrono>
#include <iostream>
#include <numeric>
#include <vector>

namespace usoralis::example
{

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
BunnyVertexOut BunnyVertexMain(const BunnyVertexIn& in,
                               const BunnyVertexUniform& uniform)
{
  const auto Clip = uniform.mvp * glm::vec4(in.position, 1.0f);
  return {{Clip.x, Clip.y, Clip.z, Clip.w}, uniform.normalMatrix * in.normal};
}

/// @brief 補間法線を正規化し、Lambert反射を求める。
Color BunnyPixelMain(const BunnyPixelIn& in, const BunnyPixelUniform& uniform)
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

/// @brief 深度テスト実装前の比較用に、三角形を視点空間の平均深度順に並べる。
std::vector<uint16_t> SortTriangles(const glm::mat4& modelView)
{
  std::vector<float> depths(bunny::VertexCount);
  for (size_t i = 0; i < depths.size(); ++i)
  {
    depths[i] = (modelView * glm::vec4(bunny::Positions[i], 1.0f)).z;
  }

  std::vector<float> triangleDepths(bunny::TriangleCount);
  std::vector<size_t> order(bunny::TriangleCount);
  std::iota(order.begin(), order.end(), size_t{0});
  for (size_t i = 0; i < order.size(); ++i)
  {
    triangleDepths[i] = depths[bunny::Indices[i * 3]] +
                        depths[bunny::Indices[i * 3 + 1]] +
                        depths[bunny::Indices[i * 3 + 2]];
  }
  std::stable_sort(order.begin(), order.end(),
                   [&](size_t a, size_t b)
                   {
                     return triangleDepths[a] < triangleDepths[b];
                   });

  std::vector<uint16_t> indices;
  indices.reserve(bunny::TriangleCount * 3);
  for (auto triangle : order)
  {
    for (size_t i = 0; i < 3; ++i)
    {
      indices.push_back(bunny::Indices[triangle * 3 + i]);
    }
  }
  return indices;
}

/// @brief 全解像度のBunnyを描画し、BMPを出力する。
bool RenderBunny(float angle, const char* path)
{
  const glm::vec3 Center(-0.0168404f, 0.1101542f, -0.00153695f);
  const auto Rotation = glm::rotate(glm::mat4(1.0f), glm::radians(angle),
                                    glm::vec3(0.0f, 1.0f, 0.0f));
  const auto Model = Rotation *
                     glm::scale(glm::mat4(1.0f), glm::vec3(2.0f / 0.155699f)) *
                     glm::translate(glm::mat4(1.0f), -Center);
  const auto View = glm::lookAt(glm::vec3(0.0f, 0.18f, 3.6f), glm::vec3(0.0f),
                                glm::vec3(0.0f, 1.0f, 0.0f));
  const auto Projection =
      glm::perspective(glm::radians(40.0f),
                       static_cast<float>(Framebuffer::Width) /
                           static_cast<float>(Framebuffer::Height),
                       0.1f, 10.0f);
  const auto ModelView = View * Model;
  const auto NormalMatrix = glm::mat3(View * Rotation);
  const BunnyVertexUniform VertexUniform{Projection * ModelView, NormalMatrix};
  const BunnyPixelUniform PixelUniform{
      glm::normalize(glm::vec3(-0.45f, 0.75f, 1.0f))};

  const auto Indices = SortTriangles(ModelView);
  const Stream Streams[] = {SoA("position", bunny::Positions),
                            SoA("normal", bunny::Normals)};
  const Mesh BunnyMesh{Streams, Indices, bunny::VertexCount};
  constexpr auto Vertex = MakeVertexShader<BunnyVertexMain>();
  constexpr auto Pixel = MakePixelShader<BunnyPixelMain>();

  Framebuffer target;
  target.pixels.fill({24, 32, 44});
  const auto Start = std::chrono::steady_clock::now();
  Draw(BunnyMesh, Vertex(VertexUniform), Pixel(PixelUniform), target);
  const auto Elapsed = std::chrono::steady_clock::now() - Start;
  std::vector<Rgb8> pixels;
  pixels.reserve(target.pixels.size());
  size_t covered = 0;
  for (const auto& color : target.pixels)
  {
    if (color.r != 24 || color.g != 32 || color.b != 44)
    {
      ++covered;
    }
    pixels.push_back({color.r, color.g, color.b});
  }
  if (covered < 1000)
  {
    std::cerr << "Bunny coverage too small: " << covered << '\n';
    return false;
  }
  const auto Result =
      WriteBmp24(path, pixels, Framebuffer::Width, Framebuffer::Height);
  if (!Result)
  {
    std::cerr << BmpErrorMessage(Result.error()) << '\n';
    return false;
  }

  std::cout
      << "Bunny: vertices=" << bunny::VertexCount
      << " triangles=" << bunny::TriangleCount << " covered=" << covered
      << " draw_us="
      << std::chrono::duration_cast<std::chrono::microseconds>(Elapsed).count()
      << " " << path << '\n';
  return true;
}

}  // namespace usoralis::example

int main()
{
  using usoralis::example::RenderBunny;
  return RenderBunny(0.0f, "bunny_front.bmp") &&
                 RenderBunny(55.0f, "bunny_side.bmp") &&
                 RenderBunny(135.0f, "bunny_back.bmp")
             ? 0
             : 1;
}
