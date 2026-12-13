#include <usoralis/pico/Display.hpp>

#include <hardware/dma.h>
#include <pico/stdlib.h>

#include <cstdio>

namespace usoralis::pico
{

Display::Display(DisplayConfig config)
    : config(config), channel(dma_claim_unused_channel(true))
{
  const auto ActualBaudRate = spi_init(config.spi, config.baudRate);
  std::printf("SPI: %u Hz\n", ActualBaudRate);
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
          window(config.xOffset, config.xOffset + Framebuffer::Width - 1));
  Command(0x2b,
          window(config.yOffset, config.yOffset + Framebuffer::Height - 1));
  Command(0x2c);
  gpio_put(config.dc, true);
  busy_wait_us_32(1);
  gpio_put(config.cs, false);
  busy_wait_us_32(1);

}

void Display::Pack(std::span<const Color> source, std::span<uint8_t> dest)
{
  for (size_t x = 0; x < source.size(); ++x)
  {
    const auto& color = source[x];
    const uint16_t Packed =
        ((color.r & 0xf8u) << 8) | ((color.g & 0xfcu) << 3) | (color.b >> 3);
    dest[x * 2] = static_cast<uint8_t>(Packed >> 8);
    dest[x * 2 + 1] = static_cast<uint8_t>(Packed);
  }
}

void Display::Present(const Framebuffer& target)
{
  BeginFrame();
  auto dmaConfig = dma_channel_get_default_config(channel);
  channel_config_set_transfer_data_size(&dmaConfig, DMA_SIZE_8);
  channel_config_set_read_increment(&dmaConfig, true);
  channel_config_set_write_increment(&dmaConfig, false);
  channel_config_set_dreq(&dmaConfig, spi_get_dreq(config.spi, true));

  for (int y = 0; y < Framebuffer::Height; ++y)
  {
    Pack(std::span{target.pixels}.subspan(y * Framebuffer::Width,
                                          Framebuffer::Width),
         line);
    dma_channel_configure(channel, &dmaConfig, &spi_get_hw(config.spi)->dr,
                          line.data(), line.size(), true);
    dma_channel_wait_for_finish_blocking(channel);
  }
  EndFrame();
}

void Display::PresentPacked(std::span<const uint8_t> pixels, bool dma)
{
  if (pixels.size() != Framebuffer::Width * Framebuffer::Height * 2)
  {
    return;
  }
  BeginFrame();
  if (dma)
  {
    auto dmaConfig = dma_channel_get_default_config(channel);
    channel_config_set_transfer_data_size(&dmaConfig, DMA_SIZE_8);
    channel_config_set_read_increment(&dmaConfig, true);
    channel_config_set_write_increment(&dmaConfig, false);
    channel_config_set_dreq(&dmaConfig, spi_get_dreq(config.spi, true));
    dma_channel_configure(channel, &dmaConfig, &spi_get_hw(config.spi)->dr,
                          pixels.data(), pixels.size(), true);
    dma_channel_wait_for_finish_blocking(channel);
  }
  else
  {
    spi_write_blocking(config.spi, pixels.data(), pixels.size());
  }
  EndFrame();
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
