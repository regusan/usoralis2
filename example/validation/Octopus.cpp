#include <samples/octopus/Octopus.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <type_traits>
#include <vector>
#include "BmpWriter.hpp"

namespace
{
using namespace usoralis;
namespace octopus = samples::octopus;

/// @brief BMPのファイル出力はホストのランナーが担当する。
template <class Pixel>
bool Save(const char* name, std::span<const Pixel> pixels, int width,
          int height)
{
  std::vector<example::Rgb8> out;
  out.reserve(pixels.size());
  for (const Pixel& pixel : pixels)
  {
    if constexpr (std::is_same_v<Pixel, Color>)
    {
      out.push_back({pixel.r, pixel.g, pixel.b});
    }
    else
    {
      out.push_back(
          {static_cast<uint8_t>((pixel.value >> 11u) * 255u / 31u),
           static_cast<uint8_t>(((pixel.value >> 5u) & 63u) * 255u / 63u),
           static_cast<uint8_t>((pixel.value & 31u) * 255u / 31u)});
    }
  }
  return example::WriteBmp24(name, out, width, height).has_value();
}

/// @brief 8本に隣接ウェイトがあり、途中は変形し、1周期で戻ることを確認。
bool CheckRig(const octopus::Mesh& mesh)
{
  octopus::Pose start, half, end;
  octopus::Animate(start, 0.0f);
  octopus::Animate(half, .37f);
  octopus::Animate(end, 1.0f);
  std::array<unsigned, octopus::Arms> blendPerArm{};
  size_t countMoved = 0, countBlended = 0;
  const Vec3 BodyMotion = Vec3(half.matrices[0][3] - start.matrices[0][3]);
  for (size_t i = 0; i < mesh.vertexCount; ++i)
  {
    const octopus::Vertex V = mesh.At(i);
    if (V.bone0 >= octopus::Bones || V.bone1 >= octopus::Bones)
    {
      return false;
    }
    if (V.bone0 != V.bone1 && V.weight > 0 && V.weight < 255)
    {
      if (V.bone1 == 0)
      {
        return false;
      }
      const unsigned arm1 = (V.bone1 - 1) / octopus::Joints;
      const bool valid = V.bone0 == 0 ? V.bone1 == octopus::BoneIndex(arm1, 0)
                                      : V.bone1 == V.bone0 + 1 &&
                                            static_cast<unsigned>(V.bone0 - 1) /
                                                    octopus::Joints ==
                                                arm1;
      if (!valid)
      {
        return false;
      }
      ++blendPerArm[arm1];
      ++countBlended;
    }
    const octopus::Influences Influences{V.bone0, V.bone1, V.weight};
    const auto a =
        octopus::Deform(V.position, V.normal, Influences, start, false);
    const auto b =
        octopus::Deform(V.position, V.normal, Influences, half, false);
    const auto c =
        octopus::Deform(V.position, V.normal, Influences, end, false);
    const float gap = glm::length(a.position - c.position);
    const float length = glm::length(b.normal);
    if (!std::isfinite(length) || !std::isfinite(gap) || gap > .00002f ||
        !std::isfinite(glm::length(b.position)) ||
        std::abs(length - 1.0f) > .0001f)
    {
      return false;
    }
    countMoved += glm::length(b.position - a.position - BodyMotion) > .025f;
  }
  std::printf(
      "vertices=%zu triangles=%zu shared weights=%zu moved=%zu mesh=%zuB "
      "pose=%zuB\n",
      mesh.vertexCount, mesh.indexCount / 3, countBlended, countMoved,
      sizeof(mesh), sizeof(octopus::Pose));
  return std::ranges::all_of(blendPerArm,
                             [](unsigned count)
                             {
                               return count > 0;
                             }) &&
         countMoved > mesh.vertexCount / 5;
}

template <class Pixel>
bool Run(bool animated, bool pigmentOnly)
{
  constexpr bool PicoProfile = std::is_same_v<Pixel, Rgb565>;
  constexpr int Width = PicoProfile ? 240 : 480;
  constexpr int Height = PicoProfile ? 240 : 424;
  static octopus::Mesh mesh;
  static std::array<Pixel, Width * Height> color;
  static std::array<uint16_t, Width * Height> depth;
  static RenderStorage<8192, 16> scratch;
  auto context = scratch.Context();
  const BufferView Frame{color, Width, Height, Width};
  const DepthBufferView Z{depth, Width, Height, Width};
  octopus::BuildMesh(mesh);
  octopus::Scene<Pixel> scene;
  if (!CheckRig(mesh) || !scene.Prepare(mesh))
  {
    return false;
  }
  const auto render = [&](float phase, bool rigid, float pigment, bool active)
  {
    octopus::Pose pose;
    octopus::Animate(pose, phase);
    octopus::Clear(Frame, Z);
    return scene.RenderFrame(context, Frame, Z, pose, rigid, pigment, active) &&
           std::ranges::count_if(depth,
                                 [](uint16_t value)
                                 {
                                   return value != 0xffffu;
                                 }) > 1500;
  };

  constexpr float SamplePhase = .37f;
  if (pigmentOnly)
  {
    // 同一姿勢に固定し、模様だけが変わる様子を撮る。
    if (!render(SamplePhase, false, 0.0f, false) ||
        !Save<Pixel>("octopus_pigment_off.bmp", color, Width, Height) ||
        !render(SamplePhase, false, .15f, true) ||
        !Save<Pixel>("octopus_pigment_a.bmp", color, Width, Height) ||
        !render(SamplePhase, false, .65f, true) ||
        !Save<Pixel>("octopus_pigment_b.bmp", color, Width, Height))
    {
      return false;
    }
    if (animated)
    {
      constexpr int Frames = 48;
      for (int frame = 0; frame < Frames; ++frame)
      {
        const float pigment = static_cast<float>(frame) / Frames;
        char name[32];
        std::snprintf(name, sizeof(name), "octopus_pigment_%02d.bmp", frame);
        if (!render(SamplePhase, false, pigment, true) ||
            !Save<Pixel>(name, color, Width, Height))
        {
          return false;
        }
      }
    }
    return true;
  }

  if (!render(SamplePhase, false, .15f, true))
  {
    return false;
  }
  const std::vector<Pixel> Smooth(color.begin(), color.end());
  const char* const MainFile = PicoProfile ? "octopus_pico.bmp" : "octopus.bmp";
  const char* const RigidFile =
      PicoProfile ? "octopus_pico_rigid.bmp" : "octopus_rigid.bmp";
  if (!Save<Pixel>(MainFile, color, Width, Height) ||
      !render(SamplePhase, true, .15f, true) ||
      !Save<Pixel>(RigidFile, color, Width, Height))
  {
    return false;
  }
  const auto different = [](Pixel a, Pixel b)
  {
    if constexpr (PicoProfile)
    {
      return a.value != b.value;
    }
    else
    {
      return a.r != b.r || a.g != b.g || a.b != b.b;
    }
  };
  size_t countChanged = 0;
  for (size_t i = 0; i < color.size(); ++i)
  {
    countChanged += different(Smooth[i], color[i]);
  }
  std::printf("weighted compared with rigid: %zu changed pixels\n",
              countChanged);
  if (countChanged < 100)
  {
    return false;
  }

  const int FrameCount = animated ? 48 : 4;
  for (int frame = 0; frame < FrameCount; ++frame)
  {
    const float phase = static_cast<float>(frame) / FrameCount;
    char filename[32];
    std::snprintf(filename, sizeof(filename), "octopus_%02d.bmp", frame);
    const float pigment =
        static_cast<float>((2 * frame) % FrameCount) / FrameCount;
    if (!render(phase, false, pigment, true) ||
        !Save<Pixel>(filename, color, Width, Height))
    {
      return false;
    }
  }
  return true;
}
}  // namespace

/// @brief スキニング比較と、姿勢を固定した色素胞デモを切り替える。
int main(int argc, char** argv)
{
  bool animated = false, pico = false, pigmentOnly = false;
  for (int i = 1; i < argc; ++i)
  {
    const std::string_view Arg{argv[i]};
    if (Arg == "--animate")
    {
      animated = true;
    }
    else if (Arg == "--pico")
    {
      pico = true;
    }
    else if (Arg == "--pigment")
    {
      pigmentOnly = true;
    }
    else
    {
      return EXIT_FAILURE;
    }
  }
  const bool ok = pico ? Run<usoralis::Rgb565>(animated, pigmentOnly)
                       : Run<usoralis::Color>(animated, pigmentOnly);
  return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
