#pragma once

#include <usoralis/pico/Display.hpp>

namespace usoralis::example
{

// 旧uSolarisの配線。左側を視点回転、右側を移動に使用する。
inline constexpr unsigned LookUp = 16;
inline constexpr unsigned LookDown = 14;
inline constexpr unsigned LookLeft = 17;
inline constexpr unsigned LookRight = 13;
inline constexpr unsigned MoveUp = 3;
inline constexpr unsigned MoveDown = 4;
inline constexpr unsigned MoveLeft = 2;
inline constexpr unsigned MoveRight = 6;
inline constexpr unsigned Start = 27;
inline constexpr unsigned Select = 26;

inline pico::DisplayConfig BoardDisplayConfig()
{
  return {spi1, 10, 11, 9, 8, 12, 7, 62'500'000};
}

}  // namespace usoralis::example
