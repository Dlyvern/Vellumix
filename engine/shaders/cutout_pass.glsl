#ifndef VLX_CUTOUT_PASS_GLSL
#define VLX_CUTOUT_PASS_GLSL

#include "material_data.glsl"

layout(push_constant) uniform PushConstants
{
    layout(offset = 72) Materials materials;
    layout(offset = 104) uvec2 boxValues;
    layout(offset = 112) vec3 viewer;
    float materialTime;
} pc;

#ifdef VLX_CUSTOM_MATERIAL

uvec2 findBoxValues()
{
    return pc.boxValues;
}

float findMaterialTime()
{
    return pc.materialTime;
}

float findFacing()
{
    return abs(dot(normalize(inNormal), normalize(pc.viewer - inWorldPosition)));
}

#include "cutout_hooks.glsl"

#endif

#include "cutout.glsl"

#endif
