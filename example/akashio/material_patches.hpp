#pragma once
#include <algorithm>
#include <string_view>
// Auto-generated from source Blender shader graph (Mix RGBA multiplication).
template <class Materials>
inline void ApplyAkashioMaterialPatches(Materials& mats)
{
  if (mats.size() > 22 &&
      std::string_view(mats[22].name) == "P / stencilled ivory")
  {
    constexpr float color[4] = {6.622105882e-01f, 7.043693266e-01f,
                                6.162315306e-01f, 1.000000000e+00f};
    std::copy_n(color, 4, mats[22].baseRGBA);
  }
  if (mats.size() > 23 && std::string_view(mats[23].name) == "P / tarred steel")
  {
    constexpr float color[4] = {1.614163110e-02f, 2.964877552e-02f,
                                3.523694467e-02f, 1.000000000e+00f};
    std::copy_n(color, 4, mats[23].baseRGBA);
  }
  if (mats.size() > 24 &&
      std::string_view(mats[24].name) == "P / galvanized frame")
  {
    constexpr float color[4] = {1.105478358e-01f, 1.463071307e-01f,
                                1.724314114e-01f, 1.000000000e+00f};
    std::copy_n(color, 4, mats[24].baseRGBA);
  }
  if (mats.size() > 25 &&
      std::string_view(mats[25].name) == "P / weld seams and plates")
  {
    constexpr float color[4] = {2.312322772e-01f, 2.699644290e-01f,
                                2.948981965e-01f, 1.000000000e+00f};
    std::copy_n(color, 4, mats[25].baseRGBA);
  }
  if (mats.size() > 26 &&
      std::string_view(mats[26].name) == "P / weathered ivory blue steel")
  {
    constexpr float color[4] = {3.121376647e-01f, 3.475573301e-01f,
                                3.517343101e-01f, 1.000000000e+00f};
    std::copy_n(color, 4, mats[26].baseRGBA);
  }
  if (mats.size() > 27 &&
      std::string_view(mats[27].name) == "P / cool ivory upper equipment")
  {
    constexpr float color[4] = {4.272542595e-01f, 4.587982179e-01f,
                                4.277143926e-01f, 1.000000000e+00f};
    std::copy_n(color, 4, mats[27].baseRGBA);
  }
  if (mats.size() > 28 &&
      std::string_view(mats[28].name) == "P / brushed process stainless")
  {
    constexpr float color[4] = {3.120310889e-01f, 3.813619024e-01f,
                                3.862740607e-01f, 1.000000000e+00f};
    std::copy_n(color, 4, mats[28].baseRGBA);
  }
  if (mats.size() > 29 &&
      std::string_view(mats[29].name) == "P / marine teal pipeline")
  {
    constexpr float color[4] = {2.128239945e-02f, 1.675618014e-01f,
                                1.726517815e-01f, 1.000000000e+00f};
    std::copy_n(color, 4, mats[29].baseRGBA);
  }
  if (mats.size() > 30 &&
      std::string_view(mats[30].name) == "P / weathered teal fairing")
  {
    constexpr float color[4] = {8.338378834e-02f, 2.761092023e-01f,
                                2.753806579e-01f, 1.000000000e+00f};
    std::copy_n(color, 4, mats[30].baseRGBA);
  }
  if (mats.size() > 31 &&
      std::string_view(mats[31].name) == "P / brass ochre enamel")
  {
    constexpr float color[4] = {4.964313325e-01f, 2.626392196e-01f,
                                5.159857227e-02f, 1.000000000e+00f};
    std::copy_n(color, 4, mats[31].baseRGBA);
  }
  if (mats.size() > 32 &&
      std::string_view(mats[32].name) == "P / safety yellow enamel")
  {
    constexpr float color[4] = {6.597330906e-01f, 3.820115396e-01f,
                                7.782350251e-02f, 1.000000000e+00f};
    std::copy_n(color, 4, mats[32].baseRGBA);
  }
  if (mats.size() > 34 &&
      std::string_view(mats[34].name) == "P / neoprene gaskets")
  {
    constexpr float color[4] = {1.378520440e-02f, 2.403833837e-02f,
                                2.820904348e-02f, 1.000000000e+00f};
    std::copy_n(color, 4, mats[34].baseRGBA);
  }
  if (mats.size() > 36 &&
      std::string_view(mats[36].name) == "P / zinc-plated flanges")
  {
    constexpr float color[4] = {5.364004516e-01f, 5.671146444e-01f,
                                5.125443962e-01f, 1.000000000e+00f};
    std::copy_n(color, 4, mats[36].baseRGBA);
  }
  if (mats.size() > 37 &&
      std::string_view(mats[37].name) == "P / vermilion isolator")
  {
    constexpr float color[4] = {4.049757080e-01f, 8.127032390e-02f,
                                3.573376616e-02f, 1.000000000e+00f};
    std::copy_n(color, 4, mats[37].baseRGBA);
  }
  if (mats.size() > 38 &&
      std::string_view(mats[38].name) == "P / non-skid roof")
  {
    constexpr float color[4] = {1.893016272e-01f, 2.202899014e-01f,
                                2.275504278e-01f, 1.000000000e+00f};
    std::copy_n(color, 4, mats[38].baseRGBA);
  }
  if (mats.size() > 39 &&
      std::string_view(mats[39].name) == "P / catwalk grating")
  {
    constexpr float color[4] = {6.086322549e-02f, 8.951277371e-02f,
                                1.028064362e-01f, 1.000000000e+00f};
    std::copy_n(color, 4, mats[39].baseRGBA);
  }
  if (mats.size() > 40 &&
      std::string_view(mats[40].name) == "P / iron oxide service")
  {
    constexpr float color[4] = {1.962477110e-01f, 7.006537153e-02f,
                                4.546407761e-02f, 1.000000000e+00f};
    std::copy_n(color, 4, mats[40].baseRGBA);
  }
}
