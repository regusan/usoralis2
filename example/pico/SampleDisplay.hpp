#pragma once

#include "Board.hpp"

#include <pico/stdlib.h>
#include <array>
#include <usoralis/Renderer.hpp>

namespace usoralis::example
{
inline constexpr int LcdWidth = pico::Display::Width;
inline constexpr int LcdHeight = pico::Display::Height;
using LcdPixels = std::array<Rgb565, pico::Display::PixelCount>;
using LcdDepth = std::array<uint16_t, pico::Display::PixelCount>;

/// @brief 表示面をRGB565のままレンダラーへ渡す。
inline BufferView<Rgb565> LcdView(LcdPixels& pixels)
{
  return {pixels, LcdWidth, LcdHeight, LcdWidth};
}

/// @brief アプリが保有する深度面を渡す。
inline DepthBufferView LcdDepthView(LcdDepth& depth)
{
  return {depth, LcdWidth, LcdHeight, LcdWidth};
}

/// @brief 静止画を転送してLCDに保持する。
[[noreturn]] inline void ShowFrame(const LcdPixels& pixels)
{
  pico::Display display(BoardDisplayConfig());
  display.Present(pixels);
  for (;;)
  {
    sleep_ms(1000);
  }
}
}  // namespace usoralis::example
