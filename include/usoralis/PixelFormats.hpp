#pragma once

#include <cstdint>

namespace usoralis
{

/// @brief RGB888の出力色。
struct Color
{
  uint8_t r, g, b;
};

/// @brief RGB565のネイティブ画素。シェーダーのRGB888から書き込み時に変換する。
struct Rgb565
{
  uint16_t value = 0;

  constexpr Rgb565() = default;
  constexpr Rgb565(uint8_t r, uint8_t g, uint8_t b)
      : value(static_cast<uint16_t>(((r & 0xf8u) << 8) | ((g & 0xfcu) << 3) |
                                    (b >> 3)))
  {
  }
  constexpr Rgb565(Color color) : Rgb565(color.r, color.g, color.b)
  {
  }
};
static_assert(sizeof(Rgb565) == 2);
static_assert(Rgb565{255, 0, 0}.value == 0xf800);
static_assert(Rgb565{0, 255, 0}.value == 0x07e0);
static_assert(Rgb565{0, 0, 255}.value == 0x001f);
static_assert(Rgb565{255, 255, 255}.value == 0xffff);

}  // namespace usoralis
