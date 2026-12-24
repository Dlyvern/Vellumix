#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "clouds.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    SkyData sky;
    vec2 origin;
    float size;
    float resolution;
} pc;

const int k_steps = 12;
const float k_minSunHeight = 0.04;

void main()
{
    vec2 ground = (pc.origin + (gl_FragCoord.xy / pc.resolution - 0.5) * pc.size) * 0.001;
    vec3 sun = pc.sky.sunDirection;
    float slope = max(sun.y, k_minSunHeight);
    float opticalDepth = 0.0;

    if(pc.sky.cloudCoverage > 0.0)
    {
        float thickness = pc.sky.cloudTop - pc.sky.cloudBottom;
        float stepLength = thickness / (float(k_steps) * slope);

        for(int i = 0; i < k_steps; ++i)
        {
            float height = pc.sky.cloudBottom + (float(i) + 0.5) / float(k_steps) * thickness;
            float range = height / slope;

            opticalDepth += cloudDensity(pc.sky, vec3(ground.x + sun.x * range, height, ground.y + sun.z * range), false) * stepLength;
        }

        opticalDepth *= k_cloudExtinction;
    }

    if(pc.sky.cirrusAmount > 0.0)
        opticalDepth += cirrusOpticalDepth(pc.sky, ground + sun.xz * (k_cirrusAltitude / slope), slope);

    outColor = vec4(vec3(exp(-opticalDepth)), 1.0);
}
