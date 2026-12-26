#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "octahedral.glsl"
#include "probe_data.glsl"
#include "probe_fill.glsl"

layout(location = 0) flat in uint inItem;
layout(location = 1) flat in ivec2 inOrigin;

layout(location = 0) out vec4 outIrradiance;
layout(location = 1) out vec4 outSkyVisibility;

void main()
{
    ivec2 local = ivec2(gl_FragCoord.xy) - inOrigin;
    vec3 direction = octahedralDecode(octahedralWrap((vec2(local) - 0.5) / k_probeIrradianceSize));

    float stride = pc.detail > 8u ? 2.0 : 1.0;
    ivec2 size = ivec2(k_probeFacesX, k_probeFacesY) * int(pc.detail) / int(stride);
    vec2 source = vec2(probeSourceOrigin(inItem));
    vec2 texel = 1.0 / vec2(textureSize(sampler2D(textures[pc.sources[0]], samplers[k_samplerLinearClamp]), 0));

    vec4 sum = vec4(0.0);
    float weight = 0.0;

    for(int y = 0; y < size.y; ++y)
    {
        for(int x = 0; x < size.x; ++x)
        {
            vec2 position = (vec2(x, y) + 0.5) * stride;
            vec3 toTexel = probeTexelDirection(position, float(pc.detail));
            float cosine = dot(direction, normalize(toTexel));

            if(cosine <= 0.0)
                continue;

            float lobe = cosine * probeTexelWeight(toTexel);

            sum += textureLod(sampler2D(textures[pc.sources[0]], samplers[k_samplerLinearClamp]), (source + position) * texel, 0.0) * lobe;
            weight += lobe;
        }
    }

    vec4 average = sum / max(weight, 1e-6);
    float blend = pc.tiles.items[inItem].blend;

    outIrradiance = vec4(average.rgb, blend);
    outSkyVisibility = vec4(average.a, 0.0, 0.0, blend);
}
