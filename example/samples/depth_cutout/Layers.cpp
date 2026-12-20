#include "DepthCutout.hpp"

namespace samples::depth_cutout
{
const std::array<Rgb8, 3> IdColors{Rgb8{40, 128, 220}, Rgb8{81, 201, 135},
                                   Rgb8{236, 124, 67}};

const std::array<Layer, 3> Layers{
    Layer{-.92f, -.8f, .92f, .8f, .62f},
    Layer{-.48f, -.67f, .80f, .71f, .1f},
    Layer{-.80f, -.57f, .52f, .57f, -.42f},
};

}  // namespace samples::depth_cutout
