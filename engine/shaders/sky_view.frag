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
    vec2 uv = gl_FragCoord.xy / k_skyViewSize;

    float altitude = pc.sky.cameraAltitude;
    float horizon = horizonZenithAngle(altitude);
    float halfRows = k_skyViewSize.y * 0.5;
    bool below = uv.y >= 0.5;
    float zenith;

    if(below)
    {
        float t = texelToUnit(uv.y * 2.0 - 1.0, halfRows);
        zenith = horizon + (k_pi - horizon) * t * t;
    }
    else
    {
        float t = 1.0 - texelToUnit(uv.y * 2.0, halfRows);
        zenith = horizon * (1.0 - t * t);
    }

    float u = texelToUnit(uv.x, k_skyViewSize.x);
    float azimuth = k_pi * u * u;

    float sunMu = pc.sky.sunDirection.y;
    vec3 sun = vec3(sqrt(max(1.0 - sunMu * sunMu, 0.0)), sunMu, 0.0);
    vec3 direction = vec3(sin(zenith) * cos(azimuth), cos(zenith), sin(zenith) * sin(azimuth));
    float mu = direction.y;

    float ground = below ? distanceToGround(altitude, mu) : -1.0;
    float range = ground > 0.0 ? ground : distanceToShell(altitude, mu, k_atmosphereHeight);

    float r0 = k_groundRadius + altitude;
    float cosTheta = dot(direction, sun);
    float phaseRayleigh = rayleighPhase(cosTheta);
    float phaseMie = aerosolPhase(cosTheta);

    vec3 luminance = vec3(0.0);
    vec3 transmittance = vec3(1.0);
    float t = 0.0;

    for(int i = 0; i < k_steps; ++i)
    {
        float fraction = float(i + 1) / float(k_steps);
        float next = range * fraction * fraction;
        float dt = next - t;
        float middle = t + dt * 0.5;

        float sampleAltitude = altitudeAlongRay(altitude, mu, middle);
        float sampleSunMu = clamp((r0 * sunMu + middle * cosTheta) / (k_groundRadius + sampleAltitude), -1.0, 1.0);

        Medium medium = sampleMedium(sampleAltitude, pc.sky.haze);
        vec3 sunLight = sunTransmittance(pc.sky, sampleAltitude, sampleSunMu) * k_tableScale;
        vec3 multiScattering = sampleMultiScattering(pc.sky, sampleAltitude, sampleSunMu);

        vec3 source = (medium.rayleigh * phaseRayleigh + vec3(medium.mie * phaseMie)) * sunLight + (medium.rayleigh + vec3(medium.mie)) * multiScattering;
        vec3 stepTransmittance = exp(-medium.extinction * dt);

        luminance += transmittance * source * (1.0 - stepTransmittance) / max(medium.extinction, vec3(1e-9));
        transmittance *= stepTransmittance;
        t = next;
    }

    outColor = vec4(luminance, 1.0);
}
