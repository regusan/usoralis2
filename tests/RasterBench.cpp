// 元のサンプルと同じシェーダーを使用する。
#include "../example/samples/mesh/MeshScene.hpp"

#include <chrono>
#include <cstdlib>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <random>
#include <vector>
namespace usoralis::detail
{
#include "Barycentric.inl"
#include "Reference.inl"
}  // namespace usoralis::detail

using namespace usoralis;
using namespace samples::mesh;
using namespace usoralis::detail;

constexpr int Width = 320, Height = 240;
/// @brief Flat補間だけを使用する入力。
struct FlatIn
{
  USORALIS_INTERPOLATION(Flat) uint32_t id;
};
/// @brief Flat属性を色に変換する。
Color FlatMain(const FlatIn& in, const PixelUniform&)
{
  return {uint8_t(in.id), 0, 0};
}
using Tri = std::array<Vec2, 3>;
using Mask = std::array<uint8_t, Width * Height>;
/// @brief 整数走査のカバレッジを参照実装と比較する。
void CheckCoverage()
{
  // 検証結果を再現できるよう、乱数のシードを固定する。
  std::mt19937 rng(42);  // NOLINT(bugprone-random-generator-seed)
  std::uniform_int_distribution<int> d(-512, 8192);
  Mask a{}, b{}, ref{};
  int count = 0;
  auto mark = [](Mask& m, int y, int l, int r)
  {
    for (int x = l; x < r; ++x)
    {
      m[y * 320 + x]++;
    }
  };
  auto test = [&](Tri p)
  {
    CoverageSetup s;
    if (!SetupCoverage(p, {0, Width, 0, Height}, s))
    {
      std::abort();
    }
    a.fill(0);
    b.fill(0);
    ref.fill(0);
    WalkScanline(s,
                 [&](int y, int l, int r)
                 {
                   mark(a, y, l, r);
                 });
    WalkScanline2(s,
                  [&](int y, int l, int r)
                  {
                    mark(b, y, l, r);
                  });
    for (int y = s.box.y0; y < s.box.y1; ++y)
    {
      for (int x = s.box.x0; x < s.box.x1; ++x)
      {
        bool in = true;
        for (auto e : s.edge)
        {
          in &= int64_t(e.a) * x + int64_t(e.b) * y + e.c >= 0;
        }
        ref[y * 320 + x] = in;
      }
    }
    if (a != b || a != ref)
    {
      std::cerr << "coverage mismatch\n";
      std::abort();
    }
    ++count;
  };
  for (int k = 0; k < 2000; ++k)
  {
    Tri p;
    for (auto& v : p)
    {
      v = {static_cast<float>(d(rng)) / 16.f,
           static_cast<float>(d(rng)) / 16.f};
    }
    test(p);
  }
  for (int k = 0; k < 10000; ++k)
  {
    Tri p;
    int x = d(rng) / 2, y = d(rng) / 3;
    for (auto& v : p)
    {
      v = {static_cast<float>(x + int(rng() % 81) - 40) / 16.f,
           static_cast<float>(y + int(rng() % 81) - 40) / 16.f};
    }
    test(p);
  }
  test({Vec2{0, 0}, Vec2{320, 0}, Vec2{0, 240}});
  test({Vec2{10.5f, 10.5f}, Vec2{30.5f, 10.5f}, Vec2{10.5f, 30.5f}});
  test({Vec2{10.5f, 10.5f}, Vec2{10.5f, 30.5f}, Vec2{30.5f, 10.5f}});
  test({Vec2{1, 1}, Vec2{2, 2}, Vec2{3, 3}});
  test({Vec2{-1024, -1024}, Vec2{1024, -1024}, Vec2{1024, 1024}});
  // 共有辺がピクセル中心を通る2三角形。矩形全体がちょうど一度塗られること。
  a.fill(0);
  for (Tri p :
       {Tri{Vec2{10.5f, 10.5f}, Vec2{30.5f, 10.5f}, Vec2{30.5f, 30.5f}},
        Tri{Vec2{10.5f, 10.5f}, Vec2{30.5f, 30.5f}, Vec2{10.5f, 30.5f}}})
  {
    CoverageSetup s;
    SetupCoverage(p, {0, Width, 0, Height}, s);
    WalkScanline2(s,
                  [&](int y, int l, int r)
                  {
                    mark(a, y, l, r);
                  });
  }
  for (int y = 0; y < 240; ++y)
  {
    for (int x = 0; x < 320; ++x)
    {
      if (a[y * 320 + x] != (x >= 10 && x < 30 && y >= 10 && y < 30))
      {
        std::abort();
      }
    }
  }
  std::cerr << "coverage: " << count
            << " triangles + shared-edge rectangle OK\n";
}
/// @brief ベンチマーク用の三角形シーン。
struct Scene
{
  const char* name;
  std::vector<Tri> triangles;
};
/// @brief 計測対象のシーンを生成する。
std::vector<Scene> Scenes()
{
  std::vector<Scene> scenes{
      {"large", {{Vec2{24, 20}, Vec2{290, 212}, Vec2{42, 225}}}},
      {"thin", {{Vec2{10, 10}, Vec2{310, 230}, Vec2{296, 230}}}},
      {"wide", {{Vec2{5, 100}, Vec2{315, 108}, Vec2{16, 120}}}},
      {"small64", {}}};
  for (int y = 0; y < 8; ++y)
  {
    for (int x = 0; x < 8; ++x)
    {
      float a = static_cast<float>(7 + x * 38),
            b = static_cast<float>(5 + y * 29);
      scenes.back().triangles.push_back(
          {Vec2{a, b}, Vec2{a + 10, b + 1}, Vec2{a + 2, b + 9}});
    }
  }
  return scenes;
}
using Kernel = void (*)(const RasterJob&);
/// @brief 計測用のCPU時刻をナノ秒単位で取得する。
static double CpuNow()
{
  timespec t{};
  clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
  return double(t.tv_sec) * 1e9 + static_cast<double>(t.tv_nsec);
}
static constexpr const char* Names[] = {"initial", "barycentric",
                                        "incremental"};
/// @brief 描画処理を繰り返して実行時間を計測する。
template <class Run>
void Measure(const Scene& scene, const char* shader, const char* phase,
             size_t pixels, Run run)
{
  std::array<std::array<double, 7>, 3> times{};
  for (int rep = 0; rep < 7; ++rep)
  {
    for (int j = 0; j < 3; ++j)
    {
      int k = (j + rep) % 3;
      run(k);
      auto start = CpuNow();
      run(k);
      auto end = CpuNow();
      int n = std::clamp(int(10000000 / std::max(end - start, 1.0)), 2, 100000);
      start = CpuNow();
      for (int i = 0; i < n; ++i)
      {
        run(k);
      }
      end = CpuNow();
      times[k][rep] = (end - start) / n;
    }
  }
  for (int k = 0; k < 3; ++k)
  {
    auto& v = times[k];
    std::sort(v.begin(), v.end());
    std::cout << phase << ',' << scene.name << ',' << shader << ',' << Names[k]
              << ',' << scene.triangles.size() << ',' << pixels << ','
              << std::fixed << std::setprecision(2) << v[3] << ',' << v[0]
              << ',' << v[6] << '\n';
  }
  std::cout.flush();
}
/// @brief 2つの色が異なるかを判定する。
static bool Diff(Color a, Color b)
{
  return a.r != b.r || a.g != b.g || a.b != b.b;
}
/// @brief 描画済みの色かどうかを判定する。
static bool Drawn(Color a)
{
  return a.r || a.g || a.b;
}
/// @brief シェーダーとラスタ方式ごとの性能を比較する。
template <auto F>
void Bench(const Scene& scene, const char* name,
           std::span<const Stream> varying, const Stream& pos,
           std::span<const uint16_t> indices, const Mesh& mesh)
{
  static constexpr Kernel Kernels[] = {
      &RasterInitialKernel<F>,
      &RasterBarycentricKernel<F>,
      &RasterKernel<F>,
  };
  PixelUniform u{1};
  std::array<Color, Width * Height> targetPixels{};
  const BufferView Target{targetPixels, Width, Height, Width};
  const auto RasterTarget = EraseTarget(Target);
  constexpr auto Region = FullRegion(Width, Height);
  RasterJob job{pos, varying, indices, &u, RasterTarget, Region};
  auto verify = [&](const char* phase, auto run)
  {
    std::array<decltype(targetPixels), 3> outputs;
    for (int k = 0; k < 3; ++k)
    {
      targetPixels.fill({0, 0, 0});
      run(k);
      outputs[k] = targetPixels;
    }
    size_t pixels = 0, oldPixels = 0, oldMask = 0, oldRgb = 0, newRgb = 0,
           newMask = 0;
    for (size_t i = 0; i < Target.pixels.size(); ++i)
    {
      auto a = outputs[0][i], b = outputs[1][i], c = outputs[2][i];
      pixels += Drawn(c);
      oldPixels += Drawn(a);
      oldMask += Drawn(a) != Drawn(c);
      oldRgb += Diff(a, c);
      newRgb += Diff(b, c);
      newMask += Drawn(b) != Drawn(c);
    }
    if (newMask)
    {
      std::abort();
    }  // このベンチマークの色は非黒なのでカバレッジを比較できる。
    std::cerr << phase << ',' << scene.name << ',' << name
              << ",old_pixels=" << oldPixels << ",new_pixels=" << pixels
              << ",mask_diff=" << oldMask << ",rgb_diff=" << oldRgb
              << ",incremental_rgb_diff=" << newRgb << '\n';
    return pixels;
  };
  auto raster = [&](int k)
  {
    Kernels[k](job);
    asm volatile("" : : "g"(&Target) : "memory");
  };
  auto n = verify("raster", raster);
  Measure(scene, name, "raster", n, raster);
  // Draw全体は元のVertexMainを使い、3方式とも同一のMesh/Uniform/VSを使用。
  const VertexUniform Vu{0, 2};
  constexpr auto Pixel = MakePixelShader<F>();
  RenderStorage<8192, 16> storage;
  auto context = storage.Context();
  auto draw = [&](int k)
  {
    auto ps = Pixel(u);
    ps.shader.execute = Kernels[k];
    Pipeline pipeline;
    MeshBinding binding;
    const auto Vs = Vertex(Vu);
    if (PreparePipeline(pipeline, Vs, ps) != DrawResult::Success ||
        BindMesh(binding, pipeline, mesh) != DrawResult::Success ||
        Draw(context, pipeline, binding, Vs, ps, Target) != DrawResult::Success)
    {
      std::abort();
    }
    asm volatile("" : : "g"(&Target) : "memory");
  };
  n = verify("draw", draw);
  Measure(scene, name, "draw", n, draw);
}
/// @brief 実行入口。
int main(int argc, char**)
{
  CheckCoverage();
  if (argc > 1)
  {
    return 0;
  }
  std::cout << "phase,scene,shader,mode,triangles,covered_pixels,median_ns,min_"
               "ns,max_ns\n";
  for (auto& scene : Scenes())
  {
    std::vector<Vec4> clip;
    std::vector<Vec2> positions;
    std::vector<Uv> uv;
    std::vector<float> light;
    std::vector<uint32_t> id;
    std::vector<uint16_t> indices;
    for (auto& tri : scene.triangles)
    {
      for (int i = 0; i < 3; ++i)
      {
        auto p = tri[i];
        float w = 1 + static_cast<float>(i) * .37f;
        indices.push_back(clip.size());
        positions.push_back({p.x / 160 - 1, 1 - p.y / 120});
        clip.push_back({(p.x / 160 - 1) * w, (1 - p.y / 120) * w, 0, w});
        uv.push_back({i == 1 ? 1.f : i == 2 ? .5f : 0.f, i == 2 ? 1.f : 0.f});
        light.push_back(.2f + static_cast<float>(i) * .25f);
        id.push_back(2);
      }
    }
    auto stream = []<class T>(const char* n, const std::vector<T>& v)
    {
      return Stream{DescribeField<T>(n),
                    reinterpret_cast<const std::byte*>(v.data()), v.size()};
    };
    auto pos = stream("clipPosition", clip);
    Stream uvS[] = {stream("uv", uv)},
           litS[] = {stream("light", light), stream("id", id)},
           flatS[] = {stream("id", id)};
    Stream meshS[] = {stream("position", positions), stream("uv", uv)};
    Mesh mesh{meshS, indices, positions.size()};
    Bench<UvMain>(scene, "perspective", uvS, pos, indices, mesh);
    Bench<LitMain>(scene, "linear", litS, pos, indices, mesh);
    Bench<FlatMain>(scene, "flat", flatS, pos, indices, mesh);
  }
}
