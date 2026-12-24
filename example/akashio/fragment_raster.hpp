#pragma once
#include "coverage64.hpp"
#include "VisibilitySimd.hpp"
// us2の標準カバレッジ走査(ForEachSpan)と補間を利用。
// 利用側のFP32逆深度を使用し、遠景でも近接する表面を分離する。
inline void FragmentRaster(const u::ScreenTriangle<PixIn>& tri,
                           const u::RasterContext<VisPixel, DrawParams>& ctx)
{
  #ifdef AK_COUNTERS
  auto* stats=ctx.uniform.stats;if(stats)++stats->raster;
  #endif
  const auto p = tri.screen;
  // 画面平面上の1/wは線形。クリップ後の各頂点から平面係数を求める。
  const double ux = double(p[1].x) - p[0].x, uy = double(p[1].y) - p[0].y;
  const double vx = double(p[2].x) - p[0].x, vy = double(p[2].y) - p[0].y;
  const double det = ux * vy - uy * vx;
  if (!std::isfinite(det) || std::abs(det) < 1.e-20)
  {
    return;
  }
  #ifdef AK_COUNTERS
  if(stats)++stats->valid;
  #endif
  const double d0 = tri.invW[0], du = double(tri.invW[1]) - d0,
               dv = double(tri.invW[2]) - d0;
  const double dx = (du * vy - dv * uy) / det, dy = (ux * dv - vx * du) / det;
  const auto sample = tri.MakeInterpolator();
  vis_simd::Plane simdPlane{};bool planeReady=false;
  auto drawSpan = [&](int y, int left, int right)
      {
        #ifdef AK_COUNTERS
        if(stats){++stats->spans;stats->depthTests+=size_t(right-left);}
        #endif
        double q = d0 + dx * (double(left) + .5 - p[0].x) +
                   dy * (double(y) + .5 - p[0].y);
        auto* z = ctx.uniform.depth + size_t(y) * ctx.target.stride + left;
        auto* dst =
            ctx.target.pixels.data() + size_t(y) * ctx.target.stride + left;
        int scalarStart=left;
        if(vis_simd::current && right-left>=vis_simd::minSpan){
          if(!planeReady){simdPlane=vis_simd::Prepare(tri);planeReady=true;}
          auto r=vis_simd::current(simdPlane,left,y,right-left,vis_simd::minSpan,q,dx,z,dst);
          scalarStart+=r.consumed;z+=r.consumed;dst+=r.consumed;
#ifdef AK_COUNTERS
          if(stats){stats->depthPass+=r.passed;stats->simdBlocks+=r.blocks;stats->simdLanes+=r.consumed;stats->simdPass+=r.passed;stats->simdSpans++;}
#endif
        }
        for (int x = scalarStart; x < right; x++, q += dx, ++z, ++dst)
        {
          const float newZ = float(q);
          if (newZ > *z && std::isfinite(newZ))
          {
            #ifdef AK_COUNTERS
            if(stats)++stats->depthPass;
            #endif
            const auto s = sample(x, y);
            *z = newZ;
            *dst = {s.bary.x, s.bary.y, s.id};
          }
        }
      };
  auto bounds=ctx.bounds;
  bounds.y0=std::max(bounds.y0,ctx.uniform.minRow);
  bounds.y1=std::min(bounds.y1,ctx.uniform.maxRow);
  if(ctx.uniform.fullCoverage)fullcov::spans(tri.screen,bounds,drawSpan);
  else tri.ForEachSpan(bounds,drawSpan);
}
