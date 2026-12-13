#pragma once

#include <hardware/spi.h>
#include <usoralis/Renderer.hpp>

namespace usoralis::pico
{

/// @brief SPI接続のST7789用設定（240×240、旧uSolaris筐体）。
struct DisplayConfig
{
  spi_inst_t* spi;
  unsigned int sck, mosi, cs, dc, reset, backlight;
  uint32_t baudRate;
  uint16_t xOffset = 0, yOffset = 0;
  uint8_t madctl = 0x60;
};

/// @brief ST7789へのRGB565転送を担当する。
class Display
{
 public:
  explicit Display(DisplayConfig config);
  ~Display();
  Display(const Display&) = delete;
  Display& operator=(const Display&) = delete;

  /// @brief RGB888から1行ずつ変換し、DMAで転送する。
  void Present(const Framebuffer& target);

 private:
  void Command(uint8_t command, std::span<const uint8_t> data = {});
  DisplayConfig config;
  int channel;
  std::array<uint8_t, Framebuffer::Width * 2> line{};
};

}  // namespace usoralis::pico
