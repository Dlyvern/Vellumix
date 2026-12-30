#version 460
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"

layout(location = 0) in vec2 inUv;
layout(location = 1) in vec4 inColor;
layout(location = 2) in vec2 inLocal;
layout(location = 3) in flat vec4 inShape;
layout(location = 4) in flat uint inTexture;
layout(location = 5) in flat uint inTextureKind;

layout(location = 0) out vec4 outColor;

const float k_triangle = -2.0;
const uint k_fontTexture = 1u;
const uint k_imageTexture = 2u;
const uint k_inspectedTexture = 4u;
const uint k_inspectedNormal = 5u;
const uint k_allChannels = 0u;
const uint k_alphaChannel = 4u;

vec3 srgbToLinear(vec3 color)
{
    return mix(color / 12.92, pow((color + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), color));
}

vec4 readLevel(uint level, uint tiling)
{
    vec2 pixels = vec2(textureSize(sampler2D(textures[nonuniformEXT(inTexture)], samplers[k_samplerLinearClamp]), 0));
    vec2 across = dFdx(inUv) * pixels;
    vec2 down = dFdy(inUv) * pixels;
    float shownLevel = 0.5 * log2(max(max(dot(across, across), dot(down, down)), 0.000001));

    if(shownLevel > float(level))
        return textureLod(sampler2D(textures[nonuniformEXT(inTexture)], samplers[nonuniformEXT(tiling)]), inUv, shownLevel);

    vec2 levelPixels = vec2(textureSize(sampler2D(textures[nonuniformEXT(inTexture)], samplers[k_samplerLinearClamp]), int(level)));
    vec2 pixelCenter = (floor(inUv * levelPixels) + 0.5) / levelPixels;
    return textureLod(sampler2D(textures[nonuniformEXT(inTexture)], samplers[nonuniformEXT(tiling)]), pixelCenter, float(level));
}

vec3 inspect(uint kind, uint level, uint channel, uint tiling)
{
    vec4 color = readLevel(level, tiling);

    if(kind == k_inspectedNormal)
    {
        vec2 tilt = color.rg * 2.0 - 1.0;
        float height = sqrt(max(1.0 - dot(tilt, tilt), 0.0));
        color = vec4(srgbToLinear(vec3(color.rg, height * 0.5 + 0.5)), 1.0);
    }

    if(channel == k_allChannels)
        return color.rgb;

    return channel == k_alphaChannel ? srgbToLinear(color.aaa) : vec3(color[channel - 1u]);
}

float getDistance(vec2 point, vec2 halfSize, float radius)
{
    vec2 corner = abs(point) - halfSize + radius;
    return length(max(corner, 0.0)) + min(max(corner.x, corner.y), 0.0) - radius;
}

float getLineDistance(vec2 point, vec2 halfLine, float radius)
{
    float along = dot(point, halfLine) / max(dot(halfLine, halfLine), 0.0001);
    return length(point - halfLine * clamp(along, -1.0, 1.0)) - radius;
}

float getCross(vec2 a, vec2 b)
{
    return a.x * b.y - a.y * b.x;
}

float getEdgeDistance(vec2 point, vec2 from, vec2 to)
{
    return getLineDistance(point - (from + to) * 0.5, (to - from) * 0.5, 0.0);
}

float getTriangleDistance(vec2 point, vec2 a, vec2 b, vec2 c)
{
    float edge = min(getEdgeDistance(point, a, b), min(getEdgeDistance(point, b, c), getEdgeDistance(point, c, a)));
    vec3 sides = vec3(getCross(b - a, point - a), getCross(c - b, point - b), getCross(a - c, point - c)) * sign(getCross(b - a, c - a));
    return min(sides.x, min(sides.y, sides.z)) > 0.0 ? -edge : edge;
}

float getCoverage(float pixels)
{
    return clamp(0.5 - pixels, 0.0, 1.0);
}

void main()
{
    float pixelSize = max(fwidth(inLocal.x), 0.0001);

    uint kind = inTextureKind & 0xFFu;

    outColor = vec4(srgbToLinear(inColor.rgb), inColor.a);

    if(kind == k_fontTexture)
        outColor.a *= texture(sampler2D(textures[nonuniformEXT(inTexture)], samplers[k_samplerLinearClamp]), inUv).r;
    else if(kind == k_imageTexture)
        outColor *= texture(sampler2D(textures[nonuniformEXT(inTexture)], samplers[k_samplerLinearClamp]), inUv);
    else if(kind == k_inspectedTexture || kind == k_inspectedNormal)
        outColor.rgb *= inspect(kind, inTextureKind >> 8 & 0xFFu, inTextureKind >> 16 & 0xFFu, inTextureKind >> 24);

    if(inShape.w == k_triangle)
    {
        outColor.a *= getCoverage(getTriangleDistance(inLocal, inShape.xy, inUv, -inShape.xy - inUv) / pixelSize);
    }
    else if(inShape.w < 0.0)
    {
        outColor.a *= getCoverage(getLineDistance(inLocal, inShape.xy, inShape.z) / pixelSize);
    }
    else if(inShape.x > 0.0)
    {
        float edge = getDistance(inLocal, inShape.xy, inShape.z);
        outColor.a *= getCoverage(edge / pixelSize);

        if(inShape.w > 0.0)
            outColor.a *= 1.0 - getCoverage((edge + inShape.w) / pixelSize);
    }
}
