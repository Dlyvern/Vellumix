#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "reflection_result.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    ScreenRayData reflection;
    uint softReflectionTexture;
    uint hazeTexture;
} pc;

void main()
{
    ScreenRayData data = pc.reflection;
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec4 reflected = loadReflected(data, pixel);

    if(reflected.a <= 0.0)
        discard;

    vec3 change = reflected.rgb * loadMirrorShare(data, pixel) -reflected.a * loadPixel(pc.softReflectionTexture, pixel).rgb;

    if(pc.hazeTexture != k_noTexture)
        change *= 1.0 - loadPixel(pc.hazeTexture, pixel).r;

    outColor = vec4(change, 0.0);
}
