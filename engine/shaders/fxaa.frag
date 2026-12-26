#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    uint inputTexture;
} pc;

const float k_edgeContrast = 0.125;
const float k_darkEdgeContrast = 0.0312;
const float k_smallDetailStrength = 0.75;
const int k_searchSteps = 12;
const float k_stepPixels[k_searchSteps] = float[](1.0, 1.0, 1.0, 1.0, 1.0, 1.5, 2.0, 2.0, 2.0, 2.0, 4.0, 8.0);

vec4 loadPicture(vec2 uv)
{
    return textureLod(sampler2D(textures[pc.inputTexture], samplers[k_samplerLinearClamp]), uv, 0.0);
}

float loadLuma(vec2 uv)
{
    return loadPicture(uv).a;
}

void main()
{
    vec2 texel = 1.0 / vec2(textureSize(sampler2D(textures[pc.inputTexture], samplers[k_samplerLinearClamp]), 0));
    vec2 uv = gl_FragCoord.xy * texel;
    vec4 centre = loadPicture(uv);
    float luma = centre.a;

    float up = loadLuma(uv + vec2(0.0, -1.0) * texel);
    float down = loadLuma(uv + vec2(0.0, 1.0) * texel);
    float left = loadLuma(uv + vec2(-1.0, 0.0) * texel);
    float right = loadLuma(uv + vec2(1.0, 0.0) * texel);

    float brightest = max(luma, max(max(up, down), max(left, right)));
    float darkest = min(luma, min(min(up, down), min(left, right)));
    float contrast = brightest - darkest;

    if(contrast < max(k_darkEdgeContrast, brightest * k_edgeContrast))
    {
        outColor = vec4(centre.rgb, 1.0);
        return;
    }

    float upLeft = loadLuma(uv + vec2(-1.0, -1.0) * texel);
    float upRight = loadLuma(uv + vec2(1.0, -1.0) * texel);
    float downLeft = loadLuma(uv + vec2(-1.0, 1.0) * texel);
    float downRight = loadLuma(uv + vec2(1.0, 1.0) * texel);

    float horizontal = abs(upLeft + downLeft - 2.0 * left) + 2.0 * abs(up + down - 2.0 * luma) + abs(upRight + downRight - 2.0 * right);
    float vertical = abs(upLeft + upRight - 2.0 * up) + 2.0 * abs(left + right - 2.0 * luma) + abs(downLeft + downRight - 2.0 * down);
    bool isHorizontal = horizontal >= vertical;

    vec2 along = isHorizontal ? vec2(texel.x, 0.0) : vec2(0.0, texel.y);
    vec2 across = isHorizontal ? vec2(0.0, texel.y) : vec2(texel.x, 0.0);
    float before = isHorizontal ? up : left;
    float after = isHorizontal ? down : right;
    bool edgeIsBefore = abs(before - luma) >= abs(after - luma);

    if(edgeIsBefore)
        across = -across;

    float otherSide = edgeIsBefore ? before : after;
    float edgeLuma = 0.5 * (luma + otherSide);
    float endContrast = 0.25 * abs(otherSide - luma);

    vec2 first = uv + across * 0.5;
    vec2 second = first;
    float firstDelta = 0.0;
    float secondDelta = 0.0;
    float firstPixels = 0.0;
    float secondPixels = 0.0;
    bool firstDone = false;
    bool secondDone = false;

    for(int i = 0; i < k_searchSteps && !(firstDone && secondDone); ++i)
    {
        if(!firstDone)
        {
            first -= along * k_stepPixels[i];
            firstPixels += k_stepPixels[i];
            firstDelta = loadLuma(first) - edgeLuma;
            firstDone = abs(firstDelta) >= endContrast;
        }

        if(!secondDone)
        {
            second += along * k_stepPixels[i];
            secondPixels += k_stepPixels[i];
            secondDelta = loadLuma(second) - edgeLuma;
            secondDone = abs(secondDelta) >= endContrast;
        }
    }

    float nearestPixels = min(firstPixels, secondPixels);
    float endDelta = firstPixels < secondPixels ? firstDelta : secondDelta;
    bool isStair = (endDelta < 0.0) != (luma < edgeLuma);
    float edgeShift = isStair ? 0.5 - nearestPixels / (firstPixels + secondPixels) : 0.0;

    float average = (2.0 * (up + down + left + right) + upLeft + upRight + downLeft + downRight) / 12.0;
    float detail = smoothstep(0.0, 1.0, clamp(abs(average - luma) / contrast, 0.0, 1.0));
    float detailShift = detail * detail * k_smallDetailStrength;

    outColor = vec4(loadPicture(uv + across * max(edgeShift, detailShift)).rgb, 1.0);
}
