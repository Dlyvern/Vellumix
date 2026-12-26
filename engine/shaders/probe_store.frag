#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "probe_fill.glsl"

layout(location = 0) flat in uint inItem;
layout(location = 1) flat in ivec2 inOrigin;

layout(location = 0) out vec4 outAlbedo;
layout(location = 1) out vec2 outNormal;
layout(location = 2) out float outDistance;
layout(location = 3) out vec3 outEmissive;

void main()
{
    ivec2 texel = probeSourceOrigin(inItem) + ivec2(gl_FragCoord.xy) - inOrigin;

    outAlbedo = fetchProbeSource(0u, texel);
    outNormal = fetchProbeSource(1u, texel).rg;
    outDistance = fetchProbeSource(2u, texel).r;
    outEmissive = fetchProbeSource(3u, texel).rgb;
}
