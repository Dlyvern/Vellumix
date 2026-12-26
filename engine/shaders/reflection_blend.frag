#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "reflection_data.glsl"
#include "taa.glsl"

layout(location = 0) out vec4 outHistory;
layout(location = 1) out vec2 outSurface;

layout(push_constant) uniform PushConstants
{
    ReflectionData reflection;
} pc;

const float k_planeTolerance = 0.02;
const float k_leastShare = 0.05;
const float k_mirrorFrames = 8.0;
const float k_roughFrames = 32.0;
const float k_mirrorSpread = 1.25;
const float k_roughSpread = 2.0;
const float k_stillPixels = 0.25;
const float k_stillTrust = 0.5;

struct History
{
    bool valid;
    vec4 color;
    float frames;
};

vec2 toTexels(ReflectionData data, vec2 position)
{
    return (position - 0.5) / float(data.workStep) + 0.5;
}

bool isSameSurface(ReflectionData data, MirrorSurface surface, ivec2 texel, float range)
{
    if(range <= 0.0)
        return false;

    vec2 ndc = (vec2(workPixel(data, texel)) + 0.5) / vec2(data.size) * 2.0 - 1.0;
    vec3 position = (data.cameraFromPrevious * vec4(ndc * range / data.projectionScale, range, 1.0)).xyz;

    return abs(dot(surface.normal, position - surface.position)) < k_planeTolerance * surface.position.z;
}

History findHistory(ReflectionData data, MirrorSurface surface, vec2 before)
{
    History history = History(false, vec4(0.0), 0.0);
    ivec2 size = workSize(data);

    if(any(lessThan(before, vec2(0.0))) || any(greaterThan(before, vec2(size))))
        return history;

    ivec2 first = ivec2(floor(before - 0.5));
    vec2 part = before - 0.5 - vec2(first);
    float shareSum = 0.0;
    bool complete = true;

    for(int index = 0; index < 4; ++index)
    {
        ivec2 corner = ivec2(index & 1, index >> 1);
        ivec2 texel = clamp(first + corner, ivec2(0), size - 1);
        vec2 shares = mix(1.0 - part, part, vec2(corner));
        vec2 old = loadPixel(data.oldSurfaceTexture, texel).rg;

        if(!isSameSurface(data, surface, texel, old.x))
        {
            complete = false;
            continue;
        }

        float share = shares.x * shares.y;
        vec4 color = loadPixel(data.oldHistoryTexture, texel);

        history.color += vec4(toYCoCg(compress(color.rgb * data.historyScale)), color.a) * share;
        history.frames += old.y * share;
        shareSum += share;
    }

    if(shareSum < k_leastShare)
        return history;

    history.valid = true;
    history.color = complete ? sampleHistory(data.oldHistoryTexture, data.historyScale, before, vec2(size)) : history.color / shareSum;
    history.frames /= shareSum;

    return history;
}

vec2 followReflection(ReflectionData data, MirrorSurface surface, float hitLength)
{
    float polish = 1.0 - surface.roughness;
    float share = polish * (sqrt(polish) + surface.roughness);
    vec4 before = data.previousFromCamera * vec4(surface.position - surface.view * hitLength * share, 1.0);

    if(before.w <= 0.0)
        return vec2(-1.0);

    return toTexels(data, (before.xy / before.w * 0.5 + 0.5) * vec2(data.size) + data.jitter);
}

void main()
{
    ReflectionData data = pc.reflection;
    ivec2 texel = ivec2(gl_FragCoord.xy);
    ivec2 pixel = workPixel(data, texel);
    ivec2 last = workSize(data) - 1;
    int rayGap = data.rayStep / data.workStep;
    MirrorSurface surface = loadSurface(data, pixel);

    outHistory = vec4(0.0);
    outSurface = vec2(0.0);

    if(!surface.reflects)
        return;

    vec4 current = vec4(0.0);
    vec4 mean = vec4(0.0);
    vec4 meanSquare = vec4(0.0);
    float count = 0.0;

    for(int y = -1; y <= 1; ++y)
    {
        for(int x = -1; x <= 1; ++x)
        {
            ivec2 neighbour = clamp(texel + ivec2(x, y) * rayGap, ivec2(0), last);

            if(loadPixel(data.lengthTexture, neighbour).r < 0.0)
                continue;

            vec4 found = loadPixel(data.reflectedTexture, neighbour);
            vec4 color = vec4(toYCoCg(compress(found.rgb)), found.a);

            if(x == 0 && y == 0)
                current = color;

            mean += color;
            meanSquare += color * color;
            count += 1.0;
        }
    }

    float hitLength = loadPixel(data.lengthTexture, texel).r;

    mean /= max(count, 1.0);
    meanSquare /= max(count, 1.0);

    if(hitLength < 0.0)
        current = mean;

    float frames = 0.0;
    vec4 blended = current;

    if(data.historyScale > 0.0)
    {
        vec2 motion = loadPixel(data.motionTexture, pixel).rg * vec2(data.size);
        History history = findHistory(data, surface, toTexels(data, vec2(pixel) + 0.5 - motion));

        if(hitLength > 0.0)
        {
            History reflected = findHistory(data, surface, followReflection(data, surface, hitLength));

            if(reflected.valid && (!history.valid || distance(reflected.color, mean) < distance(history.color, mean)))
                history = reflected;
        }

        if(history.valid && count <= 0.0)
        {
            frames = history.frames - 1.0;
            blended = history.color;
        }
        else if(history.valid)
        {
            float softness = sqrt(surface.softness);
            vec4 spread = sqrt(max(meanSquare - mean * mean, vec4(0.0))) * mix(k_mirrorSpread, k_roughSpread, softness);
            vec4 clipped = vec4(clipToBox(history.color.rgb, mean.rgb - spread.rgb, mean.rgb + spread.rgb), clamp(history.color.a, mean.a - spread.a, mean.a + spread.a));

            float still = 1.0 - clamp(length(motion) / k_stillPixels, 0.0, 1.0);

            frames = min(history.frames, mix(k_mirrorFrames, k_roughFrames, softness) * float(rayGap) * (1.0 + still) - 1.0);
            blended = mix(mix(clipped, history.color, still * k_stillTrust), current, 1.0 / (frames + 1.0));
        }
    }

    outHistory = vec4(min(expand(fromYCoCg(blended.rgb)), vec3(k_maxColor)), clamp(blended.a, 0.0, 1.0));
    outSurface = vec2(surface.position.z, frames + 1.0);
}
