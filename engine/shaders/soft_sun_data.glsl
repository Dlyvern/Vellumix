#ifndef VLX_SOFT_SUN_DATA_GLSL
#define VLX_SOFT_SUN_DATA_GLSL

#include "depth_plane.glsl"
#include "shadow_data.glsl"

layout(push_constant) uniform PushConstants
{
    ScreenRayData data;
    ShadowData shadows;
    vec3 cameraPosition;
    uint searchCount;
    uint filterCount;
    uint rawTexture;
} pc;

const float k_noFarBlockers = 2.0;
const float k_unknown = 3.0;

#endif
