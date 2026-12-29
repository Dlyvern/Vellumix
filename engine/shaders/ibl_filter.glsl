#ifndef VLX_IBL_FILTER_GLSL
#define VLX_IBL_FILTER_GLSL

#include "constants.glsl"
#include "ibl.glsl"

struct IblTexel
{
    uint rect;
    vec3 direction;
};

IblTexel findIblTexel(ivec2 pixel)
{
    for(uint i = 0u; i < k_iblRectCount; ++i)
    {
        ivec3 area = k_iblRects[i];
        ivec2 local = pixel - area.xy;

        if(all(greaterThanEqual(local, ivec2(0))) && all(lessThan(local, ivec2(area.z + 2))))
            return IblTexel(i, octahedralDecode(octahedralWrap((vec2(local) - 0.5) / float(area.z))));
    }

    return IblTexel(k_iblRectCount, vec3(0.0, 1.0, 0.0));
}

float iblRoughness(uint rect)
{
    return float(rect) / float(k_iblLevelCount - 1u);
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

vec3 sampleGgx(vec2 xi, float alpha2)
{
    float cosTheta = sqrt((1.0 - xi.y) / (1.0 + (alpha2 - 1.0) * xi.y));
    float sinTheta = sqrt(max(1.0 - cosTheta * cosTheta, 0.0));
    float phi = 2.0 * k_pi * xi.x;

    return vec3(sinTheta * cos(phi), sinTheta * sin(phi), cosTheta);
}

#endif
