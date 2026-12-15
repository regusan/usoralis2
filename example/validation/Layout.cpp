#include "BmpWriter.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>
#include <usoralis/Renderer.hpp>

namespace demo
{
using namespace usoralis;
constexpr int Width = 160;
constexpr int Height = 120;
constexpr int ShadowSize = 64;
constexpr Rgb565 Background{18, 30, 47};

/// @brief 単色で描く頂点。
struct VertexInput
{
  Vec3 position;
};

/// @brief 深度比較用にワールド座標を渡す。
struct VertexOutput
{
  Vec4 clipPosition;
  Vec3 world;
};

/// @brief ビューと投影をまとめた行列。
struct VertexUniform
{
  glm::mat4 matrix;
};

/// @brief 単色のマテリアル。
struct SolidUniform
{
  Rgb565 color;
};

/// @brief 影の参照に必要なワールド座標。
struct ShadowInput
{
  Vec3 world;
};

/// @brief ワールド座標を光源の描画先へ変換する。
struct ShadowUniform
{
  glm::mat4 light;
  std::span<const uint16_t> depth;
  Color color;
};

/// @brief クリップ座標を計算し、元の位置を後段へ渡す。
VertexOutput VertexMain(const VertexInput& in, const VertexUniform& uniform)
{
  return {uniform.matrix * Vec4{in.position, 1.0f}, in.position};
}

/// @brief 属性を読まないシェーダー入力。
struct EmptyInput
{
};

/// @brief デプス付き単色パスの出力色を返す。
Rgb565 SolidFragment(const EmptyInput&, const SolidUniform& uniform)
{
  return uniform.color;
}

/// @brief D16を最近傍で参照して、他の面に遮られた画素を暗くする。
Rgb565 ShadowFragment(const ShadowInput& in, const ShadowUniform& uniform)
{
  const Vec4 Clip = uniform.light * Vec4{in.world, 1.0f};
  const Vec3 Ndc = Vec3{Clip} / Clip.w;
  const int X = static_cast<int>((Ndc.x + 1.0f) * 0.5f * ShadowSize);
  const int Y = static_cast<int>((1.0f - Ndc.y) * 0.5f * ShadowSize);
  bool shadow = false;
  if (X >= 0 && X < ShadowSize && Y >= 0 && Y < ShadowSize && Ndc.z >= -1.0f &&
      Ndc.z <= 1.0f)
  {
    const float Stored = static_cast<float>(
        uniform.depth[static_cast<size_t>(Y * ShadowSize + X)]);
    // D16の量子化より大きめのバイアスでサンプル自身の影を抑える。
    shadow = (Ndc.z + 1.0f) * 32767.5f > Stored + 570.0f;
  }
  const Color Base = uniform.color;
  if (shadow)
  {
    return {static_cast<uint8_t>(Base.r / 3), static_cast<uint8_t>(Base.g / 3),
            static_cast<uint8_t>(Base.b / 3)};
  }
  return Rgb565{Base};
}

constexpr auto Vertex = MakeVertexShader<VertexMain>();
constexpr auto Solid = MakePixelShader<SolidFragment>();
constexpr auto Shadow = MakePixelShader<ShadowFragment>();
using FramePixels = std::array<Rgb565, Width * Height>;
using FrameDepth = std::array<uint16_t, Width * Height>;

/// @brief 共有できる矩形と立方体のインデックス。
constexpr uint16_t QuadIndices[] = {0, 1, 2, 0, 2, 3};
constexpr uint16_t BoxIndices[] = {0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7,
                                   0, 1, 5, 0, 5, 4, 1, 2, 6, 1, 6, 5,
                                   2, 3, 7, 2, 7, 6, 3, 0, 4, 3, 4, 7};

/// @brief 失敗内容を示して終了する。
void Require(DrawResult result)
{
  if (result != DrawResult::Success)
  {
    std::cerr << "描画エラー: " << static_cast<int>(result) << '\n';
    std::exit(EXIT_FAILURE);
  }
}

/// @brief 色をまとめて書く。BMPはホスト側だけで生成する。
void Save(const char* name, const FramePixels& pixels)
{
  std::vector<usoralis::example::Rgb8> out;
  out.reserve(pixels.size());
  for (const Rgb565 Pixel : pixels)
  {
    out.push_back(
        {static_cast<uint8_t>(((Pixel.value >> 11) & 31u) * 255u / 31u),
         static_cast<uint8_t>(((Pixel.value >> 5) & 63u) * 255u / 63u),
         static_cast<uint8_t>((Pixel.value & 31u) * 255u / 31u)});
  }
  const auto Result = usoralis::example::WriteBmp24(name, out, Width, Height);
  if (!Result)
  {
    std::cerr << usoralis::example::BmpErrorMessage(Result.error()) << '\n';
    std::exit(EXIT_FAILURE);
  }
  std::cout << name << '\n';
}

/// @brief 色と深度の範囲を一つの描画に束縛する。
template <class Ps, size_t Count, size_t IndexCount>
void DrawMesh(RenderContext& context, const Pipeline& pipeline,
              const Vec3 (&positions)[Count],
              const uint16_t (&indices)[IndexCount],
              const VertexUniform& uniform, Ps ps, BufferView<Rgb565> color,
              const DepthBufferView* depth = nullptr,
              const std::optional<Viewport>& viewport = std::nullopt)
{
  Stream attributes[] = {SoA("position", positions)};
  const Mesh Source{attributes, indices, Count};
  MeshBinding binding;
  Require(BindMesh(binding, pipeline, Source));
  Require(Draw(context, pipeline, binding, Vertex(uniform), ps, color, depth,
               viewport));
}

/// @brief 画面内の矩形へ平面図を直接描く。
bool Minimap(RenderContext& context)
{
  static FramePixels pixels;
  constexpr int ViewX = 106, ViewY = 7, ViewWidth = 47, ViewHeight = 40;
  constexpr int Offset = ViewY * Width + ViewX;
  constexpr VertexUniform Identity{glm::mat4{1.0f}};
  constexpr Vec3 Quad[] = {{-1, -1, 0}, {1, -1, 0}, {1, 1, 0}, {-1, 1, 0}};
  constexpr Vec3 Route[] = {{-0.90f, -0.4f, 0},
                            {-0.4f, -0.72f, 0},
                            {0.13f, 0.62f, 0},
                            {0.35f, 0.32f, 0}};
  constexpr Vec3 Player[] = {
      {0.03f, -0.13f, 0}, {0.47f, 0.10f, 0}, {0.38f, -0.34f, 0}};
  constexpr uint16_t Triangle[] = {0, 1, 2};
  constexpr SolidUniform Floor{{48, 66, 88}}, Panel{{23, 99, 91}},
      Path{{113, 226, 171}}, Marker{{251, 185, 77}};
  pixels.fill(Background);
  Pipeline pipeline;
  Require(PreparePipeline(pipeline, Vertex(Identity), Solid(Floor)));
  const BufferView Full{pixels, Width, Height, Width};
  const BufferView Sub{std::span{pixels}.subspan(Offset), ViewWidth, ViewHeight,
                       Width};
  DrawMesh(context, pipeline, Quad, QuadIndices, Identity, Solid(Floor), Full,
           nullptr, Viewport{7, 7, 90, 106});
  constexpr SolidUniform MainPath{{62, 144, 146}}, MainMarker{{218, 152, 80}};
  // 同じ経路・目印を、左の広い表示と右上のミニマップで描く。
  DrawMesh(context, pipeline, Route, QuadIndices, Identity, Solid(MainPath),
           Full, nullptr, Viewport{7, 7, 90, 106});
  DrawMesh(context, pipeline, Player, Triangle, Identity, Solid(MainMarker),
           Full, nullptr, Viewport{7, 7, 90, 106});
  DrawMesh(context, pipeline, Quad, QuadIndices, Identity, Solid(Panel), Sub);
  DrawMesh(context, pipeline, Route, QuadIndices, Identity, Solid(Path), Sub,
           nullptr, Viewport{2, 2, 43, 36});
  DrawMesh(context, pipeline, Player, Triangle, Identity, Solid(Marker), Sub);
  const bool Valid =
      pixels[Offset].value == Panel.color.value &&
      pixels[Offset - 1].value == Background.value &&
      pixels[Offset + ViewWidth].value == Background.value &&
      pixels[Offset + Width * ViewHeight].value == Background.value &&
      std::count_if(pixels.begin(), pixels.end(),
                    [](Rgb565 p)
                    {
                      return p.value == Marker.color.value;
                    }) > 0;
  Save("minimap.bmp", pixels);
  return Valid;
}

/// @brief 箱を組み合わせて段差と柱を描く。
template <class Ps>
void DrawBox(RenderContext& context, const Pipeline& pipeline, Vec3 lo, Vec3 hi,
             const VertexUniform& uniform, Ps ps, BufferView<Rgb565> color,
             const DepthBufferView* depth)
{
  const Vec3 Points[] = {{lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z},
                         {hi.x, lo.y, hi.z}, {lo.x, lo.y, hi.z},
                         {lo.x, hi.y, lo.z}, {hi.x, hi.y, lo.z},
                         {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}};
  DrawMesh(context, pipeline, Points, BoxIndices, uniform, ps, color, depth);
}

/// @brief 光源からの深度を別パスのシェーダー入力に使う。
bool CastShadow(RenderContext& context)
{
  static FramePixels pixels;
  static FrameDepth depth;
  static std::array<Rgb565, ShadowSize * ShadowSize> dummyColor;
  static std::array<uint16_t, ShadowSize * ShadowSize> shadowDepth;
  const DepthBufferView LightDepth{shadowDepth, ShadowSize, ShadowSize,
                                   ShadowSize};
  const DepthBufferView EyeDepth{depth, Width, Height, Width};
  const BufferView Dummy{dummyColor, ShadowSize, ShadowSize, ShadowSize};
  const BufferView Target{pixels, Width, Height, Width};
  shadowDepth.fill(0xffffu);
  depth.fill(0xffffu);
  pixels.fill(Background);
  const VertexUniform Light{
      glm::orthoRH_NO(-4.0f, 4.0f, -4.0f, 4.0f, 0.1f, 20.0f) *
      glm::lookAtRH(Vec3{-5, 8, 4}, Vec3{0, 0, 0}, Vec3{0, 1, 0})};
  const VertexUniform Eye{
      glm::orthoRH_NO(-4.5f, 4.5f, -3.4f, 3.4f, 0.1f, 30.0f) *
      glm::lookAtRH(Vec3{6, 5, 7}, Vec3{0, 0.4f, 0}, Vec3{0, 1, 0})};
  constexpr SolidUniform Zero{{0, 0, 0}};
  const ShadowUniform Bed{Light.matrix, shadowDepth, {159, 185, 170}};
  const ShadowUniform LowerStep{Light.matrix, shadowDepth, {178, 130, 80}};
  const ShadowUniform Step{Light.matrix, shadowDepth, {237, 178, 105}};
  const ShadowUniform Pillar{Light.matrix, shadowDepth, {217, 227, 245}};
  Pipeline lightPipeline, eyePipeline;
  Require(PreparePipeline(lightPipeline, Vertex(Light), Solid(Zero)));
  Require(PreparePipeline(eyePipeline, Vertex(Eye), Shadow(Bed)));
  // 現APIではカラー無しのDrawがないため、光源パスの色はダミー。
  DrawBox(context, lightPipeline, {-3, -0.22f, -2.5f}, {3, 0, 2.5f}, Light,
          Solid(Zero), Dummy, &LightDepth);
  DrawBox(context, lightPipeline, {-0.9f, 0, -1.8f}, {2.55f, 0.18f, 1.55f},
          Light, Solid(Zero), Dummy, &LightDepth);
  DrawBox(context, lightPipeline, {-0.4f, 0.18f, -1.6f}, {2.2f, 0.38f, 1.2f},
          Light, Solid(Zero), Dummy, &LightDepth);
  DrawBox(context, lightPipeline, {0.05f, 0.38f, -0.75f}, {0.72f, 1.9f, -0.07f},
          Light, Solid(Zero), Dummy, &LightDepth);
  DrawBox(context, eyePipeline, {-3, -0.22f, -2.5f}, {3, 0, 2.5f}, Eye,
          Shadow(Bed), Target, &EyeDepth);
  DrawBox(context, eyePipeline, {-0.9f, 0, -1.8f}, {2.55f, 0.18f, 1.55f}, Eye,
          Shadow(LowerStep), Target, &EyeDepth);
  DrawBox(context, eyePipeline, {-0.4f, 0.18f, -1.6f}, {2.2f, 0.38f, 1.2f}, Eye,
          Shadow(Step), Target, &EyeDepth);
  DrawBox(context, eyePipeline, {0.05f, 0.38f, -0.75f}, {0.72f, 1.9f, -0.07f},
          Eye, Shadow(Pillar), Target, &EyeDepth);
  constexpr Rgb565 ShadowedStep{79, 59, 35}, LitStep{237, 178, 105};
  const auto Shadows = std::count_if(pixels.begin(), pixels.end(),
                                     [](Rgb565 p)
                                     {
                                       return p.value == ShadowedStep.value;
                                     });
  const auto Lit = std::count_if(pixels.begin(), pixels.end(),
                                 [](Rgb565 p)
                                 {
                                   return p.value == LitStep.value;
                                 });
  std::cout << "段差の影画素: " << Shadows << " / 照明画素: " << Lit << '\n';
  Save("shadow.bmp", pixels);
  return Shadows > 5 && Lit > 5;
}

/// @brief ピクセル中心がアーチ内にあるか判定する。
bool Arch(int x, int y, int radius)
{
  constexpr int CenterX = 80, Spring = 53, Floor = 102;
  const int Dx = x - CenterX, Dy = y - Spring;
  return std::abs(Dx) <= radius && y <= Floor + radius - 26 &&
         (y >= Spring || Dx * Dx + Dy * Dy <= radius * radius);
}

/// @brief 描画済みの深度を見て、前景を残しながらアーチ内だけ別の絵に置く。
bool Portal(RenderContext& context)
{
  static FramePixels pixels, remotePixels;
  static FrameDepth depth;
  pixels.fill({54, 42, 52});
  remotePixels.fill({49, 113, 139});
  depth.fill(0xffffu);
  const BufferView Target{pixels, Width, Height, Width};
  const BufferView Remote{remotePixels, Width, Height, Width};
  const DepthBufferView SceneDepth{depth, Width, Height, Width};
  constexpr VertexUniform Identity{glm::mat4{1.0f}};
  constexpr Vec3 Ground[] = {
      {-1, -1, 0.6f}, {1, -1, 0.6f}, {1, -0.22f, 0.6f}, {-1, -0.22f, 0.6f}};
  constexpr Vec3 Foreground[] = {{-0.62f, -0.91f, -0.55f},
                                 {0.05f, -0.91f, -0.55f},
                                 {-0.25f, 0.04f, -0.55f}};
  constexpr Vec3 Peak[] = {
      {-1, -0.71f, 0}, {0.95f, -0.71f, 0}, {0.15f, 0.48f, 0}};
  constexpr uint16_t Triangle[] = {0, 1, 2};
  constexpr SolidUniform Floor{{88, 66, 64}}, Fore{{239, 177, 100}},
      Mountain{{20, 70, 93}};
  Pipeline pipeline;
  Require(PreparePipeline(pipeline, Vertex(Identity), Solid(Floor)));
  DrawMesh(context, pipeline, Ground, QuadIndices, Identity, Solid(Floor),
           Target, &SceneDepth);
  DrawMesh(context, pipeline, Foreground, Triangle, Identity, Solid(Fore),
           Target, &SceneDepth);
  DrawMesh(context, pipeline, Peak, Triangle, Identity, Solid(Mountain),
           Remote);
  constexpr uint16_t PortalDepth = 0x8000u;
  int changed = 0, rejected = 0;
  for (int y = 0; y < Height; ++y)
  {
    for (int x = 0; x < Width; ++x)
    {
      if (!Arch(x, y, 30))
      {
        continue;
      }
      const auto Index = static_cast<size_t>(y * Width + x);
      if (depth[Index] <= PortalDepth)
      {
        ++rejected;
        continue;
      }
      pixels[Index] =
          Arch(x, y, 26) ? remotePixels[Index] : Rgb565{208, 145, 89};
      ++changed;
    }
  }
  std::cout << "合成: " << changed << "画素 / 前景の遮蔽: " << rejected
            << "画素\n";
  Save("portal_arch.bmp", pixels);
  return changed > 100 && rejected > 30;
}

}  // namespace demo

/// @brief 引数で独立したデモを切り替える。
int main(int argc, char** argv)
{
  if (argc != 2)
  {
    std::cerr << "Usage: layout_demos minimap|shadow|portal\n";
    return EXIT_FAILURE;
  }
  static usoralis::RenderStorage<8192, 16> storage;
  auto context = storage.Context();
  const std::string_view Mode{argv[1]};
  if (Mode == "minimap")
  {
    return demo::Minimap(context) ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  if (Mode == "shadow")
  {
    return demo::CastShadow(context) ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  if (Mode == "portal")
  {
    return demo::Portal(context) ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  std::cerr << "Unknown demo: " << Mode << '\n';
  return EXIT_FAILURE;
}
