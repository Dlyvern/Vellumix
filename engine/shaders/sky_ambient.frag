#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "atmosphere.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    SkyData sky;
} pc;

const int k_rings = 8;
const int k_sectors = 8;

void main()
{
    vec3 sum = vec3(0.0);

    for(int i = 0; i < k_rings; ++i)
    {
        float cosZenith = sqrt(1.0 - (float(i) + 0.5) / float(k_rings));

        for(int j = 0; j < k_sectors; ++j)
            sum += sampleSkyView(pc.sky, cosZenith, k_pi * (float(j) + 0.5) / float(k_sectors));
    }

    outColor = vec4(sum / float(k_rings * k_sectors), 1.0);
}
