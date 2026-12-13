#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <fstream>
#include <limits>
#include <string_view>
#include <vector>

namespace usoralis::example
{

/// @brief BMP出力用のRGB888色。
struct Rgb8
{
  std::uint8_t red;
  std::uint8_t green;
  std::uint8_t blue;
};

/// @brief BMP書き出し時のエラー種別。
enum class BmpError : std::uint8_t
{
  InvalidArgument,
  DimensionOverflow,
  PixelCountMismatch,
  FileTooLarge,
  FileOpenFailed,
  WriteFailed,
};

/// @brief BMPエラーに対応するメッセージを返す。
constexpr std::string_view BmpErrorMessage(BmpError error)
{
  switch (error)
  {
    case BmpError::InvalidArgument:
      return "引数が不正です";
    case BmpError::DimensionOverflow:
      return "画像サイズがBMPの上限を超えています";
    case BmpError::PixelCountMismatch:
      return "ピクセル数と画像サイズが一致しません";
    case BmpError::FileTooLarge:
      return "BMPファイルサイズが上限を超えています";
    case BmpError::FileOpenFailed:
      return "出力ファイルを開けませんでした";
    case BmpError::WriteFailed:
      return "BMPデータの書き込みに失敗しました";
  }
  return "不明なエラーです";
}

namespace detail
{

/// @brief 16bit整数をリトルエンディアンで書き出す。
inline bool WriteU16(std::ofstream& output, std::uint16_t value)
{
  const std::array<unsigned char, 2> Bytes{
      static_cast<unsigned char>(value & 0xffU),
      static_cast<unsigned char>((value >> 8U) & 0xffU),
  };
  output.write(reinterpret_cast<const char*>(Bytes.data()),
               static_cast<std::streamsize>(Bytes.size()));
  return static_cast<bool>(output);
}

/// @brief 32bit整数をリトルエンディアンで書き出す。
inline bool WriteU32(std::ofstream& output, std::uint32_t value)
{
  const std::array<unsigned char, 4> Bytes{
      static_cast<unsigned char>(value & 0xffU),
      static_cast<unsigned char>((value >> 8U) & 0xffU),
      static_cast<unsigned char>((value >> 16U) & 0xffU),
      static_cast<unsigned char>((value >> 24U) & 0xffU),
  };
  output.write(reinterpret_cast<const char*>(Bytes.data()),
               static_cast<std::streamsize>(Bytes.size()));
  return static_cast<bool>(output);
}

}  // namespace detail

/// @brief 24bit BMPファイルを書き出す。
inline std::expected<void, BmpError> WriteBmp24(const char* path,
                                                const std::vector<Rgb8>& pixels,
                                                std::uint32_t width,
                                                std::uint32_t height)
{
  constexpr std::uint32_t FileHeaderSize = 14U;
  constexpr std::uint32_t DibHeaderSize = 40U;
  constexpr std::uint32_t PixelOffset = FileHeaderSize + DibHeaderSize;

  if (path == nullptr || width == 0U || height == 0U)
  {
    return std::unexpected(BmpError::InvalidArgument);
  }
  if (width > static_cast<std::uint32_t>(
                  std::numeric_limits<std::int32_t>::max()) ||
      height > static_cast<std::uint32_t>(
                   std::numeric_limits<std::int32_t>::max()))
  {
    return std::unexpected(BmpError::DimensionOverflow);
  }

  const auto ExpectedPixels =
      static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height);
  if (ExpectedPixels != pixels.size())
  {
    return std::unexpected(BmpError::PixelCountMismatch);
  }

  const std::uint64_t RowBytes = static_cast<std::uint64_t>(width) * 3U;
  const std::uint64_t RowStride = (RowBytes + 3U) & ~std::uint64_t{3U};
  const std::uint64_t PixelBytes = RowStride * height;
  const std::uint64_t FileSize = PixelOffset + PixelBytes;
  if (FileSize > std::numeric_limits<std::uint32_t>::max())
  {
    return std::unexpected(BmpError::FileTooLarge);
  }

  std::ofstream output(path, std::ios::binary);
  if (!output)
  {
    return std::unexpected(BmpError::FileOpenFailed);
  }

  output.put('B');
  output.put('M');
  if (!detail::WriteU32(output, static_cast<std::uint32_t>(FileSize)) ||
      !detail::WriteU16(output, 0U) || !detail::WriteU16(output, 0U) ||
      !detail::WriteU32(output, PixelOffset) ||
      !detail::WriteU32(output, DibHeaderSize) ||
      !detail::WriteU32(output, width) || !detail::WriteU32(output, height) ||
      !detail::WriteU16(output, 1U) || !detail::WriteU16(output, 24U) ||
      !detail::WriteU32(output, 0U) ||
      !detail::WriteU32(output, static_cast<std::uint32_t>(PixelBytes)) ||
      !detail::WriteU32(output, 0U) || !detail::WriteU32(output, 0U) ||
      !detail::WriteU32(output, 0U) || !detail::WriteU32(output, 0U))
  {
    return std::unexpected(BmpError::WriteFailed);
  }

  for (std::uint32_t row = 0; row < height; ++row)
  {
    const std::uint32_t SourceY = height - row - 1U;
    for (std::uint32_t x = 0; x < width; ++x)
    {
      const std::size_t PixelIndex =
          static_cast<std::size_t>(SourceY) * width + x;
      const auto& pixel = pixels[PixelIndex];
      const std::array<unsigned char, 3> Bytes{pixel.blue, pixel.green,
                                               pixel.red};
      output.write(reinterpret_cast<const char*>(Bytes.data()),
                   static_cast<std::streamsize>(Bytes.size()));
    }
    for (std::uint64_t padding = RowBytes; padding < RowStride; ++padding)
    {
      output.put('\0');
    }
  }

  if (!output)
  {
    return std::unexpected(BmpError::WriteFailed);
  }

  return {};
}

}  // namespace usoralis::example
