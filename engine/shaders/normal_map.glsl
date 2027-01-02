#ifndef VLX_NORMAL_MAP_GLSL
#define VLX_NORMAL_MAP_GLSL

vec3 applyNormalMap(vec3 n, vec3 sampled, vec3 dpdx, vec3 dpdy, vec2 duvdx, vec2 duvdy)
{
    vec3 dpdyPerp = cross(dpdy, n);
    vec3 dpdxPerp = cross(n, dpdx);
    vec3 t = dpdyPerp * duvdx.x + dpdxPerp * duvdy.x;
    vec3 b = dpdyPerp * duvdx.y + dpdxPerp * duvdy.y;

    float lengthSquared = max(dot(t, t), dot(b, b));

    if(lengthSquared <= 0.0)
        return n;

    float scale = inversesqrt(lengthSquared);
    return normalize(mat3(t * scale, b * scale, n) * sampled);
}

#endif
