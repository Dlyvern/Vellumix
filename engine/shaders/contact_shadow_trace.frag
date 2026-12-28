#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "contact_shadow_data.glsl"

layout(location = 0) out float outLit;

const float k_shortestPixels = 1.5;
const float k_fullPixels = 4.0;
const float k_fadeStart = 0.6;
const float k_nearShare = 0.99;
const float k_depthRounding = 1e-7;
const float k_thickness = 0.015;
const float k_flatShare = 0.1;
const float k_ownSurfaceTexels = 3.0;

vec2 screenPixel(ScreenRayData data, vec3 position)
{
    return (position.xy * data.projectionScale / position.z * 0.5 + 0.5) * vec2(data.size) + data.jitter;
}

float pixelSizeAt(ScreenRayData data, float range)
{
    return 2.0 * range / (abs(data.projectionScale.y) * float(data.size.y));
}

bool isInSunMap(ScreenRayData data, vec3 position)
{
    uint cascade = 0u;

    while(cascade < k_cascadeCount && position.z >= pc.shadows.cascadeSplits[cascade])
        ++cascade;

    if(cascade >= k_cascadeCount)
        return true;

    vec3 projected = (pc.shadows.cascadeMatrices[cascade] * vec4(pc.cameraPosition + toWorld(data, position), 1.0)).xyz;
    float resolution = 0.5 / pc.shadows.sunTexelSize;
    vec2 place = clamp((projected.xy * 0.5 + 0.5) * resolution, vec2(2.0), vec2(resolution - 2.0));
    vec2 corner = vec2(cascade & 1u, cascade >> 1u) * resolution;
    float nearest = 1.0;

    for(uint i = 0u; i < 4u; ++i)
    {
        vec2 offset = vec2(i & 1u, i >> 1u) * 2.0 - 1.0;
        vec4 depths = textureGather(sampler2D(textures[pc.shadows.sunTexture], samplers[k_samplerNearestClamp]), (corner + place + offset) * pc.shadows.sunTexelSize);
        nearest = min(nearest, min(min(depths.x, depths.y), min(depths.z, depths.w)));
    }

    return (nearest - projected.z) * pc.shadows.cascadeRanges[cascade] < k_ownSurfaceTexels * pc.shadows.cascadeTexelSizes[cascade];
}

bool castsShadow(ScreenRayData data, ivec2 texel, vec3 position, float depth, vec3 ray)
{
    return pc.shadows.sunTexture == k_noTexture || dot(surfaceNormal(data, texel, position, depth), ray) > 0.0 || isInSunMap(data, position);
}

float flatRangeChange(ScreenRayData data, ivec2 texel, float depth, ivec2 axis)
{
    float before = loadDepth(data, texel - axis);
    float after = loadDepth(data, texel + axis);

    if(abs(before + after - 2.0 * depth) > k_flatShare * abs(after - before))
        return 0.0;

    return abs(distanceFromDepth(data, after) - distanceFromDepth(data, before)) * 0.5;
}

void main()
{
    ScreenRayData data = pc.data;
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    float depth = loadDepth(data, pixel);
    outLit = 1.0;

    if(depth >= 1.0)
        return;

    vec3 position = cameraPosition(data, gl_FragCoord.xy, depth);
    vec3 normal = surfaceNormal(data, pixel, position, depth);
    vec3 ray = toCamera(data, data.sunDirection);

    if(dot(normal, ray) <= 0.0)
        return;

    float reach = pc.reach;

    if(ray.z < 0.0)
        reach = min(reach, (position.z - distanceFromDepth(data, 0.0)) * k_nearShare / -ray.z);

    vec3 finish = position + ray * reach;
    vec2 line = screenPixel(data, finish) - gl_FragCoord.xy;
    float pixels = max(abs(line.x), abs(line.y));

    if(pixels < k_shortestPixels)
        return;

    float pixelSize = pixelSizeAt(data, position.z);
    float slopeError = k_depthRounding * position.z * position.z / (abs(data.projectionDepth.y) * pixelSize);
    float strength = smoothstep(k_shortestPixels, k_fullPixels, pixels);
    uint steps = min(uint(ceil(pixels)), pc.stepCount);
    float thickness = max(k_thickness, max(reach / float(steps), pixelSize));
    float shift = (patternNumber(pixel) + 0.5) / 16.0;
    float stepShare = 1.0 / float(steps);
    ivec2 axis = ivec2(round(line / pixels));
    ivec2 size = data.size;
    uint depthTexture = data.depthTexture;
    vec2 projection = data.projectionDepth;
    vec2 viewScale = 2.0 / (vec2(size) * data.projectionScale);
    vec2 viewOffset = (1.0 + 2.0 * data.jitter / vec2(size)) / data.projectionScale - 0.5 * viewScale;
    float inverseStart = projection.y / position.z;
    float inverseLine = projection.y / finish.z - inverseStart;

    for(uint i = 0u; i < steps; ++i)
    {
        float share = (float(i) + shift) * stepShare;
        ivec2 texel = ivec2(floor(gl_FragCoord.xy + line * share));

        if(texel == pixel)
            continue;

        if(any(lessThan(texel, ivec2(0))) || any(greaterThanEqual(texel, size)))
            return;

        float foundDepth = loadPixel(depthTexture, texel).r;
        float foundInverse = foundDepth + projection.x;
        float rayInverse = inverseStart + inverseLine * share;

        if(abs(foundInverse) <= abs(rayInverse))
            continue;

        float foundRange = projection.y / foundInverse;
        float behind = projection.y / rayInverse - foundRange;

        if(behind >= reach)
            continue;

        vec3 found = vec3((vec2(texel) * viewScale - viewOffset) * foundRange, foundRange);
        vec3 toFound = found - position;

        if(dot(toFound, normal) < pixelSize + slopeError * length(toFound))
            continue;

        if(behind >= thickness && behind >= thickness + flatRangeChange(data, texel, foundDepth, axis) * pixels * stepShare)
            continue;

        if(!castsShadow(data, texel, found, foundDepth, ray))
            continue;

        float travelled = share * position.z / mix(finish.z, position.z, share);
        outLit = 1.0 - strength * (1.0 - smoothstep(k_fadeStart, 1.0, travelled));
        return;
    }
}
