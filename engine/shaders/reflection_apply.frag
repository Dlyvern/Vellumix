#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "haze.glsl"
#include "reflection_result.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    ReflectionData reflection;
    SkyData sky;
    ProbeData probes;
    uint softReflectionTexture;
    uint hasSky;
    uint hasProbes;
} pc;

void main()
{
    ReflectionData data = pc.reflection;
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec4 reflected = loadReflected(data, pixel);

    if(reflected.a <= 0.0)
        discard;

    vec3 change = reflected.rgb * loadPixel(data.mirrorTexture, pixel).rgb - reflected.a * loadPixel(pc.softReflectionTexture, pixel).rgb;

    if(pc.hasSky != 0u && pc.sky.aerialPerspective > 0.0)
        change *= 1.0 - findHaze(pc.sky, pc.probes, pc.hasProbes != 0u, gl_FragCoord.xy / vec2(data.size), loadPixel(data.depthTexture, pixel).r).opacity;

    outColor = vec4(change, 0.0);
}
