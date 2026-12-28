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
const float k_leastHistory = 0.05;
const float k_hiddenMargin = 8.0;
const vec4 k_hidden = vec4(0.0, 0.0, 0.0, -1.0);

float interleavedGradientNoise(vec2 position)
{
    return fract(52.9829189 * fract(dot(position, vec2(0.06711056, 0.00583715))));
}

bool seesSky(vec2 uv)
{
    vec4 depths = textureGather(sampler2D(textures[pc.sky.depthTexture], samplers[k_samplerNearestClamp]), uv);
    return any(greaterThanEqual(depths, vec4(1.0)));
}

bool isNearSky(vec2 uv)
{
    for(int y = -1; y <= 1; ++y)
    {
        for(int x = -1; x <= 1; ++x)
        {
            vec2 offset = vec2(x, y) / pc.sky.cloudExtent;

            if(seesSky(uv + offset) || seesSky(uv + offset * k_hiddenMargin))
                return true;
        }
    }

    return false;
}

vec4 blendHistory(vec4 clouds, vec2 uv)
{
    vec2 place = uv * pc.sky.cloudExtent - 0.5;
    ivec2 first = ivec2(floor(place));
    ivec2 last = ivec2(pc.sky.cloudExtent) - 1;
    vec2 part = place - vec2(first);
    vec4 sum = vec4(0.0);
    float known = 0.0;

    for(int index = 0; index < 4; ++index)
    {
        ivec2 corner = ivec2(index & 1, index >> 1);
        vec4 history = texelFetch(sampler2D(textures[pc.sky.cloudHistoryTexture], samplers[k_samplerNearestClamp]), clamp(first + corner, ivec2(0), last), 0);

        if(history.a < 0.0)
            continue;

        vec2 shares = mix(1.0 - part, part, vec2(corner));
        float share = shares.x * shares.y;

        sum += history * share;
        known += share;
    }

    return known > k_leastHistory ? mix(clouds, sum / known, pc.sky.historyWeight) : clouds;
}

void main()
{
    vec2 uv = gl_FragCoord.xy / pc.sky.cloudExtent;

    if(!isNearSky(uv))
    {
        outColor = k_hidden;
        return;
    }

    vec3 direction = cameraDirection(pc.sky, uv);

    float jitter = fract(interleavedGradientNoise(gl_FragCoord.xy) + 0.61803399 * float(pc.sky.frameIndex % 256u));
    vec4 clouds = renderClouds(pc.sky, direction, sampleSkyView(pc.sky, direction), int(pc.sky.cloudSteps), jitter, true);

    if(pc.sky.historyWeight > 0.0)
    {
        vec4 previous = pc.sky.previousViewProjection * vec4(pc.sky.cameraPosition + direction * k_reprojectionDistance, 1.0);
        vec2 previousUv = previous.xy / previous.w * 0.5 + 0.5;

        if(previous.w > 0.0 && all(greaterThanEqual(previousUv, vec2(0.0))) && all(lessThanEqual(previousUv, vec2(1.0))))
            clouds = blendHistory(clouds, previousUv);
    }

    outColor = clouds;
}
