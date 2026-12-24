#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "clouds.glsl"
#include "ibl.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    SkyData sky;
} pc;

const int k_cloudSteps = 20;

void main()
{
    vec3 direction = octahedralDecode(octahedralWrap((gl_FragCoord.xy - 1.0) / k_iblBaseSize));

    vec3 luminance = sampleSkyView(pc.sky, direction);
    float ground = distanceToGround(pc.sky.cameraAltitude, direction.y);

    if(ground > 0.0)
    {
        luminance += groundLuminance(pc.sky, sampleSkyAmbient(pc.sky)) * pathTransmittance(pc.sky, pc.sky.cameraAltitude, direction.y, ground);
    }
    else
    {
        vec4 clouds = renderClouds(pc.sky, direction, luminance, k_cloudSteps, 0.5, false);
        luminance = luminance * clouds.a + clouds.rgb;
    }

    outColor = vec4(luminance, 1.0);
}
