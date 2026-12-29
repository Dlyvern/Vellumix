#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"
#include "tonemap.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    vec2 pixelSize;
    uint inputTexture;
} pc;

vec3 loadPicture(vec2 uv)
{
    return textureLod(sampler2D(textures[pc.inputTexture], samplers[k_samplerLinearClamp]), uv, 0.0).rgb;
}

vec3 loadPixel(ivec2 pixel, ivec2 last)
{
    return texelFetch(sampler2D(textures[pc.inputTexture], samplers[k_samplerNearestClamp]), clamp(pixel, ivec2(0), last), 0).rgb;
}

void main()
{
    ivec2 size = textureSize(sampler2D(textures[pc.inputTexture], samplers[k_samplerLinearClamp]), 0);
    vec2 texel = 1.0 / vec2(size);
    vec2 position = gl_FragCoord.xy * pc.pixelSize * vec2(size);
    vec2 centre = floor(position - 0.5) + 0.5;
    vec2 t = position - centre;

    vec2 first = t * (-0.5 + t * (1.0 - 0.5 * t));
    vec2 second = 1.0 + t * t * (-2.5 + 1.5 * t);
    vec2 third = t * (0.5 + t * (2.0 - 1.5 * t));
    vec2 last = t * t * (-0.5 + 0.5 * t);
    vec2 inner = second + third;

    vec2 before = (centre - 1.0) * texel;
    vec2 middle = (centre + third / inner) * texel;
    vec2 after = (centre + 2.0) * texel;

    vec3 color = vec3(0.0);
    color += loadPicture(vec2(before.x, before.y)) * first.x * first.y;
    color += loadPicture(vec2(middle.x, before.y)) * inner.x * first.y;
    color += loadPicture(vec2(after.x, before.y)) * last.x * first.y;
    color += loadPicture(vec2(before.x, middle.y)) * first.x * inner.y;
    color += loadPicture(vec2(middle.x, middle.y)) * inner.x * inner.y;
    color += loadPicture(vec2(after.x, middle.y)) * last.x * inner.y;
    color += loadPicture(vec2(before.x, after.y)) * first.x * last.y;
    color += loadPicture(vec2(middle.x, after.y)) * inner.x * last.y;
    color += loadPicture(vec2(after.x, after.y)) * last.x * last.y;

    ivec2 corner = ivec2(centre);
    ivec2 lastPixel = size - 1;
    vec3 a = loadPixel(corner, lastPixel);
    vec3 b = loadPixel(corner + ivec2(1, 0), lastPixel);
    vec3 c = loadPixel(corner + ivec2(0, 1), lastPixel);
    vec3 d = loadPixel(corner + ivec2(1, 1), lastPixel);

    color = clamp(color, min(min(a, b), min(c, d)), max(max(a, b), max(c, d)));
    outColor = vec4(dither(color, uvec2(gl_FragCoord.xy)), 1.0);
}
