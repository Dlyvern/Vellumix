#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "ambient_occlusion.glsl"

layout(location = 0) out vec4 outOcclusion;

layout(push_constant) uniform PushConstants
{
    OcclusionData occlusion;
} pc;

const float k_planeRadiusShare = 0.05;
const float k_planeDepthShare = 0.002;
const float k_darkest = 0.02;

void main()
{
    OcclusionData data = pc.occlusion;
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    float depth = loadDepth(data, 0u, pixel);

    if(depth >= data.farthest)
    {
        outOcclusion = vec4(encodeTilt(vec3(0.0)), 1.0);
        return;
    }

    PixelToView toView = pixelToView(data);
    vec3 ray = viewPosition(toView, gl_FragCoord.xy, 1.0);
    vec3 normal = viewNormal(data, toView, pixel, ray * depth);
    float tolerance = data.radius * k_planeRadiusShare + depth * k_planeDepthShare;

    vec3 scaledNormal = normal / tolerance;
    float facing = dot(ray, scaledNormal);
    vec2 slope = toView.scale * scaledNormal.xy;
    float plane = depth * facing;
    ivec2 size = data.size;

    vec4 sum = vec4(0.0);
    float total = 0.0;

    for(int y = -2; y <= 2; ++y)
    {
        for(int x = -2; x <= 2; ++x)
        {
            ivec2 texel = pixel + ivec2(x, y);

            if(any(lessThan(texel, ivec2(0))) || any(greaterThanEqual(texel, size)))
                continue;

            float neighbourDepth = loadDepth(data, 0u, texel);
            float weight = clamp(1.0 - abs(neighbourDepth * (facing + dot(vec2(x, y), slope)) - plane), 0.0, 1.0);
            weight *= (abs(x) == 2 ? 0.5 : 1.0) * (abs(y) == 2 ? 0.5 : 1.0);

            sum += texelFetch(sampler2D(textures[data.rawTexture], samplers[k_samplerNearestClamp]), texel, 0) * weight;
            total += weight;
        }
    }

    vec4 average = sum / total;
    float openness = clamp(average.a * k_rawOpennessRange, k_darkest, 1.0);
    vec3 tilt = decodeTilt(average.rgb) * min(data.strength, 1.0);

    outOcclusion = vec4(encodeTilt(tilt), pow(openness, data.strength));
}
