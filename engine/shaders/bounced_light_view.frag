#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "bounced_light.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    ScreenRayData rays;
} pc;

void main()
{
    outColor = vec4(loadBounced(pc.rays, ivec2(gl_FragCoord.xy)).rgb, 1.0);
}
