#ifndef VLX_ENGINE_POST_PROCESS_BLEND_HPP
#define VLX_ENGINE_POST_PROCESS_BLEND_HPP

#include "engine/color_grading_settings.hpp"
#include "engine/scene.hpp"

#include "vellumix/math/math.hpp"

namespace vlx::engine
{
    ColorGradingSettings blendColorGrading(Scene& scene, const math::Vec3& viewer, const ColorGradingSettings& settings);
} //namespace vlx::engine

#endif //VLX_ENGINE_POST_PROCESS_BLEND_HPP
