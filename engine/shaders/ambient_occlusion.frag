#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "ambient_occlusion.glsl"
#include "constants.glsl"

layout(location = 0) out vec4 outOcclusion;

layout(push_constant) uniform PushConstants
{
    OcclusionData occlusion;
} pc;

const float k_goldenRatio = 0.6180339887;
const float k_closestPixels = 1.3;
const float k_sharpestPixels = 7.0;
const float k_fadeStartPixels = 2.0;
const float k_fadeEndPixels = 6.0;

struct Search
{
    PixelToView toView;
    vec2 size;
    float radius;
    float falloffScale;
    vec3 position;
    vec3 view;
};

float raiseHorizon(Search search, vec2 target, uint level, float lowest, float horizon)
{
    if(any(lessThan(target, vec2(0.0))) || any(greaterThanEqual(target, search.size)))
        return horizon;

    ivec2 texel = ivec2(target) >> int(level);
    vec2 centre = (vec2(texel) + 0.5) * float(1u << level);
    vec3 toSample = viewPosition(search.toView, centre, loadDepth(pc.occlusion, level, texel)) - search.position;

    float squaredRange = max(dot(toSample, toSample), 1e-10);
    float inverseRange = inversesqrt(squaredRange);
    float weight = clamp((search.radius - squaredRange * inverseRange) * search.falloffScale, 0.0, 1.0);

    return max(horizon, mix(lowest, dot(toSample, search.view) * inverseRange, weight));
}

void main()
{
    OcclusionData data = pc.occlusion;
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    float depth = loadDepth(data, 0u, pixel);
    vec2 size = vec2(data.size);
    float radius = data.radius;
    vec2 reach = 0.5 * radius * size * data.projectionScale / depth;
    float reachPixels = length(reach) * sqrt(0.5);
    float fade = smoothstep(k_fadeStartPixels, k_fadeEndPixels, reachPixels);

    if(depth >= data.farthest || fade <= 0.0)
    {
        outOcclusion = vec4(encodeTilt(vec3(0.0)), 1.0 / k_rawOpennessRange);
        return;
    }

    PixelToView toView = pixelToView(data);
    vec3 position = viewPosition(toView, gl_FragCoord.xy, depth);
    vec3 normal = viewNormal(data, toView, pixel, position);
    vec3 view = normalize(-position);
    Search search = Search(toView, size, radius, 1.0 / (radius * k_occlusionFalloff), position, view);

    float turn = float((((pixel.x + pixel.y) & 3) << 2) + (pixel.x & 3)) / 16.0;
    float shift = float((pixel.y - pixel.x) & 3) / 4.0;
    float openness = 0.0;
    vec3 open = vec3(0.0);

    uint sliceCount = data.sliceCount;
    uint stepCount = data.stepCount;
    float closestShare = k_closestPixels / reachPixels;
    float stepShare = 1.0 / float(stepCount);

    for(uint slice = 0u; slice < sliceCount; ++slice)
    {
        float angle = (float(slice) + turn) * k_pi / float(sliceCount);
        vec2 direction = vec2(cos(angle), sin(angle));

        vec3 tangent = normalize(vec3(direction, 0.0) - view * dot(vec3(direction, 0.0), view));
        vec3 axis = cross(tangent, view);
        vec3 projected = normal - axis * dot(normal, axis);
        float projectedLength = length(projected);
        float cosNormal = clamp(dot(projected, view) / max(projectedLength, 1e-4), 0.0, 1.0);
        float normalAngle = sign(dot(projected, tangent)) * acos(cosNormal);
        float sinNormal = sin(normalAngle);

        vec2 lowest = vec2(-sinNormal, sinNormal);
        vec2 horizons = lowest;

        vec2 sliceReach = direction * reach;
        float levelScale = length(sliceReach) / k_sharpestPixels;

        for(uint stepIndex = 0u; stepIndex < stepCount; ++stepIndex)
        {
            float jitter = fract(shift + float(slice + stepIndex * sliceCount) * k_goldenRatio);
            float share = (float(stepIndex) + jitter) * stepShare;
            share = share * share + closestShare;

            vec2 offset = sliceReach * share;
            uint level = uint(clamp(log2(share * levelScale), 0.0, float(k_occlusionLevels - 1u)));

            horizons.x = raiseHorizon(search, gl_FragCoord.xy + offset, level, lowest.x, horizons.x);
            horizons.y = raiseHorizon(search, gl_FragCoord.xy - offset, level, lowest.y, horizons.y);
        }

        float front = acos(clamp(horizons.x, -1.0, 1.0));
        float back = -acos(clamp(horizons.y, -1.0, 1.0));

        float arcs = 2.0 * cosNormal + 2.0 * (front + back) * sinNormal - cos(2.0 * front - normalAngle) - cos(2.0 * back - normalAngle);
        openness += projectedLength * arcs * 0.25;

        float sideways = 6.0 * (sin(back - normalAngle) + sin(front - normalAngle)) - sin(3.0 * back - normalAngle) - sin(3.0 * front - normalAngle)
            + 16.0 * sinNormal - 3.0 * (sin(back + normalAngle) + sin(front + normalAngle));
        float towards = 8.0 * cosNormal - cos(3.0 * back - normalAngle) - cos(3.0 * front - normalAngle) - 3.0 * (cos(back + normalAngle) + cos(front + normalAngle));

        open += (tangent * sideways + view * towards) * projectedLength;
    }

    openness = mix(1.0, openness / float(sliceCount), fade);

    float openLength = length(open);
    vec3 tilt = openLength > 1e-4 ? (open / openLength - normal) * fade : vec3(0.0);
    vec3 worldTilt = data.cameraRight * tilt.x + data.cameraUp * tilt.y + data.cameraForward * tilt.z;

    outOcclusion = vec4(encodeTilt(worldTilt), openness / k_rawOpennessRange);
}
