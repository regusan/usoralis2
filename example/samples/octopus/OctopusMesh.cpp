#include "Octopus.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace samples::octopus
{
namespace
{
constexpr float Tau = 6.28318530718f;
constexpr uint32_t Coral = 0xe65a45;
constexpr uint32_t ArmTip = 0xf18d67;
constexpr uint32_t SkinShadow = 0xbb3f42;
constexpr uint32_t Under = 0xf2bd98;
constexpr uint32_t SuckerRim = 0xffdcaa;
constexpr uint32_t SuckerWell = 0xc2755d;

struct Influence
{
  uint8_t bone0;
  uint8_t bone1;
  uint8_t weight;
};

constexpr Influence Fixed{0, 0, 0};

/// @brief 近い二本の骨へ距離に応じて重みを割り当てる。
Influence FindInfluence(unsigned arm, float radius)
{
  float inner = .22f;
  uint8_t previous = 0;
  for (unsigned joint = 0; joint < Joints; ++joint)
  {
    const float Outer = glm::dot(BindJoint(arm, joint), ArmDirection(arm));
    const uint8_t Current = static_cast<uint8_t>(BoneIndex(arm, joint));
    if (radius < Outer)
    {
      const auto Weight = static_cast<uint8_t>(
          std::clamp((radius - inner) / (Outer - inner), 0.0f, 1.0f) * 255.0f +
          .5f);
      return {previous, Current, Weight};
    }
    inner = Outer;
    previous = Current;
  }
  return {previous, previous, 0};
}

/// @brief 八本の腕に共通の中心線・断面半径。小さな横曲げはシルエット用。
struct ArmRing
{
  float radial;
  float height;
  float thickness;
  float bend;
};

constexpr std::array<ArmRing, 9> ArmProfile{{
    {.18f, .409f, .115f, 0.0f},
    {.34f, .356f, .120f, 0.0f},
    {.49f, .309f, .110f, .008f},
    {.64f, .267f, .094f, .014f},
    {.81f, .207f, .082f, .025f},
    {.98f, .162f, .066f, .037f},
    {1.17f, .123f, .050f, .050f},
    {1.36f, .097f, .033f, .055f},
    {1.51f, .085f, .016f, .047f},
}};

/// @brief 描画属性をストリームへ追加する。
uint16_t Put(Mesh& mesh, Vec3 p, Vec3 n, uint32_t color, Influence weights)
{
  return mesh.AddVertex(
      {p, n, color, weights.bone0, weights.bone1, weights.weight});
}

/// @brief 一軸の楕円体。端部に重複頂点を作らず眼球と瞳を描く。
template <size_t Sides, size_t Ribs>
void Ellipsoid(Mesh& mesh, Vec3 center, Vec3 scale, uint32_t color,
               uint32_t underside)
{
  static_assert(Sides >= 3 && Ribs >= 2);
  const Vec3 Up{0, 1, 0};
  const auto Bottom = Put(mesh, center - Up * scale.y, -Up, underside, Fixed);
  std::array<uint16_t, Sides> previous{};
  for (size_t row = 1; row < Ribs; ++row)
  {
    const float Latitude = Tau * (static_cast<float>(row) / Ribs - .5f) * .5f;
    const float Circle = std::cos(Latitude), Y = std::sin(Latitude);
    std::array<uint16_t, Sides> current;
    for (size_t side = 0; side < Sides; ++side)
    {
      const float Angle = Tau * static_cast<float>(side) / Sides;
      const Vec3 Direction{std::cos(Angle) * Circle, Y,
                           std::sin(Angle) * Circle};
      const Vec3 Normal = glm::normalize(Direction / scale);
      current[side] = Put(mesh, center + Direction * scale, Normal,
                          Y < -.64f ? underside : color, Fixed);
    }
    for (size_t side = 0; side < Sides; ++side)
    {
      const auto Next = (side + 1) % Sides;
      if (row == 1)
      {
        mesh.AddTriangle(Bottom, current[side], current[Next]);
      }
      else
      {
        mesh.AddTriangle(previous[side], current[side], current[Next]);
        mesh.AddTriangle(previous[side], current[Next], previous[Next]);
      }
    }
    previous = current;
  }
  const auto Top = Put(mesh, center + Up * scale.y, Up, color, Fixed);
  for (size_t side = 0; side < Sides; ++side)
  {
    mesh.AddTriangle(previous[side], Top, previous[(side + 1) % Sides]);
  }
}

/// @brief 吸盤の縁と窪み。腕と同じスキニングで追従する。
void Sucker(Mesh& mesh, Vec3 root, Vec3 axis, Vec3 normal, float radius,
            Influence weights)
{
  constexpr size_t Sides = 6;
  const Vec3 Bitangent = glm::cross(normal, axis);
  std::array<uint16_t, Sides> outer;
  std::array<uint16_t, Sides> inner;
  const auto Well =
      Put(mesh, root + normal * .006f, normal, SuckerWell, weights);
  for (size_t i = 0; i < Sides; ++i)
  {
    const float Angle = Tau * static_cast<float>(i) / Sides;
    const Vec3 Direction = axis * std::cos(Angle) + Bitangent * std::sin(Angle);
    outer[i] =
        Put(mesh, root + Direction * radius + normal * .013f,
            glm::normalize(normal + Direction * .45f), SuckerRim, weights);
    inner[i] = Put(mesh, root + Direction * (.57f * radius) + normal * .014f,
                   normal, Under, weights);
  }
  for (size_t i = 0; i < Sides; ++i)
  {
    const auto Next = (i + 1) % Sides;
    mesh.AddTriangle(outer[i], outer[Next], inner[Next]);
    mesh.AddTriangle(outer[i], inner[Next], inner[i]);
    mesh.AddTriangle(Well, inner[i], inner[Next]);
  }
}

/// @brief 円断面をつないで滑らかに絞った腕と、左右に振った吸盤列を作る。
void MakeArm(Mesh& mesh, unsigned arm)
{
  constexpr size_t Sides = 8;
  const Vec3 Axis = ArmDirection(arm);
  const Vec3 Side{-Axis.z, 0, Axis.x};
  const Vec3 Up{0, 1, 0};
  const float CurveSign = (arm & 1u) != 0 ? -1.0f : 1.0f;
  std::array<uint16_t, Sides> previous{};
  for (size_t row = 0; row < ArmProfile.size(); ++row)
  {
    const auto& Ring = ArmProfile[row];
    const Vec3 Center =
        Axis * Ring.radial + Side * (Ring.bend * CurveSign) + Up * Ring.height;
    const Influence Weights = FindInfluence(arm, Ring.radial);
    std::array<uint16_t, Sides> current;
    for (size_t i = 0; i < Sides; ++i)
    {
      const float Around = Tau * static_cast<float>(i) / Sides;
      const float Lift = std::cos(Around);
      const Vec3 Direction = Up * Lift + Side * std::sin(Around);
      const Vec3 Normal =
          glm::normalize(Direction + Axis * (row >= 2 ? .11f : 0.f));
      const uint32_t Color = Lift < -.35f ? Under : (row >= 7 ? ArmTip : Coral);
      current[i] = Put(mesh, Center + Direction * Ring.thickness, Normal, Color,
                       Weights);
    }
    if (row == 0)
    {
      const auto Root = Put(mesh, Center, -Axis, SkinShadow, Weights);
      for (size_t i = 0; i < Sides; ++i)
      {
        mesh.AddTriangle(Root, current[(i + 1) % Sides], current[i]);
      }
    }
    else
    {
      for (size_t i = 0; i < Sides; ++i)
      {
        const auto Next = (i + 1) % Sides;
        mesh.AddTriangle(previous[i], previous[Next], current[Next]);
        mesh.AddTriangle(previous[i], current[Next], current[i]);
      }
    }
    if (row == 2 || row == 3 || row == 5)
    {
      // 外から見えるように、吸盤を下面と側面の間に交互に置く。
      const float Edge = row == 3 ? .82f * CurveSign : -.82f * CurveSign;
      const Vec3 Normal = glm::normalize(Edge * Side - .57f * Up);
      const Vec3 Root = Center + Normal * (Ring.thickness - .004f);
      Sucker(mesh, Root, Axis, Normal, Ring.thickness * .45f, Weights);
    }
    previous = current;
  }
  const auto Tip =
      Put(mesh, Axis * 1.575f + Side * (.041f * CurveSign) + Up * .085f, Axis,
          ArmTip, FindInfluence(arm, 1.575f));
  for (size_t i = 0; i < Sides; ++i)
  {
    mesh.AddTriangle(previous[i], previous[(i + 1) % Sides], Tip);
  }
}
}  // namespace

void BuildMesh(Mesh& mesh)
{
  mesh.vertexCount = mesh.indexCount = 0;
  mesh.full = false;
  for (unsigned arm = 0; arm < Arms; ++arm)
  {
    MakeArm(mesh, arm);
  }
  Ellipsoid<12, 8>(mesh, {0, .65f, -.025f}, {.445f, .393f, .386f}, Coral,
                   SkinShadow);
  for (const float sign : {-1.0f, 1.0f})
  {
    // 左右とも正面から見えるよう、眼球を少し前に張り出す。
    Ellipsoid<8, 5>(mesh, {sign * .248f, .711f, .282f}, {.154f, .138f, .133f},
                    SkinShadow, SkinShadow);
    Ellipsoid<8, 4>(mesh, {sign * .251f, .723f, .339f}, {.114f, .096f, .086f},
                    0xffe2b5, 0xd4a478);
    Ellipsoid<8, 3>(mesh, {sign * .24f, .732f, .407f}, {.062f, .071f, .042f},
                    0x19364b, 0x132838);
    Ellipsoid<5, 2>(mesh, {sign * .24f - .02f, .762f, .443f},
                    {.021f, .023f, .012f}, 0xfff3d4, 0xf3d097);
  }
}

}  // namespace samples::octopus
