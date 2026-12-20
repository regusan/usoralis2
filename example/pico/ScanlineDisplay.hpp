#pragma once

#include <hardware/dma.h>
#include <pico/stdlib.h>
#include <usoralis/pico/Display.hpp>

#include <array>
#include <span>

namespace usoralis::example
{
/// @brief ST7789の表示窓を一度だけ設定し、RGB565を行単位でDMA送信する。
class ScanlineDisplay
{
 public:
  static constexpr int Width = pico::Display::Width;
  static constexpr int Height = pico::Display::Height;
  using Row = std::array<Rgb565, Width>;

  explicit ScanlineDisplay(pico::DisplayConfig config) : config_(config)
  {
    // ボード固有の電源・リセット・パネル初期化は既存ドライバと共通。
    {
      const pico::Display Initializer{config_};
    }
    channel_ = dma_claim_unused_channel(true);
    dmaConfig_ = dma_channel_get_default_config(channel_);
    channel_config_set_transfer_data_size(&dmaConfig_, DMA_SIZE_16);
    channel_config_set_read_increment(&dmaConfig_, true);
    channel_config_set_write_increment(&dmaConfig_, false);
    channel_config_set_dreq(&dmaConfig_, spi_get_dreq(config_.spi, true));
  }

  ScanlineDisplay(const ScanlineDisplay&) = delete;
  ScanlineDisplay& operator=(const ScanlineDisplay&) = delete;

  ~ScanlineDisplay()
  {
    if (active_)
    {
      End();
    }
    dma_channel_unclaim(channel_);
  }

  /// @brief 一画面の転送を開始する。Endまでの間、先頭行から順に送信する。
  void Begin()
  {
    gpio_put(config_.cs, false);
    WriteCommand(0x2a, Window(config_.xOffset, Width));
    WriteCommand(0x2b, Window(config_.yOffset, Height));
    WriteCommand(0x2c, {});
    gpio_put(config_.dc, true);
    spi_set_format(config_.spi, 16, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    active_ = true;
  }

  /// @brief
  /// 前の行のDMA読出しを待って次の行を送る。次のSubmit又はEndまでrowを保持する。
  void Submit(const Row& row)
  {
    dma_channel_wait_for_finish_blocking(channel_);
    dma_channel_configure(channel_, &dmaConfig_, &spi_get_hw(config_.spi)->dr,
                          row.data(), row.size(), true);
  }

  /// @brief SPIシフトレジスタを含む最終行の完了を待ち、表示窓を閉じる。
  void End()
  {
    dma_channel_wait_for_finish_blocking(channel_);
    while (spi_is_busy(config_.spi))
    {
      tight_loop_contents();
    }
    while (spi_is_readable(config_.spi))
    {
      (void)spi_get_hw(config_.spi)->dr;
    }
    spi_get_hw(config_.spi)->icr = SPI_SSPICR_RORIC_BITS;
    gpio_put(config_.cs, true);
    spi_set_format(config_.spi, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    active_ = false;
  }

 private:
  static std::array<uint8_t, 4> Window(uint16_t first, int extent)
  {
    const auto Last = static_cast<uint16_t>(first + extent - 1);
    return {static_cast<uint8_t>(first >> 8), static_cast<uint8_t>(first),
            static_cast<uint8_t>(Last >> 8), static_cast<uint8_t>(Last)};
  }

  void WriteCommand(uint8_t command, std::span<const uint8_t> data)
  {
    gpio_put(config_.dc, false);
    busy_wait_us_32(1);
    spi_write_blocking(config_.spi, &command, 1);
    if (!data.empty())
    {
      gpio_put(config_.dc, true);
      busy_wait_us_32(1);
      spi_write_blocking(config_.spi, data.data(), data.size());
    }
  }

  pico::DisplayConfig config_;
  int channel_;
  dma_channel_config dmaConfig_;
  bool active_ = false;
};
}  // namespace usoralis::example
