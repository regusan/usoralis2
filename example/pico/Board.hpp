#pragma once

#include <usoralis/pico/Display.hpp>

namespace usoralis::example
{

// 旧uSolarisのLcdDriver.hppと同じ配線。
inline pico::DisplayConfig BoardDisplayConfig()
{
  return {spi1, 10, 11, 9, 8, 12, 7, 62'500'000};
}

}  // namespace usoralis::example
