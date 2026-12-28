#ifndef VLX_CONTACT_SHADOW_DATA_GLSL
#define VLX_CONTACT_SHADOW_DATA_GLSL

#include "depth_plane.glsl"
#include "shadow_data.glsl"

layout(push_constant) uniform PushConstants
{
    ScreenRayData data;
    ShadowData shadows;
    vec3 cameraPosition;
    float reach;
    uint stepCount;
    uint rawTexture;
} pc;

#endif
