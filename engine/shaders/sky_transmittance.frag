#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "atmosphere.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    SkyData sky;
} pc;

const int k_steps = 48;

void main()
{
    vec2 uv = gl_FragCoord.xy / k_transmittanceSize;

    float h = sqrt(k_atmosphereRadius * k_atmosphereRadius - k_groundRadius * k_groundRadius);
    float rho = h * texelToUnit(uv.y, k_transmittanceSize.y);
    float r = sqrt(rho * rho + k_groundRadius * k_groundRadius);
    float altitude = rho * rho / (r + k_groundRadius);
    float dMin = k_atmosphereRadius - r;
    float dMax = rho + h;
    float d = dMin + texelToUnit(uv.x, k_transmittanceSize.x) * (dMax - dMin);
    float mu = d > 0.0 ? clamp((h * h - rho * rho - d * d) / (2.0 * r * d), -1.0, 1.0) : 1.0;

    vec3 opticalDepth = vec3(0.0);
    float dt = d / float(k_steps);

    for(int i = 0; i < k_steps; ++i)
    {
        float t = (float(i) + 0.5) * dt;
        opticalDepth += sampleMedium(altitudeAlongRay(altitude, mu, t), pc.sky.haze).extinction * dt;
    }

    outColor = vec4(exp(-opticalDepth), 1.0);
}
