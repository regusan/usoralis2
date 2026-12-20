#pragma once

#include "Geometry.hpp"

namespace samples::courtyard
{
/// @brief RGB888の上位1バイトをサンプル専用の材質に使う。
enum class OutpostFinish : uint32_t
{
  Solar = 1,
  Glass,
  Steel,
  Freight,
};

[[nodiscard]] constexpr uint32_t OutpostAlbedo(OutpostFinish finish,
                                               uint32_t color)
{
  return (static_cast<uint32_t>(finish) << 24) | (color & 0xffffffu);
}
}  // namespace samples::courtyard
