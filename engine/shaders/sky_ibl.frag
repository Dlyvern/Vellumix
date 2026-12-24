#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "constants.glsl"
#include "ibl.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    uint environment[5];
} pc;

const uint k_sampleCount = 48u;
const int k_irradianceLevel = 2;
const float k_maxLuminance = 60000.0;

vec3 sampleEnvironment(uint level, vec3 direction)
{
    float size = k_iblBaseSize / float(1u << level);
    vec2 uv = (octahedralEncode(direction) * size + 1.0) / (size + 2.0);

    return textureLod(sampler2D(textures[nonuniformEXT(pc.environment[level])], samplers[k_samplerLinearClamp]), uv, 0.0).rgb;
}

vec3 sampleEnvironment(float level, vec3 direction)
{
    level = clamp(level, 0.0, float(k_iblLevelCount - 1u));

    uint lower = uint(level);
    uint upper = min(lower + 1u, k_iblLevelCount - 1u);

    return mix(sampleEnvironment(lower, direction), sampleEnvironment(upper, direction), level - float(lower));
}

vec2 hammersley(uint index, uint count)
{
    return vec2(float(index) / float(count), float(bitfieldReverse(index)) * 2.3283064365386963e-10);
}

mat3 tangentFrame(vec3 n)
{
    vec3 up = abs(n.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 tangent = normalize(cross(up, n));

    return mat3(tangent, cross(n, tangent), n);
}

vec3 prefilter(vec3 n, float roughness)
{
    float alpha = roughness * roughness;
    float alpha2 = alpha * alpha;
    float texelSolidAngle = 4.0 * k_pi / (k_iblBaseSize * k_iblBaseSize);
    mat3 frame = tangentFrame(n);

    vec3 sum = vec3(0.0);
    float weight = 0.0;

    for(uint i = 0u; i < k_sampleCount; ++i)
    {
        vec2 xi = hammersley(i, k_sampleCount);
        float cosTheta = sqrt((1.0 - xi.y) / (1.0 + (alpha2 - 1.0) * xi.y));
        float sinTheta = sqrt(max(1.0 - cosTheta * cosTheta, 0.0));
        float phi = 2.0 * k_pi * xi.x;

        vec3 h = frame * vec3(sinTheta * cos(phi), sinTheta * sin(phi), cosTheta);
        vec3 l = 2.0 * dot(n, h) * h - n;
        float NdotL = dot(n, l);

        if(NdotL <= 0.0)
            continue;

        float d = cosTheta * cosTheta * (alpha2 - 1.0) + 1.0;
        float pdf = alpha2 / (k_pi * d * d) * 0.25;
        float sampleSolidAngle = 1.0 / (float(k_sampleCount) * max(pdf, 1e-6));
        float level = 0.5 * log2(sampleSolidAngle / texelSolidAngle) + 1.0;

        sum += sampleEnvironment(level, l) * NdotL;
        weight += NdotL;
    }

    return sum / max(weight, 1e-4);
}

vec3 irradiance(vec3 n)
{
    int size = int(k_iblBaseSize) >> k_irradianceLevel;
    vec3 sum = vec3(0.0);
    float weight = 0.0;

    for(int y = 0; y < size; ++y)
    {
        for(int x = 0; x < size; ++x)
        {
            vec2 uv = (vec2(x, y) + 0.5) / float(size);
            float cosine = max(dot(n, octahedralDecode(uv)), 0.0) * octahedralSolidAngleWeight(uv);

            sum += texelFetch(sampler2D(textures[pc.environment[k_irradianceLevel]], samplers[k_samplerNearestClamp]), ivec2(x, y) + 1, 0).rgb * cosine;
            weight += cosine;
        }
    }

    return sum * k_pi / max(weight, 1e-4);
}

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec3 result = vec3(0.0);

    for(uint i = 0u; i < k_iblRectCount; ++i)
    {
        ivec3 area = k_iblRects[i];
        ivec2 local = pixel - area.xy;

        if(any(lessThan(local, ivec2(0))) || any(greaterThanEqual(local, ivec2(area.z + 2))))
            continue;

        vec3 direction = octahedralDecode(octahedralWrap((vec2(local) - 0.5) / float(area.z)));

        if(i == k_iblIrradianceRect)
            result = irradiance(direction);
        else if(i == 0u)
            result = sampleEnvironment(0u, direction);
        else
            result = prefilter(direction, float(i) / float(k_iblLevelCount - 1u));

        break;
    }

    outColor = vec4(clamp(result, vec3(0.0), vec3(k_maxLuminance)), 1.0);
}
