#pragma once

#include <usoralis/pico/Display.hpp>

namespace usoralis::example
{

// 仮のST7789配線。実際の基板に合わせて変更する。
inline pico::DisplayConfig BoardDisplayConfig()
{
  return {spi0, 18, 19, 17, 16, 20, 21, 40'000'000};
}

}  // namespace usoralis::example
