#pragma once

#include <hardware/pio.h>
#include <hardware/spi.h>
#include <usoralis/PixelFormats.hpp>

#include <cstddef>
#include <span>

namespace usoralis::pico
{

/// @brief SPI接続のST7789用設定。
struct DisplayConfig
{
  spi_inst_t* spi;
  unsigned int sck, mosi, cs, dc, reset, backlight;
  uint32_t baudRate;
  uint16_t xOffset = 0, yOffset = 0;
  uint8_t madctl = 0x60;
};

/// @brief RGB565のフレームをPIOとDMAで直接送信する。
class Display
{
 public:
  static constexpr int Width = 240;
  static constexpr int Height = 240;
  static constexpr std::size_t PixelCount = Width * Height;

  explicit Display(DisplayConfig config);
  ~Display();
  Display(const Display&) = delete;
  Display& operator=(const Display&) = delete;

  /// @brief 転送終了まで待つ。送信中のバッファは変更しないこと。
  void Wait();
  /// @brief 前回の転送を待ち、新しい非同期転送を開始する。
  void Submit(std::span<const Rgb565, PixelCount> pixels);
  /// @brief 同期転送を行う。
  void Present(std::span<const Rgb565, PixelCount> pixels);
  /// @brief ハードウェアSPIで比較用のCPU/DMA転送を行う。
  void PresentSpi(std::span<const Rgb565, PixelCount> pixels, bool dma);
  /// @brief PIOによるSCKの設定周波数。
  uint32_t BaudRate() const;
  /// @brief ハードウェアSPIの設定周波数。
  uint32_t SpiBaudRate() const;

 private:
  void BeginFrame();
  void EndFrame();
  void Command(uint8_t command, std::span<const uint8_t> data = {});
  DisplayConfig config;
  int channel;
  PIO pio = pio0;
  unsigned sm;
  unsigned offset;
  uint32_t baudRate;
  bool pending = false;
};

}  // namespace usoralis::pico
