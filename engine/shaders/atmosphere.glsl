#ifndef VLX_ATMOSPHERE_GLSL
#define VLX_ATMOSPHERE_GLSL

#include "bindless.glsl"
#include "constants.glsl"
#include "sky_data.glsl"

const float k_groundRadius = 6360.0;
const float k_atmosphereHeight = 100.0;
const float k_atmosphereRadius = k_groundRadius + k_atmosphereHeight;

const vec3 k_rayleighScattering = vec3(5.802e-3, 13.558e-3, 33.1e-3);
const float k_rayleighScaleHeight = 8.0;
const float k_mieScattering = 3.996e-3;
const float k_mieExtinction = 4.44e-3;
const float k_mieScaleHeight = 1.2;
const float k_mieAnisotropy = 0.8;
const float k_mieGlowAnisotropy = 0.93;
const float k_mieGlowShare = 0.22;
const vec3 k_ozoneAbsorption = vec3(0.65e-3, 1.881e-3, 0.085e-3);
const float k_ozoneCenter = 25.0;
const float k_ozoneHalfWidth = 15.0;

const float k_tableScale = 1024.0;

const vec2 k_transmittanceSize = vec2(256.0, 64.0);
const vec2 k_multiScatteringSize = vec2(32.0, 32.0);
const vec2 k_skyViewSize = vec2(256.0, 128.0);

struct Medium
{
    vec3 rayleigh;
    float mie;
    vec3 extinction;
};

Medium sampleMedium(float altitude, float haze)
{
    altitude = max(altitude, 0.0);

    float rayleighDensity = exp(-altitude / k_rayleighScaleHeight);
    float mieDensity = exp(-altitude / k_mieScaleHeight) * haze;
    float ozoneDensity = max(0.0, 1.0 - abs(altitude - k_ozoneCenter) / k_ozoneHalfWidth);

    Medium medium;
    medium.rayleigh = k_rayleighScattering * rayleighDensity;
    medium.mie = k_mieScattering * mieDensity;
    medium.extinction = medium.rayleigh + vec3(k_mieExtinction * mieDensity) + k_ozoneAbsorption * ozoneDensity;

    return medium;
}

float rayleighPhase(float cosTheta)
{
    return 3.0 / (16.0 * k_pi) * (1.0 + cosTheta * cosTheta);
}

float miePhase(float cosTheta, float g)
{
    float g2 = g * g;
    return 3.0 / (8.0 * k_pi) * (1.0 - g2) * (1.0 + cosTheta * cosTheta) / ((2.0 + g2) * pow(max(1.0 + g2 - 2.0 * g * cosTheta, 1e-4), 1.5));
}

float aerosolPhase(float cosTheta)
{
    return mix(miePhase(cosTheta, k_mieAnisotropy), miePhase(cosTheta, k_mieGlowAnisotropy), k_mieGlowShare);
}

float henyeyGreenstein(float cosTheta, float g)
{
    float g2 = g * g;
    return (1.0 - g2) / (4.0 * k_pi * pow(max(1.0 + g2 - 2.0 * g * cosTheta, 1e-4), 1.5));
}

float unitToTexel(float value, float size)
{
    return (clamp(value, 0.0, 1.0) * (size - 1.0) + 0.5) / size;
}

float texelToUnit(float coordinate, float size)
{
    return clamp((coordinate * size - 0.5) / (size - 1.0), 0.0, 1.0);
}

float horizonDistance(float altitude)
{
    return sqrt(max(altitude, 0.0) * (2.0 * k_groundRadius + altitude));
}

float horizonCosine(float altitude)
{
    return -horizonDistance(altitude) / (k_groundRadius + altitude);
}

float horizonZenithAngle(float altitude)
{
    return k_pi - acos(clamp(horizonDistance(altitude) / (k_groundRadius + altitude), 0.0, 1.0));
}

float distanceToShell(float altitude, float mu, float shellAltitude)
{
    float r = k_groundRadius + altitude;
    float shell = k_groundRadius + shellAltitude;

    return max(-r * mu + sqrt(max(r * r * mu * mu + (shell - r) * (shell + r), 0.0)), 0.0);
}

float distanceToGround(float altitude, float mu)
{
    float r = k_groundRadius + altitude;
    float discriminant = r * r * mu * mu - max(altitude, 0.0) * (2.0 * k_groundRadius + altitude);

    if(mu >= 0.0 || discriminant < 0.0)
        return -1.0;

    return -r * mu - sqrt(discriminant);
}

float altitudeAlongRay(float altitude, float mu, float t)
{
    float r0 = k_groundRadius + altitude;
    float offset = t * t + 2.0 * r0 * t * mu;
    float r = sqrt(max(r0 * r0 + offset, 0.0));

    return (max(altitude, 0.0) * (2.0 * k_groundRadius + altitude) + offset) / (r + k_groundRadius);
}

vec2 transmittanceUv(float altitude, float mu)
{
    altitude = clamp(altitude, 0.0, k_atmosphereHeight);

    float r = k_groundRadius + altitude;
    float h = sqrt(k_atmosphereRadius * k_atmosphereRadius - k_groundRadius * k_groundRadius);
    float rho = horizonDistance(altitude);
    float d = distanceToShell(altitude, mu, k_atmosphereHeight);
    float dMin = k_atmosphereRadius - r;
    float dMax = rho + h;

    return vec2(unitToTexel((d - dMin) / max(dMax - dMin, 1e-6), k_transmittanceSize.x), unitToTexel(rho / h, k_transmittanceSize.y));
}

vec3 sampleTransmittance(SkyData sky, float altitude, float mu)
{
    return textureLod(sampler2D(textures[sky.transmittanceTexture], samplers[k_samplerLinearClamp]), transmittanceUv(altitude, mu), 0.0).rgb;
}

vec3 sunTransmittance(SkyData sky, float altitude, float mu)
{
    float visible = smoothstep(-sky.sunAngularRadius, sky.sunAngularRadius, mu - horizonCosine(altitude));

    if(visible <= 0.0)
        return vec3(0.0);

    return sampleTransmittance(sky, altitude, mu) * visible;
}

vec3 sampleMultiScattering(SkyData sky, float altitude, float mu)
{
    vec2 uv = vec2(unitToTexel(mu * 0.5 + 0.5, k_multiScatteringSize.x), unitToTexel(altitude / k_atmosphereHeight, k_multiScatteringSize.y));
    return textureLod(sampler2D(textures[sky.multiScatteringTexture], samplers[k_samplerLinearClamp]), uv, 0.0).rgb;
}

vec2 skyViewUv(float altitude, float cosZenith, float azimuth)
{
    float horizon = horizonZenithAngle(altitude);
    float zenith = acos(clamp(cosZenith, -1.0, 1.0));
    float halfRows = k_skyViewSize.y * 0.5;
    float v;

    if(zenith <= horizon)
        v = unitToTexel(1.0 - sqrt(max(1.0 - zenith / horizon, 0.0)), halfRows) * 0.5;
    else
        v = unitToTexel(sqrt(max((zenith - horizon) / (k_pi - horizon), 0.0)), halfRows) * 0.5 + 0.5;

    return vec2(unitToTexel(sqrt(clamp(azimuth / k_pi, 0.0, 1.0)), k_skyViewSize.x), v);
}

float sunAzimuth(SkyData sky, vec3 direction)
{
    vec2 view = direction.xz;
    vec2 sun = sky.sunDirection.xz;

    if(dot(view, view) < 1e-10 || dot(sun, sun) < 1e-10)
        return 0.0;

    return abs(atan(view.x * sun.y - view.y * sun.x, dot(view, sun)));
}

vec3 sampleSkyView(SkyData sky, float cosZenith, float azimuth)
{
    return textureLod(sampler2D(textures[sky.skyViewTexture], samplers[k_samplerLinearClamp]), skyViewUv(sky.cameraAltitude, cosZenith, azimuth), 0.0).rgb;
}

vec3 sampleSkyView(SkyData sky, vec3 direction)
{
    return sampleSkyView(sky, direction.y, sunAzimuth(sky, direction));
}

vec3 sampleSkyAmbient(SkyData sky)
{
    return texelFetch(sampler2D(textures[sky.ambientTexture], samplers[k_samplerNearestClamp]), ivec2(0), 0).rgb;
}

vec3 pathTransmittance(SkyData sky, float altitude, float mu, float range)
{
    float rayleighSlope = range * mu / k_rayleighScaleHeight;
    float mieSlope = range * mu / k_mieScaleHeight;
    float rayleighFactor = abs(rayleighSlope) < 1e-3 ? 1.0 : (1.0 - exp(-rayleighSlope)) / rayleighSlope;
    float mieFactor = abs(mieSlope) < 1e-3 ? 1.0 : (1.0 - exp(-mieSlope)) / mieSlope;

    vec3 opticalDepth = k_rayleighScattering * (exp(-altitude / k_rayleighScaleHeight) * rayleighFactor * range);
    opticalDepth += vec3(k_mieExtinction * sky.haze * exp(-altitude / k_mieScaleHeight) * mieFactor * range);

    return exp(-min(opticalDepth, vec3(60.0)));
}

vec3 groundLuminance(SkyData sky, vec3 ambient)
{
    float overcast = smoothstep(0.35, 1.0, sky.cloudCoverage);
    float cloudShade = 1.0 - 0.8 * overcast;
    vec3 direct = sunTransmittance(sky, 0.0, sky.sunDirection.y) * (max(sky.sunDirection.y, 0.0) * cloudShade * k_tableScale / k_pi);

    vec3 shaded = mix(ambient, vec3(dot(ambient, vec3(0.2126, 0.7152, 0.0722))), overcast);

    return sky.groundColor * (direct + shaded);
}

vec3 cameraDirection(SkyData sky, vec2 uv)
{
    vec2 ndc = uv * 2.0 - 1.0;
    vec4 nearPoint = sky.inverseViewProjection * vec4(ndc, 0.0, 1.0);
    vec4 farPoint = sky.inverseViewProjection * vec4(ndc, 1.0, 1.0);

    return normalize(farPoint.xyz / farPoint.w - nearPoint.xyz / nearPoint.w);
}

#endif
