#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "constants.glsl"
#include "reflection_data.glsl"
#include "taa.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    ReflectionData reflection;
} pc;

const uint k_sampleCount = 12u;
const float k_widestRadius = 16.0;
const float k_smallestRadius = 0.75;
const float k_referenceHeight = 1080.0;
const float k_planeTolerance = 0.01;
const float k_mirrorSharpness = 256.0;
const float k_roughSharpness = 32.0;
const float k_roughnessFalloff = 20.0;
const float k_fadeStart = 0.8;

float findRadius(ReflectionData data, MirrorSurface surface, float hitLength, float frames)
{
    float range = hitLength > 0.0 ? hitLength : surface.position.z;
    float footprint = range * surface.alpha / surface.position.z * abs(data.projectionScale.y) * 0.25 * float(data.size.y);

    return min(footprint, k_widestRadius * float(data.size.y) / k_referenceHeight) / sqrt(max(frames, 1.0));
}

void main()
{
    ReflectionData data = pc.reflection;
    ivec2 texel = ivec2(gl_FragCoord.xy);
    ivec2 size = workSize(data);
    MirrorSurface surface = loadSurface(data, workPixel(data, texel));

    outColor = vec4(0.0);

    if(!surface.reflects)
        return;

    vec4 center = loadPixel(data.newHistoryTexture, texel);
    float fade = data.maxRoughness < 1.0 ? 1.0 - smoothstep(k_fadeStart, 1.0, surface.roughness / data.maxRoughness) : 1.0;
    float radius = findRadius(data, surface, loadPixel(data.lengthTexture, texel).r, loadPixel(data.newSurfaceTexture, texel).g) / float(data.workStep);

    if(radius < k_smallestRadius)
    {
        outColor = center * fade;
        return;
    }

    float turn = chooseNoise(uvec2(texel + data.size), data.frame).y * 2.0 * k_pi;
    float sharpness = mix(k_mirrorSharpness, k_roughSharpness, surface.softness);
    vec4 sum = vec4(compress(center.rgb), center.a);
    float weightSum = 1.0;

    for(uint index = 0u; index < k_sampleCount; ++index)
    {
        vec2 offset = spiralOffset(index, k_sampleCount, turn);
        ivec2 neighbour = texel + ivec2(round(offset * radius));

        if(any(lessThan(neighbour, ivec2(0))) || any(greaterThanEqual(neighbour, size)))
            continue;

        MirrorSurface other = loadSurface(data, workPixel(data, neighbour));

        if(!other.reflects)
            continue;

        float away = dot(surface.normal, other.position - surface.position) / (k_planeTolerance * surface.position.z);
        float weight = exp(-2.0 * dot(offset, offset) - away * away - k_roughnessFalloff * abs(other.roughness - surface.roughness));
        weight *= pow(clamp(dot(surface.normal, other.normal), 0.0, 1.0), sharpness);

        vec4 color = loadPixel(data.newHistoryTexture, neighbour);
        sum += vec4(compress(color.rgb), color.a) * weight;
        weightSum += weight;
    }

    sum /= weightSum;
    outColor = vec4(min(expand(sum.rgb), vec3(k_maxColor)), sum.a) * fade;
}
