#ifndef VLX_HAZE_GLSL
#define VLX_HAZE_GLSL

#include "atmosphere.glsl"
#include "probes.glsl"

struct Haze
{
    vec3 fade;
    vec3 direction;
    float opacity;
};

Haze findHaze(SkyData sky, ProbeData probes, bool hasProbes, vec3 offset)
{
    float range = length(offset);

    Haze haze;
    haze.direction = offset / max(range, 1e-4);

    if(hasProbes && probes.irradianceTexture != k_noTexture)
        range = probeOpenAirLength(probes, sky.cameraPosition, haze.direction, range);

    haze.fade = pathTransmittance(sky, sky.cameraAltitude, haze.direction.y, range * 0.001 * sky.aerialPerspective);
    haze.opacity = 1.0 - dot(haze.fade, vec3(0.2126, 0.7152, 0.0722));

    return haze;
}

vec3 hazeLight(SkyData sky, Haze haze)
{
    vec3 horizon = sampleSkyView(sky, max(horizonCosine(sky.cameraAltitude), 0.0) + 0.02, sunAzimuth(sky, haze.direction));
    return horizon * (1.0 - haze.fade) * sky.luminanceScale;
}

#endif
