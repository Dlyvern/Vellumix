#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "constants.glsl"
#include "octahedral.glsl"
#include "probe_data.glsl"
#include "probe_fill.glsl"

layout(location = 0) flat in uint inItem;
layout(location = 1) flat in ivec2 inOrigin;

layout(location = 0) out vec4 outReflection;
layout(location = 1) out vec4 outSkyVisibility;

const uint k_sampleCount = 32u;
const float k_goldenAngle = 2.39996323;
const float k_lobeRadius = 0.2;
const float k_lobeFalloff = 2.0;

void main()
{
    ivec2 local = ivec2(gl_FragCoord.xy) - inOrigin;
    vec3 direction = octahedralDecode(octahedralWrap((vec2(local) - 0.5) / k_probeReflectionSize));
    vec3 helper = abs(direction.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 right = normalize(cross(helper, direction));
    vec3 up = cross(direction, right);

    ivec2 source = probeSourceOrigin(inItem);
    vec4 sum = vec4(0.0);
    float weight = 0.0;

    for(uint i = 0u; i < k_sampleCount; ++i)
    {
        float distanceSquared = (float(i) + 0.5) / float(k_sampleCount);
        float angle = float(i) * k_goldenAngle;
        vec2 offset = vec2(cos(angle), sin(angle)) * (sqrt(distanceSquared) * k_lobeRadius);

        vec4 radiance = fetchProbeSource(0u, source + probeDirectionTexel(direction + right * offset.x + up * offset.y, pc.detail));
        float lobe = exp(-k_lobeFalloff * distanceSquared);

        sum += vec4(radiance.rgb * (1.0 - radiance.a), radiance.a) * lobe;
        weight += lobe;
    }

    vec4 average = sum / weight;
    float blend = pc.tiles.items[inItem].blend;

    outReflection = vec4(average.rgb, blend);
    outSkyVisibility = vec4(average.a, 0.0, 0.0, blend);
}
