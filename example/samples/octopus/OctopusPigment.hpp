#pragma once

#include <algorithm>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace samples::octopus
{
/// @brief タコの体表を進む色素胞の波。色はRGB888の範囲で扱う。
inline glm::vec3 Pigment(glm::vec2 skin, float phase, uint32_t color)
{
  const glm::vec3 Base{static_cast<float>((color >> 16) & 255u),
                       static_cast<float>((color >> 8) & 255u),
                       static_cast<float>(color & 255u)};
  // 胴体の表皮と腕の先だけ。目、吸盤、腕の裏は元の材質を保つ。
  if (color != 0xe65a45u && color != 0xf18d67u)
  {
    return Base;
  }
  const auto pulse = [](float t)
  {
    // このモデルの座標範囲では正になるようにずらし、floorを整数変換に置く。
    const float positive = t + 16.0f;
    const float f = positive - static_cast<float>(static_cast<int>(positive));
    const float folded = f + f - 1.0f;
    return 1.0f - (folded < 0.0f ? -folded : folded);
  };
  const auto smooth = [](float t)
  {
    const float x = std::clamp(t, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
  };

  // 大きな色素の帯に、体表に留まった細かな斑点が遅れて広がる。
  const float bend = pulse(skin.y * .86f + skin.x * .52f);
  const float wave = pulse(skin.x * 1.50f + bend * .32f - phase);
  const float band = smooth((wave - .22f) * 1.47f);
  const float cells = pulse(skin.x * 3.9f + skin.y * .21f) *
                      pulse(skin.y * 2.05f - skin.x * .42f);
  const float spots = std::clamp((cells - .47f) * 2.0f, 0.0f, 1.0f) * band;
  return Base + glm::vec3{15.0f, 29.0f, 1.0f} +
         band * glm::vec3{-96.0f, -71.0f, 40.0f} +
         spots * glm::vec3{-37.0f, -16.0f, -8.0f};
}
}  // namespace samples::octopus
