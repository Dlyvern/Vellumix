#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "clouds.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    SkyData sky;
} pc;

const float k_reprojectionDistance = 4000.0;

float interleavedGradientNoise(vec2 position)
{
    return fract(52.9829189 * fract(dot(position, vec2(0.06711056, 0.00583715))));
}

void main()
{
    vec2 uv = gl_FragCoord.xy / pc.sky.cloudExtent;
    vec3 direction = cameraDirection(pc.sky, uv);

    float jitter = fract(interleavedGradientNoise(gl_FragCoord.xy) + 0.61803399 * float(pc.sky.frameIndex % 256u));
    vec4 clouds = renderClouds(pc.sky, direction, sampleSkyView(pc.sky, direction), int(pc.sky.cloudSteps), jitter, true);

    if(pc.sky.historyWeight > 0.0)
    {
        vec4 previous = pc.sky.previousViewProjection * vec4(pc.sky.cameraPosition + direction * k_reprojectionDistance, 1.0);
        vec2 previousUv = previous.xy / previous.w * 0.5 + 0.5;

        if(previous.w > 0.0 && all(greaterThanEqual(previousUv, vec2(0.0))) && all(lessThanEqual(previousUv, vec2(1.0))))
        {
            vec4 history = textureLod(sampler2D(textures[pc.sky.cloudHistoryTexture], samplers[k_samplerLinearClamp]), previousUv, 0.0);
            clouds = mix(clouds, history, pc.sky.historyWeight);
        }
    }

    outColor = clouds;
}
