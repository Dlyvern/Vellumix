#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "bounced_light.glsl"
#include "constants.glsl"

layout(location = 0) out vec4 outLight;

layout(push_constant) uniform PushConstants
{
    ScreenRayData rays;
    uint inputTexture;
    float radiusShare;
} pc;

const uint k_sampleCount = 12u;
const float k_widestRadius = 32.0;
const float k_narrowestRadius = 4.0;
const float k_reach = 0.5;
const float k_calmShare = 0.35;
const float k_referenceHeight = 1080.0;
const float k_sharpness = 16.0;

float findRadius(ScreenRayData data, LitPoint point, ivec2 texel)
{
    float hitLength = loadPixel(data.lengthTexture, texel).r;
    float frames = max(loadPixel(data.newSurfaceTexture, texel).g, 1.0);
    float scale = float(data.size.y) / k_referenceHeight;
    float footprint = hitLength > 0.0 ? hitLength * k_reach / point.position.z * abs(data.projectionScale.y) * 0.5 * float(data.size.y) : k_widestRadius * scale;

    return clamp(footprint, k_narrowestRadius * scale, k_widestRadius * scale) * max(1.0 / sqrt(frames), k_calmShare);
}

void main()
{
    ScreenRayData data = pc.rays;
    ivec2 texel = ivec2(gl_FragCoord.xy);
    ivec2 size = workSize(data);
    vec4 sum = loadPixel(pc.inputTexture, texel);

    outLight = k_receivesNothing;

    if(sum.a < 0.0)
        return;

    LitPoint point = loadPoint(data, workPixel(data, texel));
    float radius = max(findRadius(data, point, texel) * pc.radiusShare / float(data.workStep), 1.0);
    float turn = chooseNoise(uvec2(texel) + pc.inputTexture, data.frame).y * 2.0 * k_pi;
    float weightSum = 1.0;

    for(uint index = 0u; index < k_sampleCount; ++index)
    {
        vec2 offset = spiralOffset(index, k_sampleCount, turn);
        ivec2 neighbour = texel + ivec2(round(offset * radius));

        if(any(lessThan(neighbour, ivec2(0))) || any(greaterThanEqual(neighbour, size)))
            continue;

        vec4 light = loadPixel(pc.inputTexture, neighbour);

        if(light.a < 0.0)
            continue;

        float weight = exp(-2.0 * dot(offset, offset)) * likeness(point, loadPoint(data, workPixel(data, neighbour)), k_sharpness);

        sum += light * weight;
        weightSum += weight;
    }

    outLight = sum / weightSum;
}
