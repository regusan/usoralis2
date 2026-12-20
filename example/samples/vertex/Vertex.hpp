#pragma once

#include <usoralis/Renderer.hpp>
#include <usoralis/TextureVq.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <type_traits>

namespace samples::vertex
{
using namespace usoralis;

struct Empty
{
};
struct PositionOut
{
  Vec4 clipPosition;
};
struct Tone
{
  Color color;
};

/// @brief Uniformの色を補間せず出力する。
template <class Pixel>
Pixel Solid(const Empty&, const Tone& tone)
{
  return Pixel{tone.color};
}

struct TexturedVertex
{
  Vec4 position;
  Vec2 uv;
};

struct TexturedOut
{
  Vec4 clipPosition;
  Vec2 uv;
};

struct PerspectiveIn
{
  USORALIS_INTERPOLATION(Perspective) Vec2 uv;
};

struct LinearIn
{
  USORALIS_INTERPOLATION(NoPerspective) Vec2 uv;
};

/// @brief クリップ座標とテクスチャ座標をそのまま渡す。
inline TexturedOut TextureVertex(const TexturedVertex& in, const Empty&)
{
  return {in.position, in.uv};
}

inline constexpr int LandingPadSize = 64;
using Texture = VqMipTextureView<Rgb565>;

/// @brief ホスト向けにRGB565の見た目をRGB888へ広げる。
constexpr Color ColorOf(Rgb565 pixel)
{
  const unsigned R = pixel.value >> 11;
  const unsigned G = (pixel.value >> 5) & 63u;
  const unsigned B = pixel.value & 31u;
  return {static_cast<uint8_t>((R << 3) | (R >> 2)),
          static_cast<uint8_t>((G << 2) | (G >> 4)),
          static_cast<uint8_t>((B << 3) | (B >> 2))};
}

/// @brief 選択済みミップから、圧縮されたままのブロックIDと実色辞書を読む。
template <class Pixel, class In>
Pixel TexturePixel(const In& in, const Texture::LevelView& texture)
{
  const int Width = static_cast<int>(texture.width);
  const int Height = static_cast<int>(texture.height);
  const int X = std::clamp(static_cast<int>(in.uv.x * Width), 0, Width - 1);
  const int Y = std::clamp(static_cast<int>(in.uv.y * Height), 0, Height - 1);
  const Rgb565 Texel = texture.texture.Fetch(X, Y);
  if constexpr (std::is_same_v<Pixel, Rgb565>)
  {
    return Texel;
  }
  else
  {
    return Pixel{ColorOf(Texel)};
  }
}

struct Packed2
{
  int16_t x, y;
};
static_assert(sizeof(Packed2) == 4);

struct PackedIn
{
  Packed2 position;
};

struct FloatIn
{
  Vec2 position;
};

/// @brief 符号付き固定小数点の頂点をVSで伸長する。
inline PositionOut DecodeVertex(const PackedIn& in, const Empty&)
{
  constexpr float Scale = 1.0f / 1024;
  return {{in.position.x * Scale, in.position.y * Scale, 0, 1}};
}

inline PositionOut FloatVertex(const FloatIn& in, const Empty&)
{
  return {{in.position, 0, 1}};
}

struct ArmInput
{
  Vec2 bindPosition;
  uint8_t bone;
  uint8_t material;
};
struct ArmOutput
{
  Vec4 clipPosition;
  uint8_t material;
};
struct ArmPixelInput
{
  USORALIS_INTERPOLATION(Flat) uint8_t material;
};
struct BoneTransform
{
  Vec2 origin;  ///< 親ボーンに接続するワールド座標。
  Vec2 along;   ///< 回転後のX軸。
};
struct Skeleton
{
  std::array<BoneTransform, 4> bones;
  float aspectCorrection;
};

/// @brief バインド姿勢の頂点を指定ボーンで剛体変形する。
inline ArmOutput SkinVertex(const ArmInput& in, const Skeleton& skeleton)
{
  const auto& bone = skeleton.bones[in.bone];
  const Vec2 Across{-bone.along.y, bone.along.x};
  const Vec2 World =
      bone.origin + in.bindPosition.x * bone.along + in.bindPosition.y * Across;
  return {{World.x * skeleton.aspectCorrection, World.y, 0, 1}, in.material};
}

template <class Pixel>
Pixel BonePixel(const ArmPixelInput& in, const Empty&)
{
  constexpr Color Colors[] = {{35, 48, 60},    {73, 98, 110},  {135, 165, 172},
                              {182, 71, 26},   {244, 137, 48}, {255, 203, 110},
                              {218, 233, 220}, {73, 214, 195}};
  return Pixel{Colors[in.material]};
}

/// @brief .cppにあるサンプルアセットを参照する。
Mesh TextureGeometry(bool screenAligned);
Mesh PackedGeometry(bool packed);
Mesh ArmGeometry();
/// @brief UV方向を見分けられる着陸標識の静的なテクスチャを参照する。
const Texture& LandingPad();
/// @brief 伸ばした腕の姿勢を時間とアスペクト比から計算する。
Skeleton Pose(float time, float aspect);

/// @brief 渡されたPS・ターゲット型を保ったまま、一つのメッシュを描く。
template <class Pixel>
bool Render(RenderContext& ctx, BufferView<Pixel> target, const Mesh& mesh,
            BoundVertexShader vs, BoundPixelShader<Pixel> ps,
            const std::optional<Viewport>& viewport = std::nullopt)
{
  Pipeline pipeline;
  MeshBinding binding;
  return PreparePipeline(pipeline, vs, ps) == DrawResult::Success &&
         BindMesh(binding, pipeline, mesh) == DrawResult::Success &&
         Draw(ctx, pipeline, binding, vs, ps, target, nullptr, viewport) ==
             DrawResult::Success;
}

/// @brief 描画前にミップを束縛し、PSでは整数化と読み出しだけを行う。
template <class Pixel>
bool RenderTexture(RenderContext& ctx, BufferView<Pixel> target,
                   const Texture& texture, bool perspective, size_t lod = 0,
                   const std::optional<Viewport>& swatch = std::nullopt)
{
  const auto Level = texture.Level(lod);
  if (!Level)
  {
    return false;
  }
  const Empty Uniform{};
  const auto Vs = MakeVertexShader<TextureVertex>()(Uniform);
  const auto Geometry = TextureGeometry(swatch.has_value());
  return perspective
             ? Render(ctx, target, Geometry, Vs,
                      MakePixelShader<TexturePixel<Pixel, PerspectiveIn>>()(
                          *Level),
                      swatch)
             : Render(ctx, target, Geometry, Vs,
                      MakePixelShader<TexturePixel<Pixel, LinearIn>>()(*Level),
                      swatch);
}

/// @brief 正面から描く縮小見本。UVを1とする幅・高さからLODを一度選ぶ。
template <class Pixel>
bool RenderTextureSwatch(RenderContext& ctx, BufferView<Pixel> target,
                         const Texture& texture, Viewport rect, bool automatic)
{
  if (rect.width <= 0 || rect.height <= 0)
  {
    return false;
  }
  const auto Lod = automatic ? texture.SelectLevel({1.0f / rect.width, 0},
                                                   {0, 1.0f / rect.height})
                             : 0u;
  return RenderTexture(ctx, target, texture, false, Lod, rect);
}

/// @brief 固定小数点またはfloat頂点を使って同じ四角形を描く。
template <class Pixel>
bool RenderPacked(RenderContext& ctx, BufferView<Pixel> target, bool packed)
{
  const Empty Uniform{};
  const Tone Blue{{100, 183, 246}};
  const auto Ps = MakePixelShader<Solid<Pixel>>()(Blue);
  const auto Vs = packed ? MakeVertexShader<DecodeVertex>()(Uniform)
                         : MakeVertexShader<FloatVertex>()(Uniform);
  return Render(ctx, target, PackedGeometry(packed), Vs, Ps);
}

/// @brief メッシュを一度束縛し、時間と描画先を与えて腕を描く。
template <class Pixel = Color>
class ArmScene
{
 public:
  bool Prepare()
  {
    const Empty Uniform{};
    const Skeleton InitialPose{};
    return PreparePipeline(pipeline_,
                           MakeVertexShader<SkinVertex>()(InitialPose),
                           Ps(Uniform)) == DrawResult::Success &&
           BindMesh(binding_, pipeline_, ArmGeometry()) == DrawResult::Success;
  }
  bool RenderFrame(RenderContext& ctx, BufferView<Pixel> target,
                   float time) const
  {
    if (target.width <= 0 || target.height <= 0)
    {
      return false;
    }
    const Empty Uniform{};
    const auto Current =
        Pose(time, static_cast<float>(target.height) / target.width);
    return Draw(ctx, pipeline_, binding_,
                MakeVertexShader<SkinVertex>()(Current), Ps(Uniform),
                target) == DrawResult::Success;
  }

 private:
  static constexpr auto Ps = MakePixelShader<BonePixel<Pixel>>();
  Pipeline pipeline_;
  MeshBinding binding_;
};
}  // namespace samples::vertex
