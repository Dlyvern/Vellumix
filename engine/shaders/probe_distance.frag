#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "octahedral.glsl"
#include "probe_data.glsl"
#include "probe_fill.glsl"

layout(location = 0) flat in uint inItem;
layout(location = 1) flat in ivec2 inOrigin;

layout(location = 0) out vec2 outMoments;

const float k_sharpness = 1000.0;
const float k_insideOutScale = 0.2;
const float k_maxInsideOut = 0.25;

void main()
{
    ivec2 local = ivec2(gl_FragCoord.xy) - inOrigin;
    vec3 direction = octahedralDecode(octahedralWrap((vec2(local) - 0.5) / k_probeDistanceSize));

    ivec2 source = probeSourceOrigin(inItem);
    ivec2 size = ivec2(k_probeFacesX, k_probeFacesY) * int(pc.detail);

    float maxDistance = pc.tiles.items[inItem].maxDistance;
    vec2 moments = vec2(0.0);
    float weight = 0.0;
    float insideOut = 0.0;
    float everything = 0.0;

    for(int y = 0; y < size.y; ++y)
    {
        for(int x = 0; x < size.x; ++x)
        {
            vec3 toTexel = probeTexelDirection(vec2(x, y) + 0.5, float(pc.detail));
            float solidAngle = probeTexelWeight(toTexel);
            float reach = fetchProbeSource(0u, source + ivec2(x, y)).r;

            everything += solidAngle;

            if(reach < 0.0)
            {
                insideOut += solidAngle;
                reach = -reach * k_insideOutScale;
            }

            float cosine = dot(direction, normalize(toTexel));

            if(cosine <= 0.0)
                continue;

            float lobe = pow(cosine, k_sharpness) * solidAngle;
            reach = min(reach, maxDistance);

            moments += vec2(reach, reach * reach) * lobe;
            weight += lobe;
        }
    }

    bool isInsideWall = insideOut > everything * k_maxInsideOut;

    outMoments = isInsideWall ? vec2(0.0) : moments / max(weight, 1e-6);
}
