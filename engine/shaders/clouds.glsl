#ifndef VLX_CLOUDS_GLSL
#define VLX_CLOUDS_GLSL

#include "atmosphere.glsl"

const float k_noiseResolution = 64.0;
const float k_noiseTileSize = 66.0;
const float k_noiseTilesPerRow = 8.0;
const float k_noiseAtlasSize = 528.0;

const float k_cloudBaseScale = 1.0 / 6.5;
const float k_cloudBillowScale = 1.0 / 2.3;
const float k_cloudDetailScale = 1.0 / 0.7;
const float k_cloudWeatherScale = 1.0 / 48.0;
const float k_cloudExtinction = 24.0;
const float k_cloudEdgeSharpness = 5.0;
const float k_cloudErosion = 0.22;
const float k_cloudFadeStart = 16.0;
const float k_cloudFadeEnd = 48.0;
const float k_cloudSunBrightness = 3.0;
const int k_cloudLightSteps = 5;

const float k_cirrusAltitude = 9.0;
const float k_cirrusOpticalDepth = 0.5;
const float k_cirrusFadeStart = 35.0;
const float k_cirrusFadeEnd = 120.0;

vec4 sampleNoiseSlice(SkyData sky, vec2 position, float slice)
{
    vec2 tile = vec2(mod(slice, k_noiseTilesPerRow), floor(slice / k_noiseTilesPerRow));
    vec2 uv = (tile * k_noiseTileSize + 1.0 + fract(position) * k_noiseResolution) / k_noiseAtlasSize;

    return textureLod(sampler2D(textures[sky.noiseTexture], samplers[k_samplerLinearClamp]), uv, 0.0);
}

vec4 sampleNoiseSliceSmooth(SkyData sky, vec2 position, float slice)
{
    vec2 texel = position * k_noiseResolution - 0.5;
    vec2 whole = floor(texel);
    vec2 part = texel - whole;

    part = part * part * (3.0 - 2.0 * part);

    return sampleNoiseSlice(sky, (whole + part + 0.5) / k_noiseResolution, slice);
}

vec4 sampleNoise(SkyData sky, vec3 position)
{
    float z = fract(position.z) * k_noiseResolution - 0.5;
    float lower = floor(z);
    float blend = z - lower;

    lower = mod(lower + k_noiseResolution, k_noiseResolution);
    float upper = mod(lower + 1.0, k_noiseResolution);

    return mix(sampleNoiseSlice(sky, position.xy, lower), sampleNoiseSlice(sky, position.xy, upper), blend);
}

vec4 sampleNoiseSmooth(SkyData sky, vec3 position)
{
    vec3 texel = position * k_noiseResolution - 0.5;
    vec3 whole = floor(texel);
    vec3 part = texel - whole;

    part = part * part * (3.0 - 2.0 * part);

    return sampleNoise(sky, (whole + part + 0.5) / k_noiseResolution);
}

float cloudHeightProfile(float height, float variation)
{
    float top = mix(0.45, 1.0, variation);
    float dome = height / top;

    return smoothstep(0.0, 0.07, height) * clamp(1.0 - dome * dome, 0.0, 1.0);
}

float cloudDensity(SkyData sky, vec3 position, bool detailed)
{
    float height = (position.y - sky.cloudBottom) / (sky.cloudTop - sky.cloudBottom);

    if(height <= 0.0 || height >= 1.0)
        return 0.0;

    vec2 horizontal = position.xz + sky.cloudOffset;
    vec4 weather = sampleNoiseSlice(sky, horizontal * k_cloudWeatherScale, 0.0);

    float spread = min(sky.cloudCoverage, 1.0 - sky.cloudCoverage) * 2.4;
    float coverage = clamp(sky.cloudCoverage + (weather.b - 0.5) * spread, 0.0, 1.0);
    float profile = cloudHeightProfile(height, weather.a);

    if(coverage <= 0.01 || profile <= 0.0)
        return 0.0;

    vec3 shapePosition = vec3(horizontal, position.y);
    float cutoff = mix(0.97, 0.12, coverage);
    float shape = sampleNoiseSmooth(sky, shapePosition * k_cloudBaseScale).r * profile - cutoff;

    if(shape <= -k_cloudErosion)
        return 0.0;

    vec3 drift = vec3(sky.cloudOffset * 0.25, -sky.time * 0.006);
    float billows = sampleNoise(sky, shapePosition * k_cloudBillowScale + drift * k_cloudBillowScale).g;

    shape -= (1.0 - billows) * k_cloudErosion * 0.6;

    if(detailed && shape > -k_cloudErosion * 0.4)
    {
        float detail = sampleNoise(sky, shapePosition * k_cloudDetailScale + drift * k_cloudDetailScale * 2.0).g;
        shape -= mix(detail, 1.0 - detail, clamp(height * 4.0, 0.0, 1.0)) * k_cloudErosion * 0.4;
    }

    return clamp(shape * k_cloudEdgeSharpness, 0.0, 1.0) * mix(0.55, 1.0, height) * sky.cloudDensity;
}

float cloudOpticalDepthToSun(SkyData sky, vec3 position)
{
    float opticalDepth = 0.0;
    float stepSize = 0.045;
    float t = 0.0;

    for(int i = 0; i < k_cloudLightSteps; ++i)
    {
        opticalDepth += cloudDensity(sky, position + sky.sunDirection * (t + stepSize * 0.5), false) * stepSize;
        t += stepSize;
        stepSize *= 1.9;
    }

    return opticalDepth * k_cloudExtinction;
}

float cloudPhase(float cosTheta, float spread)
{
    return mix(henyeyGreenstein(cosTheta, -0.2 * spread), henyeyGreenstein(cosTheta, 0.82 * spread), 0.72);
}

float cloudSunScattering(float opticalDepth, float cosTheta)
{
    float result = 0.0;
    float amplitude = 1.0;
    float attenuation = 1.0;
    float spread = 1.0;

    for(int i = 0; i < 4; ++i)
    {
        result += amplitude * cloudPhase(cosTheta, spread) * exp(-opticalDepth * attenuation);
        amplitude *= 0.7;
        attenuation *= 0.4;
        spread *= 0.45;
    }

    return result * k_cloudSunBrightness;
}

vec4 applyCloudAtmosphere(SkyData sky, vec3 scattered, float transmittance, float mu, float range, vec3 skyLuminance)
{
    vec3 fade = pathTransmittance(sky, sky.cameraAltitude, mu, range);
    return vec4(scattered * fade + skyLuminance * (1.0 - transmittance) * (1.0 - fade), transmittance);
}

float cirrusOpticalDepth(SkyData sky, vec2 position, float slope)
{
    position += sky.cirrusOffset;

    vec4 warp = sampleNoiseSliceSmooth(sky, position / 90.0, 12.0);
    position += (warp.ba - 0.5) * 14.0;

    float streaks = sampleNoiseSliceSmooth(sky, position * vec2(1.0 / 70.0, 1.0 / 23.0), 24.0).b;
    float wisps = sampleNoiseSliceSmooth(sky, position * vec2(1.0 / 19.0, 1.0 / 8.0), 40.0).a;
    float fields = sampleNoiseSliceSmooth(sky, position / 160.0, 52.0).a;

    float pattern = streaks * 0.6 + wisps * 0.4;
    float threshold = mix(0.72, 0.36, sky.cirrusAmount);
    float density = smoothstep(threshold, threshold + 0.26, pattern) * smoothstep(0.3, 0.62, fields + sky.cirrusAmount * 0.35);

    return density * k_cirrusOpticalDepth * sky.cirrusAmount / max(slope, 0.16);
}

vec4 cirrusLayer(SkyData sky, vec3 direction, vec3 skyLuminance, vec3 ambient)
{
    float altitude = sky.cameraAltitude;
    float mu = direction.y;

    if(sky.cirrusAmount <= 0.0 || altitude >= k_cirrusAltitude || distanceToGround(altitude, mu) > 0.0)
        return vec4(0.0, 0.0, 0.0, 1.0);

    float range = distanceToShell(altitude, mu, k_cirrusAltitude);
    float r0 = k_groundRadius + altitude;
    float shell = k_groundRadius + k_cirrusAltitude;
    float localMu = clamp((r0 * mu + range) / shell, 0.0, 1.0);

    float opticalDepth = cirrusOpticalDepth(sky, sky.cameraPosition.xz * 0.001 + direction.xz * range, localMu);
    opticalDepth *= 1.0 - smoothstep(k_cirrusFadeStart, k_cirrusFadeEnd, range);

    if(opticalDepth <= 0.0)
        return vec4(0.0, 0.0, 0.0, 1.0);

    float opacity = 1.0 - exp(-opticalDepth);

    float cosTheta = dot(direction, sky.sunDirection);
    float sunMu = clamp((r0 * sky.sunDirection.y + range * cosTheta) / shell, -1.0, 1.0);
    vec3 sunLight = sunTransmittance(sky, k_cirrusAltitude, sunMu) * k_tableScale;
    float phase = mix(henyeyGreenstein(cosTheta, -0.1), henyeyGreenstein(cosTheta, 0.7), 0.6) * 2.6;

    vec3 scattered = (sunLight * phase + ambient * 0.5) * opacity;

    return applyCloudAtmosphere(sky, scattered, 1.0 - opacity, mu, range, skyLuminance);
}

vec4 cumulusLayer(SkyData sky, vec3 direction, vec3 skyLuminance, vec3 ambient, int steps, float jitter, bool detailed)
{
    float altitude = sky.cameraAltitude;
    float mu = direction.y;

    if(sky.cloudCoverage <= 0.0 || sky.cloudDensity <= 0.0 || altitude >= sky.cloudBottom || distanceToGround(altitude, mu) > 0.0)
        return vec4(0.0, 0.0, 0.0, 1.0);

    float start = distanceToShell(altitude, mu, sky.cloudBottom);
    float end = min(distanceToShell(altitude, mu, sky.cloudTop), k_cloudFadeEnd);

    if(start >= end)
        return vec4(0.0, 0.0, 0.0, 1.0);

    float dt = (end - start) / float(steps);

    float r0 = k_groundRadius + altitude;
    float cosTheta = dot(direction, sky.sunDirection);
    vec2 origin = sky.cameraPosition.xz * 0.001;
    vec3 ground = groundLuminance(sky, ambient);

    vec3 scattered = vec3(0.0);
    float transmittance = 1.0;
    float rangeSum = 0.0;
    float weightSum = 0.0;

    for(int i = 0; i < steps; ++i)
    {
        float t = start + (float(i) + jitter) * dt;
        float sampleAltitude = altitudeAlongRay(altitude, mu, t);
        vec3 position = vec3(origin.x + direction.x * t, sampleAltitude, origin.y + direction.z * t);

        float density = cloudDensity(sky, position, detailed) * (1.0 - smoothstep(k_cloudFadeStart, k_cloudFadeEnd, t));

        if(density <= 0.0)
            continue;

        float height = clamp((sampleAltitude - sky.cloudBottom) / (sky.cloudTop - sky.cloudBottom), 0.0, 1.0);
        float sunMu = clamp((r0 * sky.sunDirection.y + t * cosTheta) / (k_groundRadius + sampleAltitude), -1.0, 1.0);
        vec3 sunLight = sunTransmittance(sky, sampleAltitude, sunMu) * k_tableScale;

        vec3 source = sunLight * cloudSunScattering(cloudOpticalDepthToSun(sky, position), cosTheta);
        source += ambient * (0.35 + 0.65 * height) + ground * (0.3 * (1.0 - height));

        float stepTransmittance = exp(-density * k_cloudExtinction * dt);
        float weight = transmittance * (1.0 - stepTransmittance);

        scattered += source * weight;
        rangeSum += t * weight;
        weightSum += weight;
        transmittance *= stepTransmittance;

        if(transmittance < 0.01)
            break;
    }

    if(weightSum <= 0.0)
        return vec4(0.0, 0.0, 0.0, 1.0);

    transmittance = clamp((transmittance - 0.01) / 0.99, 0.0, 1.0);

    return applyCloudAtmosphere(sky, scattered, transmittance, mu, rangeSum / weightSum, skyLuminance);
}

vec4 renderClouds(SkyData sky, vec3 direction, vec3 skyLuminance, int steps, float jitter, bool detailed)
{
    vec3 ambient = sampleSkyAmbient(sky);
    vec4 cumulus = cumulusLayer(sky, direction, skyLuminance, ambient, steps, jitter, detailed);
    vec4 cirrus = cumulus.a > 0.0 ? cirrusLayer(sky, direction, skyLuminance, ambient) : vec4(0.0, 0.0, 0.0, 1.0);

    return vec4(cumulus.rgb + cirrus.rgb * cumulus.a, cumulus.a * cirrus.a);
}

#endif
