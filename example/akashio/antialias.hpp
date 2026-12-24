#pragma once
// Luminance-guided spatial AA on the finished image. Single pass, no
// supersampling or temporal history. Preserve isolated thin silhouettes and
// readable labels.
template <class Color>
void edgeAA(std::vector<Color>& image, int w, int h)
{
  if (w < 3 || h < 3)
  {
    return;
  }
  std::vector<Color> dst = image;
  auto lum = [](Color c)
  {
    return (.2126f * c.r + .7152f * c.g + .0722f * c.b) / 255.f;
  };
  auto sample = [&](float a, float b)
  {
    a = std::clamp(a, 0.f, float(w - 1));
    b = std::clamp(b, 0.f, float(h - 1));
    int i = int(a), j = int(b);
    float u = a - i, v = b - j;
    auto as = [](Color c)
    {
      return V{float(c.r), float(c.g), float(c.b)};
    };
    return mix3(
        mix3(as(image[j * w + i]), as(image[j * w + std::min(i + 1, w - 1)]),
             u),
        mix3(as(image[std::min(j + 1, h - 1) * w + i]),
             as(image[std::min(j + 1, h - 1) * w + std::min(i + 1, w - 1)]), u),
        v);
  };
  rows(h,
       [&](int y)
       {
         if (y < 1 || y >= h - 1)
         {
           return;
         }
         for (int x = 1; x < w - 1; x++)
         {
           auto at = [&](int dx, int dy)
           {
             return lum(image[(y + dy) * w + x + dx]);
           };
           float nw = at(-1, -1), ne = at(1, -1), sw = at(-1, 1), se = at(1, 1),
                 mc = at(0, 0);
           float low = std::min({nw, ne, sw, se, mc}),
                 hi = std::max({nw, ne, sw, se, mc});
           if (hi - low < std::max(.035f, hi * .13f))
           {
             continue;
           }
           float dx = -(nw + ne - sw - se), dy = nw + sw - ne - se;
           float red = std::max((nw + ne + sw + se) * .03125f, .0078125f);
           float inv = 1 / (std::min(std::abs(dx), std::abs(dy)) + red);
           dx = std::clamp(dx * inv, -4.f, 4.f);
           dy = std::clamp(dy * inv, -4.f, 4.f);
           V aa = mul3(add3(sample(x - dx / 6, y - dy / 6),
                            sample(x + dx / 6, y + dy / 6)),
                       .5f);
           V bb = add3(mul3(aa, .5f),
                       mul3(add3(sample(x - dx * .5f, y - dy * .5f),
                                 sample(x + dx * .5f, y + dy * .5f)),
                            .25f));
           float lb = ak::luminance(bb) / 255.f;
           V r = (lb < low || lb > hi) ? aa : bb;
           dst[y * w + x] = rgb8(mul3(r, 1.f / 255));
         }
       });
  image.swap(dst);
}
