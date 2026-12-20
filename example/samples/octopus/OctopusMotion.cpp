#include "Octopus.hpp"

#include <array>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <numbers>

namespace samples::octopus
{
/// @brief 1周期のうねりを足の付け根から先へ遅らせ、関節の長さを保って曲げる。
void Animate(Pose& pose, float phase)
{
  constexpr float Turn = 2.0f * std::numbers::pi_v<float>;
  constexpr Vec3 Up{0.0f, 1.0f, 0.0f};
  constexpr std::array<float, Joints> BaseCurl{.10f, .24f, .38f, .51f};
  constexpr std::array<float, Joints> WaveCurl{.09f, .20f, .33f, .45f};
  constexpr std::array<float, Joints> SideSwing{.035f, .065f, .085f, .105f};
  const float angle = (phase - std::floor(phase)) * Turn;
  // 頭と足の付け根を同じ量だけ持ち上げ、継ぎ目を開かない。
  pose.matrices[0] =
      glm::translate(glm::mat4{1.0f}, Vec3{.036f * std::sin(angle),
                                           .060f + .040f * std::cos(angle),
                                           .026f * std::sin(angle + .78f)});
  for (unsigned arm = 0; arm < Arms; ++arm)
  {
    const float azimuth = static_cast<float>(arm) * (Turn / Arms);
    const float wave = angle + azimuth;
    const Vec3 liftAxis{-std::sin(azimuth), 0, std::cos(azimuth)};
    auto previous = pose.matrices[0];
    for (unsigned joint = 0; joint < Joints; ++joint)
    {
      const Vec3 bind = BindJoint(arm, joint);
      const Vec3 pivot = Vec3(previous * glm::vec4{bind, 1.0f});
      const float delay = .68f * static_cast<float>(joint);
      const float curl =
          BaseCurl[joint] + WaveCurl[joint] * std::sin(wave - delay);
      const float yaw = SideSwing[joint] * std::sin(wave - delay + 1.18f);
      // 回転を足した後もこの関節自体は親と同じ場所に固定する。
      previous = glm::rotate(glm::rotate(previous, yaw, Up), curl, liftAxis);
      previous[3] = glm::vec4{pivot - glm::mat3{previous} * bind, 1.0f};
      pose.matrices[BoneIndex(arm, joint)] = previous;
    }
  }
}
}  // namespace samples::octopus
