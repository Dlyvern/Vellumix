#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "atmosphere.glsl"
#include "probes.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    SkyData sky;
    vec2 extent;
    ProbeData probes;
    uint hasProbes;
} pc;

const vec3 k_limbDarkening = vec3(0.5, 0.62, 0.78);
const float k_maxColor = 65000.0;

vec3 sunDisk(SkyData sky, vec3 direction, float pixelAngle)
{
    float cosAngle = dot(direction, sky.sunDirection);

    if(cosAngle <= 0.0)
        return vec3(0.0);

    float angle = asin(clamp(length(cross(direction, sky.sunDirection)), 0.0, 1.0));
    float position = angle / sky.sunAngularRadius;
    float softness = max(pixelAngle / sky.sunAngularRadius, 1e-4);
    float edge = 1.0 - smoothstep(1.0 - softness, 1.0 + softness, position);

    if(edge <= 0.0)
        return vec3(0.0);

    float limb = sqrt(max(1.0 - position * position, 0.0));
    vec3 darkening = (1.0 - k_limbDarkening * (1.0 - limb)) / (1.0 - k_limbDarkening / 3.0);

    return sampleTransmittance(sky, sky.cameraAltitude, direction.y) * darkening * (sky.sunDiskScale * edge);
}

void main()
{
    vec2 uv = gl_FragCoord.xy / pc.extent;
    float depth = texelFetch(sampler2D(textures[pc.sky.depthTexture], samplers[k_samplerNearestClamp]), ivec2(gl_FragCoord.xy), 0).r;

    if(depth < 1.0)
    {
        if(pc.sky.aerialPerspective <= 0.0)
            discard;

        vec4 world = pc.sky.inverseViewProjection * vec4(uv * 2.0 - 1.0, depth, 1.0);
        vec3 offset = world.xyz / world.w - pc.sky.cameraPosition;
        float range = length(offset);
        vec3 direction = offset / max(range, 1e-4);

        if(pc.hasProbes != 0u)
        {
            ProbeData probes = pc.probes;

            if(probes.irradianceTexture != k_noTexture)
                range = probeOpenAirLength(probes, pc.sky.cameraPosition, direction, range);
        }

        vec3 fade = pathTransmittance(pc.sky, pc.sky.cameraAltitude, direction.y, range * 0.001 * pc.sky.aerialPerspective);
        vec3 horizon = sampleSkyView(pc.sky, max(horizonCosine(pc.sky.cameraAltitude), 0.0) + 0.02, sunAzimuth(pc.sky, direction));
        float opacity = 1.0 - dot(fade, vec3(0.2126, 0.7152, 0.0722));

        outColor = vec4(min(horizon * (1.0 - fade) * pc.sky.luminanceScale, vec3(k_maxColor)), opacity);
        return;
    }

    vec3 direction = cameraDirection(pc.sky, uv);
    vec3 luminance = sampleSkyView(pc.sky, direction);
    float ground = distanceToGround(pc.sky.cameraAltitude, direction.y);

    if(ground > 0.0)
    {
        luminance += groundLuminance(pc.sky, sampleSkyAmbient(pc.sky)) * pathTransmittance(pc.sky, pc.sky.cameraAltitude, direction.y, ground);
    }
    else
    {
        float pixelAngle = length(cameraDirection(pc.sky, uv + vec2(1.0) / pc.extent) - direction) * 0.7;
        luminance += sunDisk(pc.sky, direction, pixelAngle);

        if(pc.sky.cloudTexture != k_noTexture)
        {
            vec4 clouds = textureLod(sampler2D(textures[pc.sky.cloudTexture], samplers[k_samplerLinearClamp]), uv, 0.0);
            luminance = luminance * clouds.a + clouds.rgb;
        }
    }

    outColor = vec4(min(luminance * pc.sky.luminanceScale, vec3(k_maxColor)), 1.0);
}
