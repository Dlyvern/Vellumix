#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "probe_ball.glsl"
#include "probes.glsl"

layout(location = 0) flat in uint inSlot;
layout(location = 1) in vec2 inPosition;

layout(location = 0) out vec4 outColor;

const vec3 k_waitingColor = vec3(0.02, 0.08, 0.6);
const vec3 k_insideWallColor = vec3(0.7, 0.01, 0.01);
const float k_maxColor = 65000.0;

void main()
{
    float radiusSquared = dot(inPosition, inPosition);

    if(radiusSquared > 1.0)
        discard;

    vec3 normal = pc.right * inPosition.x + pc.up * inPosition.y + cross(pc.right, pc.up) * sqrt(1.0 - radiusSquared);
    vec2 tile = probeTile(pc.probes, inSlot);
    vec3 color = sampleProbeIrradiance(pc.probes, tile, normal) / k_pi * pc.exposure;

    if(loadProbePlace(pc.probes, inSlot).fade <= 0.0)
        color = k_waitingColor;
    else if(sampleProbeDistance(pc.probes, tile, normal).x <= 0.0)
        color = k_insideWallColor;

    outColor = vec4(min(color, vec3(k_maxColor)), 1.0);
}
