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
} pc;

const float k_maxFrames = 20.0;
const float k_filterFalloff = 2.29;
const float k_allowedSpread = 1.25;
const float k_stillTrust = 0.5;
const float k_stillPixels = 0.25;

vec3 toYCoCg(vec3 color)
{
    return vec3(dot(color, vec3(0.25, 0.5, 0.25)), dot(color, vec3(0.5, 0.0, -0.5)), dot(color, vec3(-0.25, 0.5, -0.25)));
}

vec3 fromYCoCg(vec3 color)
{
    float base = color.x - color.z;
    return vec3(base + color.y, color.x + color.z, base - color.y);
}

vec4 readHistory(vec2 uv)
{
    vec4 history = textureLod(sampler2D(textures[pc.historyTexture], samplers[k_samplerLinearClamp]), uv, 0.0);
    return vec4(toYCoCg(compress(history.rgb * pc.historyScale)), history.a);
}

vec4 sampleHistory(vec2 position, vec2 size)
{
    vec2 center = floor(position - 0.5) + 0.5;
    vec2 f = position - center;

    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2;

    vec2 before = (center - 1.0) / size;
    vec2 middle = (center + w2 / w12) / size;
    vec2 after = (center + 2.0) / size;

    vec4 middleSample = readHistory(middle);

    vec3 sum = middleSample.rgb * (w12.x * w12.y);
    sum += readHistory(vec2(middle.x, before.y)).rgb * (w12.x * w0.y);
    sum += readHistory(vec2(before.x, middle.y)).rgb * (w0.x * w12.y);
    sum += readHistory(vec2(after.x, middle.y)).rgb * (w3.x * w12.y);
    sum += readHistory(vec2(middle.x, after.y)).rgb * (w12.x * w3.y);

    float weight = w12.x * w12.y + w12.x * w0.y + w0.x * w12.y + w3.x * w12.y + w12.x * w3.y;

    return vec4(sum / weight, middleSample.a);
}

vec3 clipToBox(vec3 color, vec3 lowest, vec3 highest)
{
    vec3 center = 0.5 * (lowest + highest);
    vec3 extent = 0.5 * (highest - lowest) + 1e-5;
    vec3 offset = color - center;
    float outside = maxComponent(abs(offset / extent));

    return outside > 1.0 ? center + offset / outside : color;
}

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
        vec4 history = sampleHistory(before, size);
        vec3 spread = sqrt(max(meanSquare - mean * mean, vec3(0.0))) * k_allowedSpread;
        vec3 clipped = clipToBox(history.rgb, max(lowest, mean - spread), min(highest, mean + spread));
        float still = 1.0 - clamp(length(motion) / k_stillPixels, 0.0, 1.0);

        frames = min(round(history.a * k_maxFrames), k_maxFrames - 1.0);
        blended = mix(mix(clipped, history.rgb, still * k_stillTrust), current, 1.0 / (frames + 1.0));
    }

    outHistory = vec4(min(expand(fromYCoCg(blended)), vec3(k_maxColor)), (frames + 1.0) / k_maxFrames);
}
