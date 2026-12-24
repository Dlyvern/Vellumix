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

const int k_directions = 8;
const int k_steps = 20;

void main()
{
    vec2 uv = gl_FragCoord.xy / k_multiScatteringSize;

    float sunMu = texelToUnit(uv.x, k_multiScatteringSize.x) * 2.0 - 1.0;
    float altitude = texelToUnit(uv.y, k_multiScatteringSize.y) * k_atmosphereHeight;
    float r0 = k_groundRadius + altitude;
    vec3 sun = vec3(sqrt(max(1.0 - sunMu * sunMu, 0.0)), sunMu, 0.0);

    vec3 luminanceSum = vec3(0.0);
    vec3 scatteredSum = vec3(0.0);

    for(int i = 0; i < k_directions; ++i)
    {
        for(int j = 0; j < k_directions; ++j)
        {
            float cosZenith = 1.0 - 2.0 * (float(i) + 0.5) / float(k_directions);
            float sinZenith = sqrt(max(1.0 - cosZenith * cosZenith, 0.0));
            float azimuth = 2.0 * k_pi * (float(j) + 0.5) / float(k_directions);
            vec3 direction = vec3(sinZenith * cos(azimuth), cosZenith, sinZenith * sin(azimuth));

            float ground = distanceToGround(altitude, cosZenith);
            float range = ground > 0.0 ? ground : distanceToShell(altitude, cosZenith, k_atmosphereHeight);
            float dt = range / float(k_steps);
            float cosTheta = dot(direction, sun);

            vec3 luminance = vec3(0.0);
            vec3 scattered = vec3(0.0);
            vec3 transmittance = vec3(1.0);

            for(int s = 0; s < k_steps; ++s)
            {
                float t = (float(s) + 0.5) * dt;
                float sampleAltitude = altitudeAlongRay(altitude, cosZenith, t);
                float sampleSunMu = clamp((r0 * sunMu + t * cosTheta) / (k_groundRadius + sampleAltitude), -1.0, 1.0);

                Medium medium = sampleMedium(sampleAltitude, pc.sky.haze);
                vec3 scattering = medium.rayleigh + vec3(medium.mie);
                vec3 stepTransmittance = exp(-medium.extinction * dt);
                vec3 integral = transmittance * (1.0 - stepTransmittance) / max(medium.extinction, vec3(1e-9));

                luminance += integral * scattering * sunTransmittance(pc.sky, sampleAltitude, sampleSunMu) / (4.0 * k_pi);
                scattered += integral * scattering;
                transmittance *= stepTransmittance;
            }

            if(ground > 0.0)
            {
                float groundSunMu = clamp((r0 * sunMu + ground * cosTheta) / k_groundRadius, -1.0, 1.0);
                luminance += transmittance * sunTransmittance(pc.sky, 0.0, groundSunMu) * max(groundSunMu, 0.0) * pc.sky.groundColor / k_pi;
            }

            luminanceSum += luminance;
            scatteredSum += scattered;
        }
    }

    float count = float(k_directions * k_directions);
    vec3 result = (luminanceSum / count) / max(vec3(1.0) - scatteredSum / count, vec3(1e-3));

    outColor = vec4(result * k_tableScale, 1.0);
}
