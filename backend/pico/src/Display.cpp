#include <usoralis/pico/Display.hpp>

#include <hardware/clocks.h>
#include <hardware/dma.h>
#include <hardware/regs/pio.h>

#include <pico/stdlib.h>
#include "LcdTx.pio.h"

#include <algorithm>
#include <cstdio>

namespace usoralis::pico
{

Display::Display(DisplayConfig config)
    : config(config),
      channel(dma_claim_unused_channel(true)),
      sm(pio_claim_unused_sm(pio, true)),
      offset(pio_add_program(pio, &lcd_tx_program)),
      baudRate(0)
{
  spi_init(config.spi, config.baudRate);
  const auto SysHz = clock_get_hz(clk_sys);
  // 整数分周でSCKのHigh/Low幅を一定に保つ。
  const auto Divider = std::max<uint32_t>(
      1, (SysHz + 2 * config.baudRate - 1) / (2 * config.baudRate));
  baudRate = SysHz / (2 * Divider);
  auto smConfig = lcd_tx_program_get_default_config(offset);
  sm_config_set_out_pins(&smConfig, config.mosi, 1);
  sm_config_set_sideset_pins(&smConfig, config.sck);
  sm_config_set_out_shift(&smConfig, false, true, 16);
  sm_config_set_fifo_join(&smConfig, PIO_FIFO_JOIN_TX);
  sm_config_set_clkdiv(&smConfig, static_cast<float>(Divider));
  pio_sm_init(pio, sm, offset, &smConfig);
  pio_sm_set_consecutive_pindirs(pio, sm, config.sck, 1, true);
  pio_sm_set_consecutive_pindirs(pio, sm, config.mosi, 1, true);
  std::printf("PIO SPI: %lu Hz\n", static_cast<unsigned long>(baudRate));
  spi_set_format(config.spi, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
  gpio_set_function(config.sck, GPIO_FUNC_SPI);
  gpio_set_function(config.mosi, GPIO_FUNC_SPI);
  // 旧筐体のSPI配線でのリンギングを抑える。
  for (auto pin : {config.sck, config.mosi})
  {
    gpio_set_slew_rate(pin, GPIO_SLEW_RATE_SLOW);
    gpio_set_drive_strength(pin, GPIO_DRIVE_STRENGTH_4MA);
  }
  for (auto pin : {config.cs, config.dc, config.reset, config.backlight})
  {
    gpio_init(pin);
    gpio_put(pin, pin == config.cs);
    gpio_set_dir(pin, GPIO_OUT);
  }
  gpio_put(config.reset, true);
  sleep_ms(100);
  gpio_put(config.reset, false);
  sleep_ms(100);
  gpio_put(config.reset, true);
  sleep_ms(100);

  // 旧uSolarisの実機向けST7789初期化値を踏襲する。
  Command(0x36, std::span<const uint8_t>(&config.madctl, 1));
  const uint8_t Format[] = {0x05};
  const uint8_t Porch[] = {0x0c, 0x0c, 0x00, 0x33, 0x33};
  const uint8_t Gate[] = {0x35};
  const uint8_t Vcom[] = {0x19};
  const uint8_t Lcm[] = {0x2c};
  const uint8_t VdvVrh[] = {0x01};
  const uint8_t Vrh[] = {0x12};
  const uint8_t Vdv[] = {0x20};
  const uint8_t FrameRate[] = {0x0f};
  const uint8_t Power[] = {0xa4, 0xa1};
  Command(0x3a, Format);
  Command(0xb2, Porch);
  Command(0xb7, Gate);
  Command(0xbb, Vcom);
  Command(0xc0, Lcm);
  Command(0xc2, VdvVrh);
  Command(0xc3, Vrh);
  Command(0xc4, Vdv);
  Command(0xc6, FrameRate);
  Command(0xd0, Power);
  Command(0x21);
  Command(0x11);
  sleep_ms(120);
  Command(0x29);
  gpio_put(config.backlight, true);
}

Display::~Display()
{
  Wait();
  pio_sm_unclaim(pio, sm);
  pio_remove_program(pio, &lcd_tx_program, offset);
  dma_channel_unclaim(channel);
}

void Display::Command(uint8_t command, std::span<const uint8_t> data)
{
  // DC/CSのセットアップ・ホールド時間をクロック周波数に依存させない。
  auto send = [&](bool isData, uint8_t value)
  {
    gpio_put(config.dc, isData);
    busy_wait_us_32(1);
    gpio_put(config.cs, false);
    busy_wait_us_32(1);
    spi_write_blocking(config.spi, &value, 1);
    busy_wait_us_32(1);
    gpio_put(config.cs, true);
    busy_wait_us_32(1);
  };
  send(false, command);
  for (auto value : data)
  {
    send(true, value);
  }
}

void Display::BeginFrame()
{
  auto window = [](uint16_t first, uint16_t last)
  {
    return std::array<uint8_t, 4>{
        static_cast<uint8_t>(first >> 8), static_cast<uint8_t>(first),
        static_cast<uint8_t>(last >> 8), static_cast<uint8_t>(last)};
  };
  Command(0x2a,
          window(config.xOffset, config.xOffset + FramebufferView::Width - 1));
  Command(0x2b,
          window(config.yOffset, config.yOffset + FramebufferView::Height - 1));
  Command(0x2c);
  gpio_put(config.dc, true);
  busy_wait_us_32(1);
  gpio_put(config.cs, false);
  busy_wait_us_32(1);
}

void Display::Submit(
    std::span<const Rgb565, FramebufferView::PixelCount> pixels)
{
  Wait();
  BeginFrame();
  pio_sm_set_enabled(pio, sm, false);
  pio_sm_clear_fifos(pio, sm);
  pio_sm_restart(pio, sm);
  pio_sm_exec(pio, sm, pio_encode_jmp(offset));
  pio_gpio_init(pio, config.sck);
  pio_gpio_init(pio, config.mosi);
  // 16bitのナローストアはFIFOの両ハーフワードに複製される。
  auto dmaConfig = dma_channel_get_default_config(channel);
  channel_config_set_transfer_data_size(&dmaConfig, DMA_SIZE_16);
  channel_config_set_read_increment(&dmaConfig, true);
  channel_config_set_write_increment(&dmaConfig, false);
  channel_config_set_dreq(&dmaConfig, pio_get_dreq(pio, sm, true));
  pio_interrupt_clear(pio, sm);
  pio_sm_put_blocking(pio, sm, pixels.size() * 16 - 1);
  pio_sm_set_enabled(pio, sm, true);
  dma_channel_configure(channel, &dmaConfig, &pio->txf[sm], pixels.data(),
                        pixels.size(), true);
  pending = true;
}

void Display::Wait()
{
  if (!pending)
  {
    return;
  }
  dma_channel_wait_for_finish_blocking(channel);
  // DMA終了後もFIFOに残るビットがあるため、PIOの完了IRQを待つ。
  while (!pio_interrupt_get(pio, sm))
  {
    tight_loop_contents();
  }
  pio_sm_set_enabled(pio, sm, false);
  pio_interrupt_clear(pio, sm);
  busy_wait_us_32(1);
  gpio_put(config.cs, true);
  gpio_set_function(config.sck, GPIO_FUNC_SPI);
  gpio_set_function(config.mosi, GPIO_FUNC_SPI);
  pending = false;
}

void Display::Present(
    std::span<const Rgb565, FramebufferView::PixelCount> pixels)
{
  Submit(pixels);
  Wait();
}

void Display::PresentSpi(
    std::span<const Rgb565, FramebufferView::PixelCount> pixels, bool dma)
{
  Wait();
  BeginFrame();
  spi_set_format(config.spi, 16, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
  const auto* data = reinterpret_cast<const uint16_t*>(pixels.data());
  if (dma)
  {
    auto dmaConfig = dma_channel_get_default_config(channel);
    channel_config_set_transfer_data_size(&dmaConfig, DMA_SIZE_16);
    channel_config_set_read_increment(&dmaConfig, true);
    channel_config_set_write_increment(&dmaConfig, false);
    channel_config_set_dreq(&dmaConfig, spi_get_dreq(config.spi, true));
    dma_channel_configure(channel, &dmaConfig, &spi_get_hw(config.spi)->dr,
                          data, pixels.size(), true);
    dma_channel_wait_for_finish_blocking(channel);
  }
  else
  {
    spi_write16_blocking(config.spi, data, pixels.size());
  }
  EndFrame();
  spi_set_format(config.spi, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
}

uint32_t Display::BaudRate() const
{
  return baudRate;
}

uint32_t Display::SpiBaudRate() const
{
  return spi_get_baudrate(config.spi);
}

void Display::EndFrame()
{
  while (spi_is_busy(config.spi))
  {
    tight_loop_contents();
  }
  // SPIは送信時にも受信するため、受信FIFOとオーバーランをクリアする。
  while (spi_is_readable(config.spi))
  {
    (void)spi_get_hw(config.spi)->dr;
  }
  spi_get_hw(config.spi)->icr = SPI_SSPICR_RORIC_BITS;
  busy_wait_us_32(1);
  gpio_put(config.cs, true);
  busy_wait_us_32(1);
}

}  // namespace usoralis::pico
