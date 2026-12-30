#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_samplerless_texture_functions : require

#include "bindless.glsl"
#include "taa.glsl"

layout(location = 0) out vec4 outHistory;

layout(push_constant) uniform PushConstants
{
    uint colorTexture;
    uint depthTexture;
    uint motionTexture;
    uint historyTexture;
    vec2 jitter;
    float historyScale;
    uint doubtTexture;
} pc;

const float k_maxFrames = 20.0;
const float k_fewestFrames = 4.0;
const float k_filterFalloff = 2.29;
const float k_allowedSpread = 1.25;
const float k_stillTrust = 0.5;
const float k_stillPixels = 0.25;

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    ivec2 lastPixel = textureSize(textures[pc.colorTexture], 0) - 1;
    vec2 size = vec2(lastPixel + 1);

    vec3 current = vec3(0.0);
    vec3 mean = vec3(0.0);
    vec3 meanSquare = vec3(0.0);
    vec3 lowest = vec3(1e9);
    vec3 highest = vec3(-1e9);
    float weightSum = 0.0;
    float coverage = 0.0;
    float closestDepth = 2.0;
    ivec2 closestPixel = pixel;

    for(int y = -1; y <= 1; ++y)
    {
        for(int x = -1; x <= 1; ++x)
        {
            ivec2 neighbour = clamp(pixel + ivec2(x, y), ivec2(0), lastPixel);
            vec4 texel = texelFetch(textures[pc.colorTexture], neighbour, 0);
            float depth = texelFetch(textures[pc.depthTexture], neighbour, 0).r;
            vec3 color = toYCoCg(compress(texel.rgb));

            vec2 offset = vec2(x, y) - pc.jitter;
            float weight = exp(-k_filterFalloff * dot(offset, offset));

            current += color * weight;
            weightSum += weight;
            mean += color;
            meanSquare += color * color;
            lowest = min(lowest, color);
            highest = max(highest, color);
            coverage = max(coverage, texel.a);

            if(depth < closestDepth)
            {
                closestDepth = depth;
                closestPixel = neighbour;
            }
        }
    }

    if(coverage <= 0.0)
    {
        outHistory = vec4(0.0);
        return;
    }

    current /= weightSum;
    mean /= 9.0;
    meanSquare /= 9.0;

    vec2 motion = texelFetch(textures[pc.motionTexture], closestPixel, 0).rg * size;
    vec2 before = gl_FragCoord.xy - motion;

    float frames = 0.0;
    vec3 blended = current;

    if(pc.historyScale > 0.0 && all(greaterThanEqual(before, vec2(0.0))) && all(lessThanEqual(before, size)))
    {
        vec4 history = sampleHistory(pc.historyTexture, pc.historyScale, before, size);
        vec3 spread = sqrt(max(meanSquare - mean * mean, vec3(0.0))) * k_allowedSpread;
        vec3 clipped = clipToBox(history.rgb, max(lowest, mean - spread), min(highest, mean + spread));
        float still = 1.0 - clamp(length(motion) / k_stillPixels, 0.0, 1.0);
        float mostFrames = k_maxFrames;

        if(pc.doubtTexture != k_noTexture)
        {
            float doubt = max(texelFetch(textures[pc.doubtTexture], pixel, 0).r, texelFetch(textures[pc.doubtTexture], closestPixel, 0).r);
            mostFrames = mix(k_maxFrames, k_fewestFrames, doubt);
            still *= 1.0 - doubt;
        }

        frames = min(round(history.a * k_maxFrames), mostFrames - 1.0);
        blended = mix(mix(clipped, history.rgb, still * k_stillTrust), current, 1.0 / (frames + 1.0));
    }

    outHistory = vec4(min(expand(fromYCoCg(blended)), vec3(k_maxColor)), (frames + 1.0) / k_maxFrames);
}
