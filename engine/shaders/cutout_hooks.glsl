#ifndef VLX_CUTOUT_HOOKS_GLSL
#define VLX_CUTOUT_HOOKS_GLSL

#include "tiled_texture.glsl"

#define VLX_ONLY_CUT_OUT

vec4 sampleMaterialTexture(uint index, vec2 uv, float repeat)
{
    return sampleTiled(index, uv);
}

float findBrightestGlow()
{
    return 0.0;
}

float findUvStep(vec2 uv)
{
    return max(length(dFdx(uv)), length(dFdy(uv)));
}

#include "material_inputs.glsl"
#include "cutout.glsl"

#endif
