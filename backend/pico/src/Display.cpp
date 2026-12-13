#include <usoralis/pico/Display.hpp>

#include <hardware/dma.h>
#include <pico/stdlib.h>

namespace usoralis::pico
{

Display::Display(DisplayConfig config)
    : config(config), channel(dma_claim_unused_channel(true))
{
  spi_init(config.spi, config.baudRate);
  gpio_set_function(config.sck, GPIO_FUNC_SPI);
  gpio_set_function(config.mosi, GPIO_FUNC_SPI);
  for (auto pin : {config.cs, config.dc, config.reset, config.backlight})
  {
    gpio_init(pin);
    gpio_put(pin, pin == config.cs);
    gpio_set_dir(pin, GPIO_OUT);
  }
  sleep_ms(20);
  gpio_put(config.reset, true);
  sleep_ms(120);
  Command(0x01);
  sleep_ms(150);
  Command(0x11);
  sleep_ms(120);
  const uint8_t Format[] = {0x55};
  Command(0x3a, Format);
  Command(0x36, std::span<const uint8_t>(&config.madctl, 1));
  Command(0x21);
  Command(0x13);
  Command(0x29);
  gpio_put(config.backlight, true);
}

Display::~Display()
{
  dma_channel_unclaim(channel);
}

void Display::Command(uint8_t command, std::span<const uint8_t> data)
{
  gpio_put(config.cs, false);
  gpio_put(config.dc, false);
  spi_write_blocking(config.spi, &command, 1);
  if (!data.empty())
  {
    gpio_put(config.dc, true);
    spi_write_blocking(config.spi, data.data(), data.size());
  }
  gpio_put(config.cs, true);
}

void Display::Present(const Framebuffer& target)
{
  auto window = [](uint16_t first, uint16_t last)
  {
    return std::array<uint8_t, 4>{
        static_cast<uint8_t>(first >> 8), static_cast<uint8_t>(first),
        static_cast<uint8_t>(last >> 8), static_cast<uint8_t>(last)};
  };
  Command(0x2a, window(config.xOffset,
                       config.xOffset + Framebuffer::Width - 1));
  Command(0x2b, window(config.yOffset,
                       config.yOffset + Framebuffer::Height - 1));
  Command(0x2c);
  gpio_put(config.cs, false);
  gpio_put(config.dc, true);

  auto dmaConfig = dma_channel_get_default_config(channel);
  channel_config_set_transfer_data_size(&dmaConfig, DMA_SIZE_8);
  channel_config_set_read_increment(&dmaConfig, true);
  channel_config_set_write_increment(&dmaConfig, false);
  channel_config_set_dreq(&dmaConfig, spi_get_dreq(config.spi, true));

  for (int y = 0; y < Framebuffer::Height; ++y)
  {
    for (int x = 0; x < Framebuffer::Width; ++x)
    {
      const auto& color = target.pixels[y * Framebuffer::Width + x];
      const uint16_t Packed = ((color.r & 0xf8u) << 8) |
                              ((color.g & 0xfcu) << 3) | (color.b >> 3);
      line[x * 2] = static_cast<uint8_t>(Packed >> 8);
      line[x * 2 + 1] = static_cast<uint8_t>(Packed);
    }
    dma_channel_configure(channel, &dmaConfig, &spi_get_hw(config.spi)->dr,
                          line.data(), line.size(), true);
    dma_channel_wait_for_finish_blocking(channel);
  }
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
  gpio_put(config.cs, true);
}

}  // namespace usoralis::pico
