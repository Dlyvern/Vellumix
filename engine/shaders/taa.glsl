#ifndef VLX_TAA_GLSL
#define VLX_TAA_GLSL

#include "bindless.glsl"

const float k_maxColor = 65000.0;

float maxComponent(vec3 value)
{
    return max(value.r, max(value.g, value.b));
}

vec3 compress(vec3 color)
{
    color = min(max(color, vec3(0.0)), vec3(k_maxColor));
    return color / (1.0 + maxComponent(color));
}

vec3 expand(vec3 color)
{
    color = max(color, vec3(0.0));
    return color / max(1.0 - maxComponent(color), 1.0 / k_maxColor);
}

vec3 toYCoCg(vec3 color)
{
    return vec3(dot(color, vec3(0.25, 0.5, 0.25)), dot(color, vec3(0.5, 0.0, -0.5)), dot(color, vec3(-0.25, 0.5, -0.25)));
}

vec3 fromYCoCg(vec3 color)
{
    float base = color.x - color.z;
    return vec3(base + color.y, color.x + color.z, base - color.y);
}

vec3 clipToBox(vec3 color, vec3 lowest, vec3 highest)
{
    vec3 center = 0.5 * (lowest + highest);
    vec3 extent = 0.5 * (highest - lowest) + 1e-5;
    vec3 offset = color - center;
    float outside = maxComponent(abs(offset / extent));

    return outside > 1.0 ? center + offset / outside : color;
}

vec4 readHistory(uint index, float scale, vec2 uv)
{
    vec4 history = textureLod(sampler2D(textures[index], samplers[k_samplerLinearClamp]), uv, 0.0);
    return vec4(toYCoCg(compress(history.rgb * scale)), history.a);
}

vec4 sampleHistory(uint index, float scale, vec2 position, vec2 size)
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

    vec4 middleSample = readHistory(index, scale, middle);

    vec3 sum = middleSample.rgb * (w12.x * w12.y);
    sum += readHistory(index, scale, vec2(middle.x, before.y)).rgb * (w12.x * w0.y);
    sum += readHistory(index, scale, vec2(before.x, middle.y)).rgb * (w0.x * w12.y);
    sum += readHistory(index, scale, vec2(after.x, middle.y)).rgb * (w3.x * w12.y);
    sum += readHistory(index, scale, vec2(middle.x, after.y)).rgb * (w12.x * w3.y);

    float weight = w12.x * w12.y + w12.x * w0.y + w0.x * w12.y + w3.x * w12.y + w12.x * w3.y;

    return vec4(sum / weight, middleSample.a);
}

#endif
