#pragma once

#include <usoralis/Renderer.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/mat4x4.hpp>
#include "OctopusPigment.hpp"

namespace samples::octopus
{
using namespace usoralis;

inline constexpr unsigned Arms = 8;
inline constexpr unsigned Joints = 4;
inline constexpr unsigned Bones = 1 + Arms * Joints;

/// @brief ボーン0は胴体。腕ごとに根元から4本を格納する。
constexpr unsigned BoneIndex(unsigned arm, unsigned joint)
{
  return 1 + arm * Joints + joint;
}

/// @brief バインド姿勢における腕の根元から先端への方向。
constexpr Vec3 ArmDirection(unsigned arm)
{
  constexpr float D = .70710678118f;
  constexpr std::array Directions{
      Vec3{1, 0, 0},  Vec3{D, 0, D},   Vec3{0, 0, 1},  Vec3{-D, 0, D},
      Vec3{-1, 0, 0}, Vec3{-D, 0, -D}, Vec3{0, 0, -1}, Vec3{D, 0, -D}};
  return Directions[arm];
}

/// @brief モデルとアニメーションで共有するバインド姿勢の関節位置。
constexpr Vec3 BindJoint(unsigned arm, unsigned joint)
{
  constexpr std::array Radius{.31f, .57f, .91f, 1.29f};
  constexpr std::array Height{.365f, .29f, .18f, .105f};
  return ArmDirection(arm) * Radius[joint] + Vec3{0, Height[joint], 0};
}

/// @brief 頂点生成の入力。weightは2本目のボーンの0〜255の重み。
struct Vertex
{
  Vec3 position, normal;
  uint32_t color;
  uint8_t bone0, bone1, weight;
};

/// @brief 二つのボーン番号と片側の重みだけを格納する。
struct Influences
{
  uint8_t bone0, bone1, weight;
};
static_assert(sizeof(Influences) == 3);

/// @brief 呼び出し元が保有する固定長の頂点および三角形ストリーム。
struct Mesh
{
  static constexpr size_t MaxVertices = 1280, MaxIndices = 6600;
  Vec3 positions[MaxVertices];
  Vec3 normals[MaxVertices];
  uint32_t colors[MaxVertices];
  Influences influences[MaxVertices];
  uint16_t indices[MaxIndices];
  size_t vertexCount = 0, indexCount = 0;
  bool full = false;

  uint16_t AddVertex(Vertex vertex);
  void AddTriangle(uint16_t a, uint16_t b, uint16_t c);
  Vertex At(size_t index) const;
  std::array<Stream, 4> Streams() const;
  usoralis::Mesh View(std::span<const Stream> streams) const;
};

/// @brief 各ボーンの現在姿勢×逆バインド行列。フレーム内で全頂点が共有する。
struct Pose
{
  std::array<glm::mat4, Bones> matrices;
};

/// @brief 8本の腕と胴体がつながったタコを、頂点ウェイト付きで生成する。
void BuildMesh(Mesh& mesh);
/// @brief phaseの1周期で連続する泳ぎ・腕の曲げ姿勢を作る。
void Animate(Pose& pose, float phase);
/// @brief アプリの解像度に合わせ、正面と上側から8本の腕を見渡す。
glm::mat4 ViewProjection(int width, int height);

/// @brief 一つの頂点で必要な密なSoA属性。
struct VertexInput
{
  Vec3 position, normal;
  uint32_t color;
  Influences influences;
};

/// @brief 動かした位置と、並進の影響を受けない法線。
struct SkinnedVertex
{
  Vec3 position, normal;
};

/// @brief 隣接する最大2ボーンで位置と法線を別々に線形ブレンドする。
inline SkinnedVertex Deform(Vec3 position, Vec3 normal, Influences influence,
                            const Pose& pose, bool rigid)
{
  if (rigid && influence.weight >= 128)
  {
    influence.bone0 = influence.bone1;
  }
  const auto& first = pose.matrices[influence.bone0];
  const Vec3 Pos = Vec3(first * Vec4{position, 1});
  const Vec3 Normal = Vec3(first * Vec4{normal, 0});
  if (rigid || influence.weight == 0 || influence.bone0 == influence.bone1)
  {
    return {Pos, glm::normalize(Normal)};
  }
  const auto& second = pose.matrices[influence.bone1];
  const float t = static_cast<float>(influence.weight) * (1.0f / 255.0f);
  const Vec3 Other = Vec3(second * Vec4{position, 1});
  const Vec3 OtherNormal = Vec3(second * Vec4{normal, 0});
  return {Pos + (Other - Pos) * t,
          glm::normalize(Normal + (OtherNormal - Normal) * t)};
}

struct VertexUniform
{
  const Pose* pose;
  glm::mat4 projection;
  bool rigid;
};

struct VertexOutput
{
  Vec4 clipPosition;
  float light;
  Vec2 skin;
  uint32_t color;
};

struct Fragment
{
  USORALIS_INTERPOLATION(NoPerspective) float light;
  USORALIS_INTERPOLATION(NoPerspective) Vec2 skin;
  USORALIS_INTERPOLATION(Flat) uint32_t color;
};

struct FragmentUniform
{
  float phase = 0.0f;
  bool animated = true;
};

/// @brief 頂点照明と、変形前の位置に固定した色素胞の座標をPSへ渡す。
inline VertexOutput SkinVertex(const VertexInput& vertex,
                               const VertexUniform& uniform)
{
  constexpr Vec3 Light{-0.38f, .77f, .51f};
  constexpr Vec3 Glint{-0.20f, .70f, .685f};
  const SkinnedVertex Skin =
      Deform(vertex.position, vertex.normal, vertex.influences, *uniform.pose,
             uniform.rigid);
  const float diffuse = std::max(0.0f, glm::dot(Light, Skin.normal));
  const float shine = std::max(0.0f, glm::dot(Glint, Skin.normal));
  const float shine2 = shine * shine;
  const float shine4 = shine2 * shine2;
  const float bounce = std::max(0.0f, -Skin.normal.z);
  constexpr Vec3 Bands{.52f, 1.27f, .92f};
  constexpr Vec3 Cells{2.48f, 1.52f, -1.26f};
  const Vec2 SkinCoord{glm::dot(Bands, vertex.position),
                       glm::dot(Cells, vertex.position)};
  return {uniform.projection * Vec4{Skin.position, 1},
          .44f + .57f * diffuse + .17f * shine4 * shine4 + .13f * bounce,
          SkinCoord, vertex.color};
}

/// @brief 出力先に合わせ、ホストRGBまたはLCDのRGB565を直接返す。
template <class Pixel>
Pixel Shade(const Fragment& in, const FragmentUniform& uniform)
{
  const Vec3 Color = uniform.animated
                         ? Pigment(in.skin, uniform.phase, in.color)
                         : Vec3{static_cast<float>((in.color >> 16) & 255u),
                                static_cast<float>((in.color >> 8) & 255u),
                                static_cast<float>(in.color & 255u)};
  const auto component = [&](float color)
  {
    return static_cast<uint8_t>(std::clamp(color * in.light, 0.0f, 255.0f));
  };
  return Pixel{component(Color.r), component(Color.g), component(Color.b)};
}

/// @brief フレームバッファを所有せず、同じ形状とパイプラインを全姿勢で用いる。
template <class Pixel>
class Scene
{
 public:
  bool Prepare(const Mesh& mesh)
  {
    const auto Streams = mesh.Streams();
    const VertexUniform Placeholder{};
    const FragmentUniform Uniform{};
    return !mesh.full && mesh.indexCount > 0 &&
           PreparePipeline(pipeline_,
                           MakeVertexShader<SkinVertex>()(Placeholder),
                           MakePixelShader<Shade<Pixel>>()(Uniform)) ==
               DrawResult::Success &&
           BindMesh(binding_, pipeline_, mesh.View(Streams)) ==
               DrawResult::Success;
  }

  bool RenderFrame(RenderContext& context, BufferView<Pixel> target,
                   DepthBufferView depth, const Pose& pose, bool rigid,
                   float pigmentPhase = 0.0f, bool animatedPigment = true) const
  {
    const VertexUniform State{
        &pose, ViewProjection(target.width, target.height), rigid};
    const FragmentUniform Uniform{pigmentPhase - std::floor(pigmentPhase),
                                  animatedPigment};
    return Draw(context, pipeline_, binding_,
                MakeVertexShader<SkinVertex>()(State),
                MakePixelShader<Shade<Pixel>>()(Uniform), target,
                &depth) == DrawResult::Success;
  }

 private:
  Pipeline pipeline_;
  MeshBinding binding_;
};

/// @brief アプリが管理する色と深度の領域を、1フレーム分だけクリアする。
template <class Pixel>
void Clear(BufferView<Pixel> target, DepthBufferView depth)
{
  for (int y = 0; y < target.height; ++y)
  {
    const int top = y * 255 / target.height;
    const Pixel Water{static_cast<uint8_t>(12 - top / 48),
                      static_cast<uint8_t>(54 - top / 8),
                      static_cast<uint8_t>(72 - top / 7)};
    const auto row = static_cast<size_t>(y);
    std::fill_n(target.pixels.begin() + row * target.stride, target.width,
                Water);
    std::fill_n(depth.pixels.begin() + row * depth.stride, depth.width,
                0xffffu);
  }
}
}  // namespace samples::octopus
