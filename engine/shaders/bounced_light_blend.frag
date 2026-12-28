#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "bounced_light.glsl"
#include "screen_history.glsl"

layout(location = 0) out vec4 outHistory;
layout(location = 1) out vec2 outSurface;

layout(push_constant) uniform PushConstants
{
    ScreenRayData rays;
} pc;

const float k_leastShare = 0.05;
const float k_frames = 32.0;
const float k_spread = 2.0;
const float k_stillPixels = 0.25;
const float k_stillTrust = 0.5;
const int k_neighbourGap = 4;

struct History
{
    vec4 light;
    float frames;
};

History findHistory(ScreenRayData data, LitPoint point, vec2 before)
{
    History history = History(vec4(0.0), 0.0);
    ivec2 size = workSize(data);

    if(any(lessThan(before, vec2(0.0))) || any(greaterThan(before, vec2(size))))
        return history;

    ivec2 first = ivec2(floor(before - 0.5));
    vec2 part = before - 0.5 - vec2(first);
    float shareSum = 0.0;

    for(int index = 0; index < 4; ++index)
    {
        ivec2 corner = ivec2(index & 1, index >> 1);
        ivec2 texel = clamp(first + corner, ivec2(0), size - 1);
        vec2 shares = mix(1.0 - part, part, vec2(corner));
        vec2 old = loadPixel(data.oldSurfaceTexture, texel).rg;

        if(!wasOnPlane(data, point.position, point.normal, texel, old.x))
            continue;

        float share = shares.x * shares.y;
        vec4 light = loadPixel(data.oldHistoryTexture, texel);

        history.light += vec4(light.rgb * data.historyScale, light.a) * share;
        history.frames += old.y * share;
        shareSum += share;
    }

    if(shareSum < k_leastShare)
        return History(vec4(0.0), 0.0);

    history.light /= shareSum;
    history.frames /= shareSum;

    return history;
}

void main()
{
    ScreenRayData data = pc.rays;
    ivec2 texel = ivec2(gl_FragCoord.xy);
    ivec2 pixel = workPixel(data, texel);
    ivec2 last = workSize(data) - 1;
    LitPoint point = loadPoint(data, pixel);

    outHistory = k_receivesNothing;
    outSurface = vec2(0.0);

    if(!receivesLight(data, pixel, point.depth))
        return;

    int gap = k_neighbourGap * (data.rayStep / data.workStep);
    vec4 mean = vec4(0.0);
    vec4 meanSquare = vec4(0.0);
    float count = 0.0;

    for(int y = -1; y <= 1; ++y)
    {
        for(int x = -1; x <= 1; ++x)
        {
            ivec2 neighbour = clamp(texel + ivec2(x, y) * gap, ivec2(0), last);

            if(loadPixel(data.lengthTexture, neighbour).r < 0.0)
                continue;

            vec4 light = loadPixel(data.resultTexture, neighbour);

            mean += light;
            meanSquare += light * light;
            count += 1.0;
        }
    }

    mean /= max(count, 1.0);
    meanSquare /= max(count, 1.0);

    bool isKnown = loadPixel(data.lengthTexture, texel).r >= 0.0;
    vec4 current = isKnown ? loadPixel(data.resultTexture, texel) : mean;
    vec4 blended = current;
    float frames = 0.0;

    if(data.historyScale > 0.0)
    {
        vec2 motion = loadPixel(data.motionTexture, pixel).rg * vec2(data.size);
        History history = findHistory(data, point, toTexels(data, vec2(pixel) + 0.5 - motion));

        if(history.frames > 0.0)
        {
            float rayGap = float(data.rayStep / data.workStep);
            float still = 1.0 - clamp(length(motion) / k_stillPixels, 0.0, 1.0);
            vec4 spread = sqrt(max(meanSquare - mean * mean, vec4(0.0))) * k_spread;
            vec4 clipped = count > 0.0 ? clamp(history.light, mean - spread, mean + spread) : history.light;

            frames = min(history.frames, k_frames * rayGap * (1.0 + still) - 1.0);
            blended = mix(mix(clipped, history.light, still * k_stillTrust), current, count > 0.0 ? 1.0 / (frames + 1.0) : 0.0);
        }
    }

    outHistory = max(blended, vec4(0.0));
    outSurface = vec2(point.position.z, frames + 1.0);
}
