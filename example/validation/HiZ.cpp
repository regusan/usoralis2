#include "BmpWriter.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <usoralis/Renderer.hpp>
#include <vector>

namespace
{
using namespace usoralis;
using usoralis::example::Rgb8;

constexpr int Width = 256;
constexpr int Height = 192;
constexpr uint16_t FarDepth = 0xffff;
using ZBuffer = std::array<uint16_t, Width * Height>;
using Image = std::array<Rgb8, Width * Height>;

/// @brief 半開の画素矩形。
struct Box
{
  int x0, y0, x1, y1;
};

/// @brief Hi-Zの各階層に格納する最大深度。
struct Level
{
  int width, height;
  std::vector<uint16_t> maxDepth;
};

/// @brief オクルーダーの深度から保守的な最大値ピラミッドを作る。
std::vector<Level> BuildHiZ(const ZBuffer& z)
{
  std::vector<Level> levels{{Width, Height, {z.begin(), z.end()}}};
  while (levels.back().width > 1 || levels.back().height > 1)
  {
    const auto& prev = levels.back();
    auto width = (prev.width + 1) / 2;
    auto height = (prev.height + 1) / 2;
    Level next{width, height, std::vector<uint16_t>(width * height)};
    for (int y = 0; y < prev.height; ++y)
    {
      for (int x = 0; x < prev.width; ++x)
      {
        auto& dst = next.maxDepth[(y / 2) * width + x / 2];
        dst = std::max(dst, prev.maxDepth[y * prev.width + x]);
      }
    }
    levels.push_back(std::move(next));
  }
  return levels;
}

/// @brief 矩形全域の深度を上から検査する。穴や同値はカリングしない。
bool Occluded(const std::vector<Level>& levels, Box box, uint16_t nearest,
              int level, int x, int y)
{
  const int Side = 1 << level;
  if ((x + 1) * Side <= box.x0 || x * Side >= box.x1 ||
      (y + 1) * Side <= box.y0 || y * Side >= box.y1)
  {
    return true;
  }
  const auto& node = levels[level];
  if (x >= node.width || y >= node.height ||
      node.maxDepth[y * node.width + x] < nearest)
  {
    return true;
  }
  if (level == 0)
  {
    return false;
  }
  return Occluded(levels, box, nearest, level - 1, x * 2, y * 2) &&
         Occluded(levels, box, nearest, level - 1, x * 2 + 1, y * 2) &&
         Occluded(levels, box, nearest, level - 1, x * 2, y * 2 + 1) &&
         Occluded(levels, box, nearest, level - 1, x * 2 + 1, y * 2 + 1);
}

/// @brief VS/PSの共有設定。
struct Uniform
{
  Rgb8 color;
};
/// @brief 頂点位置。
struct Input
{
  Vec4 position;
};
/// @brief クリップ座標。
struct Output
{
  Vec4 clipPosition;
};
/// @brief 頂点属性を使わない画素入力。
struct Empty
{
};

/// @brief アプリ生成済みクリップ座標を渡す。
Output Vertex(const Input& in, const Uniform&)
{
  return {in.position};
}
/// @brief プリミティブごとの固定色。
Rgb8 Pixel(const Empty&, const Uniform& uniform)
{
  return uniform.color;
}

/// @brief 小さなローカル頂点表とインデックスを持つ手作りクラスタ。
struct Cluster
{
  Box box;
  float z;
  Rgb8 color;
  bool diamond;
};

/// @brief スクリーン座標からクリップ座標を生成する。
Vec4 ToClip(float x, float y, float z)
{
  return {2 * x / Width - 1, 1 - 2 * y / Height, z, 1};
}

/// @brief メッシュレット相当の独立した局所メッシュを一つ描画する。
void Submit(const Cluster& c, RenderContext& context, const Pipeline& pipe,
            Image& image, ZBuffer& z)
{
  const float X0 = static_cast<float>(c.box.x0);
  const float Y0 = static_cast<float>(c.box.y0);
  const float X1 = static_cast<float>(c.box.x1);
  const float Y1 = static_cast<float>(c.box.y1);
  const float Cx = 0.5f * (X0 + X1);
  const float Cy = 0.5f * (Y0 + Y1);
  const Vec4 Positions[]{ToClip(c.diamond ? Cx : X0, Y0, c.z),
                         ToClip(X1, c.diamond ? Cy : Y0, c.z),
                         ToClip(c.diamond ? Cx : X1, Y1, c.z),
                         ToClip(X0, c.diamond ? Cy : Y1, c.z)};
  const uint16_t Indices[]{0, 2, 1, 0, 3, 2};
  const Stream Streams[]{SoA("position", Positions)};
  const Mesh Geometry{Streams, Indices, 4};
  const Uniform State{c.color};
  const DepthBufferView Depth{z, Width, Height, Width};
  MeshBinding mesh;
  if (BindMesh(mesh, pipe, Geometry) != DrawResult::Success ||
      Draw(context, pipe, mesh, MakeVertexShader<Vertex>()(State),
           MakePixelShader<Pixel>()(State),
           BufferView{image, Width, Height, Width},
           &Depth) != DrawResult::Success)
  {
    throw std::runtime_error("draw failed");
  }
}
}  // namespace

/// @brief Hi-Zによる投入削減と、不使用時との画素・深度一致を確認する。
int main()
try
{
  RenderStorage<8192, 16> storage;
  auto context = storage.Context();
  const Uniform State{};
  Pipeline pipeline;
  if (PreparePipeline(pipeline, MakeVertexShader<Vertex>()(State),
                      MakePixelShader<Pixel>()(State)) != DrawResult::Success)
  {
    return 1;
  }
  Image baseImage;
  ZBuffer baseDepth;
  baseImage.fill({22, 35, 58});
  baseDepth.fill(FarDepth);
  Submit({{22, 27, 119, 160}, -0.40f, {52, 124, 145}, false}, context, pipeline,
         baseImage, baseDepth);
  Submit({{141, 27, 234, 160}, -0.37f, {52, 124, 145}, false}, context,
         pipeline, baseImage, baseDepth);

  const auto HiZ = BuildHiZ(baseDepth);
  Image reference = baseImage;
  Image culled = baseImage;
  ZBuffer refZ = baseDepth;
  ZBuffer culledZ = baseDepth;
  int rejected = 0;
  int submitted = 0;
  for (int y = 18; y < Height - 10; y += 20)
  {
    for (int x = 15; x < Width - 10; x += 20)
    {
      const bool Front = ((x + y) / 20) % 5 == 0;
      const Cluster Item{{x - 8, y - 8, x + 9, y + 9},
                         Front ? -0.65f : 0.30f,
                         Front ? Rgb8{249, 192, 96} : Rgb8{219, 108, 128},
                         true};
      Submit(Item, context, pipeline, reference, refZ);
      // このシーンは全頂点が同じ深度。丸め誤差に余裕を持たせて切り下げる。
      const auto Near =
          static_cast<uint16_t>(std::floor((Item.z + 1) * 32767.5f - 2));
      if (Occluded(HiZ, Item.box, Near, static_cast<int>(HiZ.size()) - 1, 0, 0))
      {
        ++rejected;
      }
      else
      {
        ++submitted;
        Submit(Item, context, pipeline, culled, culledZ);
      }
    }
  }
  for (std::size_t i = 0; i < reference.size(); ++i)
  {
    const auto& a = reference[i];
    const auto& b = culled[i];
    if (a.red != b.red || a.green != b.green || a.blue != b.blue ||
        refZ[i] != culledZ[i])
    {
      std::cerr << "reference mismatch at pixel " << i << '\n';
      return 1;
    }
  }
  std::cout << "meshlets rejected=" << rejected << ", submitted=" << submitted
            << ", reference RGB/D16 identical\n";
  return rejected > 0 && submitted > 0 &&
                 usoralis::example::WriteBmp24(
                     "hiz.bmp", {culled.begin(), culled.end()}, Width, Height)
             ? 0
             : 1;
}
catch (const std::exception& error)
{
  std::cerr << error.what() << '\n';
  return 1;
}
