#include <usoralis/Renderer.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <vector>

#include "BmpWriter.hpp"

namespace app_demo
{
using namespace usoralis;

constexpr int Width = 384;
constexpr int Height = 256;
constexpr Color Background{18, 25, 38};
using Image = std::array<Color, Width * Height>;

struct Empty
{
};
struct PositionIn
{
  Vec4 position;
};
struct PositionOut
{
  Vec4 clipPosition;
};
struct Tone
{
  Color color;
};

/// @brief クリップ座標をそのまま返す。
PositionOut Position(const PositionIn& in, const Empty&)
{
  return {in.position};
}

/// @brief Uniformの色を補間せず出力する。
Color Solid(const Empty&, const Tone& tone)
{
  return tone.color;
}

/// @brief PSも補間器も使わず、被覆する半開区間だけを塗る（深度なし）。
void SolidRaster(const ScreenTriangle<Empty>& tri,
                 const RasterContext<Color, Tone>& ctx)
{
  tri.ForEachSpan(
      ctx.bounds,
      [&](int y, int left, int right)
      {
        auto row = ctx.target.pixels.subspan(static_cast<size_t>(y) *
                                             ctx.target.stride);
        std::ranges::fill(row.subspan(left, right - left), ctx.uniform.color);
      });
}

/// @brief 画像と描画の作業領域をアプリで持つ。
struct Canvas
{
  Image pixels;
  RenderStorage<8192, 16> workspace;
  RenderContext context = workspace.Context();

  void Clear()
  {
    pixels.fill(Background);
  }

  BufferView<Color> View()
  {
    return {pixels, Width, Height, Width};
  }

  bool Save(const char* path) const
  {
    std::vector<example::Rgb8> rgb;
    rgb.reserve(pixels.size());
    for (const Color& color : pixels)
    {
      rgb.push_back({color.r, color.g, color.b});
    }
    return example::WriteBmp24(path, rgb, Width, Height).has_value();
  }
};

/// @brief デモ用にリンクと描画結果をまとめて確認する。
bool Render(Canvas& canvas, const Mesh& mesh, BoundVertexShader vs,
            BoundPixelShader<Color> ps)
{
  Pipeline pipeline;
  MeshBinding binding;
  return PreparePipeline(pipeline, vs, ps) == DrawResult::Success &&
         BindMesh(binding, pipeline, mesh) == DrawResult::Success &&
         Draw(canvas.context, pipeline, binding, vs, ps, canvas.View()) ==
             DrawResult::Success;
}

bool Triangle(Canvas& canvas)
{
  const Vec4 Positions[] = {
      {-.78f, -.72f, 0, 1}, {.78f, -.72f, 0, 1}, {0, .8f, 0, 1}};
  const uint16_t Indices[] = {0, 1, 2};
  const Stream Streams[] = {SoA("position", Positions)};
  const Mesh Geometry{Streams, Indices, std::size(Positions)};
  const Empty Uniform{};
  const Tone Orange{{253, 155, 69}};
  const auto Vs = MakeVertexShader<Position>()(Uniform);
  if (!Render(canvas, Geometry, Vs, MakePixelShader<Solid>()(Orange)) ||
      !canvas.Save("triangle.bmp"))
  {
    return false;
  }
  canvas.Clear();
  return Render(canvas, Geometry, Vs,
                MakeTriangleRasterizer<SolidRaster>()(Orange)) &&
         canvas.Save("triangle_raster.bmp");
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
TexturedOut TextureVertex(const TexturedVertex& in, const Empty&)
{
  return {in.position, in.uv};
}

/// @brief 小さいアプリ内テクスチャから最近傍で読み出す。
struct Texture
{
  static constexpr int Size = 16;
  std::array<Color, Size * Size> texels;

  Color Sample(Vec2 uv) const
  {
    const int X = std::clamp(static_cast<int>(uv.x * Size), 0, Size - 1);
    const int Y = std::clamp(static_cast<int>(uv.y * Size), 0, Size - 1);
    return texels[Y * Size + X];
  }
};

template <class In>
Color TexturePixel(const In& in, const Texture& texture)
{
  return texture.Sample(in.uv);
}

bool CompareTexture(Canvas& canvas)
{
  // 画面の頂点位置は同じで、上頂点だけクリップ座標のwが4。
  const Vec4 Positions[] = {
      {-.82f, -.72f, 0, 1}, {.82f, -.72f, 0, 1}, {0, 3.44f, 0, 4}};
  const Vec2 Uvs[] = {{0, 0}, {1, 0}, {.5f, 1}};
  const uint16_t Indices[] = {0, 1, 2};
  const Stream Streams[] = {SoA("position", Positions), SoA("uv", Uvs)};
  const Mesh Geometry{Streams, Indices, 3};
  const Empty Uniform{};
  const auto Vs = MakeVertexShader<TextureVertex>()(Uniform);
  Texture texture;
  for (int y = 0; y < Texture::Size; ++y)
  {
    for (int x = 0; x < Texture::Size; ++x)
    {
      texture.texels[y * Texture::Size + x] =
          ((x ^ y) & 1) ? Color{39, 85, 107} : Color{153, 253, 220};
    }
  }
  if (!Render(canvas, Geometry, Vs,
              MakePixelShader<TexturePixel<PerspectiveIn>>()(texture)) ||
      !canvas.Save("texture_perspective.bmp"))
  {
    return false;
  }
  canvas.Clear();
  return Render(canvas, Geometry, Vs,
                MakePixelShader<TexturePixel<LinearIn>>()(texture)) &&
         canvas.Save("texture_linear.bmp");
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
PositionOut DecodeVertex(const PackedIn& in, const Empty&)
{
  constexpr float Scale = 1.0f / 1024;
  return {{in.position.x * Scale, in.position.y * Scale, 0, 1}};
}

PositionOut FloatVertex(const FloatIn& in, const Empty&)
{
  return {{in.position, 0, 1}};
}

bool ComparePacked(Canvas& canvas)
{
  const Packed2 Points[] = {{-768, -640}, {768, -640}, {590, 640}, {-590, 640}};
  const Vec2 FloatPoints[] = {{-.75f, -.625f},
                              {.75f, -.625f},
                              {590.0f / 1024, .625f},
                              {-590.0f / 1024, .625f}};
  const uint16_t Indices[] = {0, 1, 2, 0, 2, 3};
  const Stream Streams[] = {SoA("position", Points)};
  const Stream FloatStreams[] = {SoA("position", FloatPoints)};
  const Mesh PackedMesh{Streams, Indices, 4};
  const Mesh FloatMesh{FloatStreams, Indices, 4};
  const Empty Uniform{};
  const Tone Blue{{100, 183, 246}};
  const auto Ps = MakePixelShader<Solid>()(Blue);
  const auto PackedVs = MakeVertexShader<DecodeVertex>()(Uniform);
  const auto FloatVs = MakeVertexShader<FloatVertex>()(Uniform);
  if (!Render(canvas, PackedMesh, PackedVs, Ps) || !canvas.Save("packed.bmp"))
  {
    return false;
  }

  const Image Reference = canvas.pixels;
  canvas.Clear();
  if (!Render(canvas, FloatMesh, FloatVs, Ps) || !canvas.Save("float.bmp"))
  {
    return false;
  }

  const auto Same = [](Color a, Color b)
  {
    return a.r == b.r && a.g == b.g && a.b == b.b;
  };
  const bool Equal = std::ranges::equal(Reference, canvas.pixels, Same);
  std::printf("XY: %zu → %zu bytes/vertex; identical pixels: %s\n",
              sizeof(Vec2), sizeof(Packed2), Equal ? "yes" : "no");
  return Equal;
}

struct ArmInput
{
  Vec2 bindPosition;
  uint8_t bone;
};
struct ArmOutput
{
  Vec4 clipPosition;
  uint8_t bone;
};
struct ArmPixelInput
{
  USORALIS_INTERPOLATION(Flat) uint8_t bone;
};
struct BoneTransform
{
  Vec2 origin;  ///< 親ボーンに接続するワールド座標。
  Vec2 along;   ///< 回転後のX軸。
};
struct Skeleton
{
  std::array<BoneTransform, 3> bones;
};

/// @brief バインド姿勢の頂点を指定ボーンで剛体変形する。
ArmOutput SkinVertex(const ArmInput& in, const Skeleton& skeleton)
{
  const auto& bone = skeleton.bones[in.bone];
  const Vec2 Across{-bone.along.y, bone.along.x};
  const Vec2 World =
      bone.origin + in.bindPosition.x * bone.along + in.bindPosition.y * Across;
  constexpr float AspectCorrection = static_cast<float>(Height) / Width;
  return {{World.x * AspectCorrection, World.y, 0, 1}, in.bone};
}

Color BonePixel(const ArmPixelInput& in, const Empty&)
{
  constexpr Color Colors[] = {{85, 212, 220}, {255, 162, 76}, {241, 93, 139}};
  return Colors[in.bone];
}

bool AnimateArm(Canvas& canvas)
{
  constexpr float Upper = .66f, Lower = .59f, Hand = .30f;
  const Vec2 Points[] = {
      {-.07f, -.12f},         {Upper + .08f, -.10f}, {Upper + .08f, .10f},
      {-.07f, .12f},          {-.08f, -.10f},        {Lower + .065f, -.078f},
      {Lower + .065f, .078f}, {-.08f, .10f},         {-.05f, -.078f},
      {Hand, -.125f},         {Hand, .065f},         {-.05f, .078f},
  };
  const uint8_t Bones[] = {0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2};
  const uint16_t Indices[] = {0, 1, 2, 0, 2, 3,  4, 5,  6,
                              4, 6, 7, 8, 9, 10, 8, 10, 11};
  const Stream Streams[] = {SoA("bindPosition", Points), SoA("bone", Bones)};
  const Mesh Geometry{Streams, Indices, 12};
  constexpr auto Vs = MakeVertexShader<SkinVertex>();
  const Empty Uniform{};
  const auto Ps = MakePixelShader<BonePixel>()(Uniform);

  Skeleton pose{};
  Pipeline pipeline;
  MeshBinding binding;
  if (PreparePipeline(pipeline, Vs(pose), Ps) != DrawResult::Success ||
      BindMesh(binding, pipeline, Geometry) != DrawResult::Success)
  {
    return false;
  }

  constexpr int Frames = 12;
  for (int frame = 0; frame < Frames; ++frame)
  {
    const float Time = static_cast<float>(frame) / (Frames - 1);
    const float UpperAngle = -.15f + .7f * Time;
    const float LowerAngle = UpperAngle + 1.52f * Time;
    const float HandAngle = LowerAngle + .63f * Time;
    const auto Direction = [](float angle)
    {
      return Vec2{std::cos(angle), std::sin(angle)};
    };

    // 肩→肘→手首の順に、親の終点を子の原点として使う。
    auto& [upper, lower, hand] = pose.bones;
    upper = {{-.66f, -.55f}, Direction(UpperAngle)};
    lower = {upper.origin + Upper * upper.along, Direction(LowerAngle)};
    hand = {lower.origin + Lower * lower.along, Direction(HandAngle)};

    canvas.Clear();
    char path[32];
    std::snprintf(path, sizeof(path), "arm_%02d.bmp", frame);
    if (Draw(canvas.context, pipeline, binding, Vs(pose), Ps, canvas.View()) !=
            DrawResult::Success ||
        !canvas.Save(path))
    {
      return false;
    }
  }
  return true;
}
}  // namespace app_demo

/// @brief アプリ側の描画サンプルをコマンドで選ぶ。
int main(int argc, char** argv)
{
  using namespace app_demo;
  static Canvas canvas;
  canvas.Clear();
  const std::string_view Mode = argc == 2 ? argv[1] : "";
  bool ok = false;
  if (Mode == "triangle")
  {
    ok = Triangle(canvas);
  }
  else if (Mode == "texture")
  {
    ok = CompareTexture(canvas);
  }
  else if (Mode == "packed")
  {
    ok = ComparePacked(canvas);
  }
  else if (Mode == "arm")
  {
    ok = AnimateArm(canvas);
  }
  else
  {
    std::fputs("Usage: app_vertex_demo triangle|texture|packed|arm\n", stderr);
    return EXIT_FAILURE;
  }
  if (!ok)
  {
    std::fputs("描画またはBMP保存に失敗しました\n", stderr);
  }
  return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
