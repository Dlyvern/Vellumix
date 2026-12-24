#ifndef VLX_OCTAHEDRAL_GLSL
#define VLX_OCTAHEDRAL_GLSL

vec2 octahedralEncode(vec3 direction)
{
    vec3 n = direction / (abs(direction.x) + abs(direction.y) + abs(direction.z));
    vec2 uv = n.xz;

    if(n.y < 0.0)
        uv = (1.0 - abs(uv.yx)) * vec2(uv.x >= 0.0 ? 1.0 : -1.0, uv.y >= 0.0 ? 1.0 : -1.0);

    return uv * 0.5 + 0.5;
}

vec3 octahedralPoint(vec2 uv)
{
    vec2 p = uv * 2.0 - 1.0;
    vec3 n = vec3(p.x, 1.0 - abs(p.x) - abs(p.y), p.y);
    float t = max(-n.y, 0.0);

    n.x += n.x >= 0.0 ? -t : t;
    n.z += n.z >= 0.0 ? -t : t;

    return n;
}

vec3 octahedralDecode(vec2 uv)
{
    return normalize(octahedralPoint(uv));
}

float octahedralSolidAngleWeight(vec2 uv)
{
    vec3 n = octahedralPoint(uv);
    float lengthSquared = dot(n, n);

    return 1.0 / (lengthSquared * sqrt(lengthSquared));
}

vec2 octahedralWrap(vec2 uv)
{
    if(uv.x < 0.0 || uv.x > 1.0)
    {
        uv.x = uv.x < 0.0 ? -uv.x : 2.0 - uv.x;
        uv.y = 1.0 - uv.y;
    }

    if(uv.y < 0.0 || uv.y > 1.0)
    {
        uv.y = uv.y < 0.0 ? -uv.y : 2.0 - uv.y;
        uv.x = 1.0 - uv.x;
    }

    return uv;
}

#endif
