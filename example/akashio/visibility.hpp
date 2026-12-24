#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <usoralis/Renderer.hpp>
#include <vector>
#include "scene.hpp"

namespace demo
{
// 太陽光のシャドウマップ。すべて既存のuSolaris2描画APIでラスタライズする。
// レイトレーシング、ベイク済み照明、外部GPUを使用しない。
class Visibility
{
  using V3 = ak::Vec3;
  static constexpr size_t BatchSize = 60000;  // uint16_t index buffer
 public:
  struct Empty {};
  struct ShadowUniform
  {
#ifdef AK_COUNTERS
    size_t* vs=nullptr;size_t* ps=nullptr;
#endif
  };
  struct ClipVertex
  {
    usoralis::Vec4 clipPosition;
  };
  static ClipVertex Pass(const ClipVertex& in, const ShadowUniform& un)
  {
    #ifdef AK_COUNTERS
    if(un.vs)++*un.vs;
    #endif
    return in;
  }
  static uint8_t DepthOnly(const Empty&, const ShadowUniform& un)
  {
    #ifdef AK_COUNTERS
    if(un.ps)++*un.ps;
    #endif
    return 0;
  }

 private:
  struct Cascade
  {
    int side;
    float extent, depthSpan;
    V3 center;
    std::vector<uint16_t> depth;
  };

  V3 light_, x_, y_;
  std::array<Cascade, 3> maps_;

  static V3 Add(V3 a, V3 b)
  {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
  }
  static V3 Sub(V3 a, V3 b)
  {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
  }
  static V3 Scale(V3 a, float s)
  {
    return {s * a.x, s * a.y, s * a.z};
  }
  static float Dot(V3 a, V3 b)
  {
    return a.x * b.x + a.y * b.y + a.z * b.z;
  }
  static V3 Cross(V3 a, V3 b)
  {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x};
  }
  static V3 Unit(V3 a)
  {
    float d = Dot(a, a);
    return d > 1e-12f ? Scale(a, 1 / std::sqrt(d)) : V3{0, 0, 1};
  }

  usoralis::Vec4 Project(const Cascade& c, V3 p) const
  {
    const V3 r = Sub(p, c.center);
    return {Dot(r, x_) * 2 / c.extent, Dot(r, y_) * 2 / c.extent,
            -Dot(r, light_) * 2 / c.depthSpan, 1};
  }

  // 小規模なテクスチャ参照と同じ連続サンプリングとして、4x4点のPCFを実施。
  float Pcf(const Cascade& c, V3 p, V3 n) const
  {
    const float texel = c.extent / c.side;
    const float nl = std::max(0.0f, Dot(n, light_));
    // 受光面から僅かに離し、D16量子化や傾いた面による自己陰影を防ぐ。
    const auto clip = Project(c, Add(p, Scale(n, 0.007f + texel * 0.85f)));
    const float compare =
        (clip.z + 1) * 32767.5f -
        (2.f + texel * 65535 / c.depthSpan * (1.f + 1.2f * (1 - nl)));
    if (!(clip.z >= -1.f && clip.z <= 1.f))
    {
      return 1.f;
    }
    const float px = (clip.x + 1.f) * c.side * .5f - .5f,
                py = (1.f - clip.y) * c.side * .5f - .5f;
    const int ix = int(std::floor(px)), iy = int(std::floor(py));
    const float fx = px - ix, fy = py - iy;
    float z = 0;
    for (int j = -1; j <= 2; j++)
    {
      float wy = (j == -1 ? 1 - fy : j == 2 ? fy : 1.f);
      int v = std::clamp(iy + j, 0, c.side - 1);
      for (int i = -1; i <= 2; i++)
      {
        float wx = (i == -1 ? 1 - fx : i == 2 ? fx : 1.f);
        int u = std::clamp(ix + i, 0, c.side - 1);
        z += wx * wy * (compare <= c.depth[size_t(v) * c.side + u] ? 1.f : 0.f);
      }
    }
    return z / 9.f;
  }

  void Render(Cascade& c, std::span<const Tri> tris,
              std::span<const ak::Material> mats)
  {
    using namespace usoralis;
    c.depth.assign(size_t(c.side) * c.side, 65535u);
    std::vector<uint8_t> color(c.depth.size());
    DepthBufferView depth{std::span(c.depth), c.side, c.side, size_t(c.side)};
    BufferView<uint8_t> target{std::span(color), c.side, c.side,
                               size_t(c.side)};
    struct Batch
    {
      Vec4 clip[BatchSize];
    };
    auto batch = std::make_unique<Batch>();
    std::vector<uint16_t> indices(BatchSize);
    for (size_t i = 0; i < BatchSize; i++)
    {
      indices[i] = uint16_t(i);
    }
    ShadowUniform uniform{};
#ifdef AK_COUNTERS
    size_t worldVertex=0,vsCount=0,psCount=0,drawCalls=0,clipPlanes=0,clipNew=0;
    uniform.vs=&vsCount;uniform.ps=&psCount;
#endif
    auto vs = MakeVertexShader<Pass>()(uniform);
    auto ps = MakePixelShader<DepthOnly>()(uniform);
    Pipeline pipeline;
    MeshBinding binding;
    if (PreparePipeline(pipeline, vs, ps) != DrawResult::Success)
    {
      throw std::runtime_error("Shadow pipeline link failed");
    }
    auto storage =
        std::make_unique<RenderStorage<32768, alignof(std::max_align_t)>>();
    auto ctx = storage->Context();
    size_t count = 0, drawn = 0;
    const Stream streams[] = {// SoAデータはDrawが終わるまで保持する。
                              SoA("clipPosition", batch->clip)};
    auto flush = [&]
    {
      if (!count)
      {
        return;
      }
      Mesh mesh{streams, std::span<const uint16_t>(indices.data(), count),
                count};
      if (BindMesh(binding, pipeline, mesh) != DrawResult::Success ||
          Draw(ctx, pipeline, binding, vs, ps, target, &depth) !=
              DrawResult::Success)
      {
        throw std::runtime_error("Shadow mesh draw failed");
      }
      #ifdef AK_COUNTERS
      ++drawCalls;
      #endif
      drawn += count / 3;
      count = 0;
    };
    for (const auto& t : tris)
    {
      if (t.m >= mats.size() || (mats[t.m].flags & 1u) ||
          mats[t.m].baseRGBA[3] < .5f)
      {
        continue;
      }
      #ifdef AK_COUNTERS
      worldVertex+=3;
      #endif
      Vec4 p[3] = {Project(c, t.v[0].p), Project(c, t.v[1].p),
                   Project(c, t.v[2].p)};
      bool invalid = false;
      for (int k = 0; k < 3; k++)
      {
        float lo = std::min({p[0][k], p[1][k], p[2][k]});
        float hi = std::max({p[0][k], p[1][k], p[2][k]});
        if (!std::isfinite(lo) || !std::isfinite(hi) || lo > 1.f || hi < -1.f)
        {
          invalid = true;
        }
      }
      if (invalid)
      {
        continue;
      }
      // us2の固定点走査線の座標範囲を守るため、ビューポート外をここで幾何クリップ。
      // 凸三角形を6平面でクリップすると最大9頂点。途中結果も同じ上限。
      std::array<Vec4, 12> first{}, second{};
      std::copy(p, p + 3, first.begin());
      size_t n = 3;
      for (int axis = 0; axis < 3 && n >= 3; axis++)
      {
        for (float sign : {-1.f, 1.f})
        {
          bool needsClip = false;
          for (size_t i = 0; i < n; i++)
          {
            if (sign * first[i][axis] > 1.f)
            {
              needsClip = true;
              break;
            }
          }
          if (!needsClip)
          {
            continue;
          }
          #ifdef AK_COUNTERS
          ++clipPlanes;
          #endif
          size_t m = 0;
          for (size_t i = 0; i < n; i++)
          {
            Vec4 a = first[i], b = first[(i + 1) % n];
            float da = 1.f - sign * a[axis], db = 1.f - sign * b[axis];
            const bool insideA = da >= 0.f, insideB = db >= 0.f;
            if (insideA)
            {
              second[m++] = a;
            }
            if (insideA != insideB)
            {
              #ifdef AK_COUNTERS
              ++clipNew;
              #endif
              Vec4 v = a + (b - a) * (da / (da - db));
              v[axis] = sign;  // 境界上の丸め誤差を防ぐ
              second[m++] = v;
            }
          }
          n = m;
          first.swap(second);
          if (n < 3)
          {
            break;
          }
        }
      }
      for (size_t i = 1; i + 1 < n; i++)
      {
        Vec4 q[3] = {first[0], first[i], first[i + 1]};
        for (auto v : q)
        {
          for (int k = 0; k < 3; k++)
          {
            v[k] = std::clamp(v[k], -1.f, 1.f);
          }
          batch->clip[count++] = v;
        }
        if (count == BatchSize)
        {
          flush();
        }
      }
    }
    flush();
#ifdef AK_COUNTERS
    std::fprintf(stderr,"SHADOW_COUNTERS extent=%.1f worldVertex=%zu clipPlanes=%zu clipNewVertices=%zu passThroughVS=%zu drawCalls=%zu submitted=%zu depthOnlyPS=%zu\n",c.extent,worldVertex,clipPlanes,clipNew,vsCount,drawCalls,drawn,psCount);
#endif
    std::fprintf(
        stderr, "raster shadow: %dx%d %.1fm, %zu triangles, %zu depth pixels\n",
        c.side, c.side, c.extent, drawn,
        size_t(std::count_if(c.depth.begin(), c.depth.end(),
                             [](auto v)
                             {
                               return v != 65535;
                             })));
  }

 public:
  Visibility(std::span<const Tri> tris, std::span<const ak::Material> mats,
             V3 sunDir)
      : light_(Unit(sunDir)),
        x_(Unit(Cross(std::abs(light_.z) < .95f ? V3{0, 0, 1} : V3{0, 1, 0},
                      light_))),
        y_(Cross(light_, x_)),
        maps_{{{1024, 30.f, 120.f, {0, -14, 10}, {}},
               {1024, 120.f, 250.f, {0, 0, 8}, {}},
               {1024, 600.f, 650.f, {0, 0, 0}, {}}}}
  {
    for (auto& c : maps_)
    {
      Render(c, tris, mats);
    }
  }

  float sun(V3 p, V3 n, V3 /*direction*/) const
  {
    n = Unit(n);
    if (Dot(n, light_) <= 0.f)
    {
      return 1.f;
    }
    for (size_t i = 0; i < maps_.size(); i++)
    {
      const auto& c = maps_[i];
      const auto pos = Project(c, p);
      const float edge = std::max(std::abs(pos.x), std::abs(pos.y));
      if (edge >= .98f || std::abs(pos.z) >= .98f)
      {
        continue;
      }
      float s = Pcf(c, p, n);
      if (edge > .86f && i + 1 < maps_.size())
      {
        const auto& next = maps_[i + 1];
        const auto q = Project(next, p);
        if (std::max(std::abs(q.x), std::abs(q.y)) < .98f &&
            std::abs(q.z) < .98f)
        {
          float a = std::clamp((edge - .86f) / .12f, 0.f, 1.f);
          s = (1 - a) * s + a * Pcf(next, p, n);
        }
      }
      return s;
    }
    return 1.f;
  }
};
}  // namespace demo
