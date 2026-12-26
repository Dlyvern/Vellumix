#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    uint source;
    uint padding;
    vec2 targetTexel;
} pc;

const int k_samplesPerSide = 8;
const float k_minLuminance = 1e-7;
const float k_maxColor = 65000.0;

void main()
{
    vec2 corner = floor(gl_FragCoord.xy);
    float sum = 0.0;
    float weight = 0.0;

    for(int y = 0; y < k_samplesPerSide; ++y)
    {
        for(int x = 0; x < k_samplesPerSide; ++x)
        {
            vec2 uv = (corner + (vec2(x, y) + 0.5) / float(k_samplesPerSide)) * pc.targetTexel;
            vec4 color = textureLod(sampler2D(textures[pc.source], samplers[k_samplerLinearClamp]), uv, 0.0);
            float luminance = dot(min(max(color.rgb, vec3(0.0)), vec3(k_maxColor)), vec3(0.2126, 0.7152, 0.0722));
            float coverage = clamp(color.a, 0.0, 1.0);

            sum += log2(max(luminance, k_minLuminance)) * coverage;
            weight += coverage;
        }
    }

    outColor = vec4(weight > 0.0 ? sum / weight : 0.0, weight / float(k_samplesPerSide * k_samplesPerSide), 0.0, 1.0);
}
