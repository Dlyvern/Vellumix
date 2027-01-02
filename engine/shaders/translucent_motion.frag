#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
#extension GL_GOOGLE_include_directive : require

#include "translucent.glsl"

layout(location = 5) in vec3 inNow;
layout(location = 6) in vec3 inBefore;

layout(location = 0) out vec4 outMotion;
layout(location = 1) out vec4 outDepth;
layout(location = 2) out vec4 outDoubt;

const uint k_guesses = 3u;
const float k_sharpRoughness = 0.05;
const float k_blurredRoughness = 0.3;
const float k_visibleShift = 1.0;
const float k_blurredDoubt = 0.3;
const float k_bentDoubt = 0.3;
const float k_strongestLens = 4.0;
const float k_leastForward = 0.01;
const float k_sameFace = 1e-6;

struct Behind
{
    vec2 shift;
    vec2 solidShift;
};

vec2 loadSolidShift(vec2 pixel, vec2 size)
{
    return texelFetch(sampler2D(textures[pc.pictureTexture], samplers[k_samplerNearestClamp]), ivec2(clamp(pixel, vec2(0.0), size - 1.0)), 0).rg * size;
}

vec2 turnOnScreen(vec4 clip, vec4 turned, vec2 size)
{
    return (turned.xy * clip.w - clip.xy * turned.w) / (clip.w * clip.w) * 0.5 * size;
}

Behind findBentBehind(BentRay ray, vec2 own, vec2 size)
{
    vec4 exitClip = pc.viewProjection * vec4(ray.exit, 1.0);
    vec4 directionClip = pc.viewProjection * vec4(ray.direction, 0.0);
    vec4 exitX = dFdx(exitClip);
    vec4 exitY = dFdy(exitClip);
    vec4 directionX = dFdx(directionClip);
    vec4 directionY = dFdy(directionClip);

    if(directionClip.w < k_leastForward)
        return Behind(own, own);

    Background background = makeBackground();
    vec2 pixel = gl_FragCoord.xy;
    vec4 shown = directionClip;
    float nearness = 0.0;

    for(uint i = 0u; i < k_guesses; ++i)
    {
        float closeness = loadCloseness(background, pixel / size);
        nearness = directionClip.w * closeness / max(1.0 - exitClip.w * closeness, 1e-3);
        shown = exitClip * nearness + directionClip;
        pixel = (shown.xy / shown.w * 0.5 + 0.5) * size;
    }

    vec2 solidShift = loadSolidShift(pixel, size);
    vec2 apart = solidShift - own;
    mat2 lens = mat2(turnOnScreen(shown, exitX * nearness + directionX, size), turnOnScreen(shown, exitY * nearness + directionY, size));

    if(abs(determinant(lens)) < 1e-4)
        return Behind(own, solidShift);

    vec2 seen = inverse(lens) * apart;
    seen *= min(1.0, k_strongestLens * length(apart) / max(length(seen), 1e-6));

    return Behind(own + seen, solidShift);
}

void main()
{
    MaterialData material = pc.materials.items[inMaterialIndex];
    MeshSurface mesh = loadMeshSurface();
    Surface surface = mesh.surface;
    Curvature curvature = findCurvature(surface.geometricNormal, inWorldPosition);
    Shading shading = makeTranslucentShading(material, surface);

    vec2 size = vec2(textureSize(sampler2D(textures[pc.pictureTexture], samplers[k_samplerNearestClamp]), 0));
    vec2 own = (inNow.xy / inNow.z - inBefore.xy / inBefore.z) * 0.5 * size;
    vec2 solidShift = loadSolidShift(gl_FragCoord.xy, size);
    Behind behind = Behind(solidShift, solidShift);

    vec3 passedOnce = 1.0 - findMirrorShare(shading.f0, shading.roughness, shading.n, shading.v);
    vec3 passed = passedOnce * (1.0 - mesh.opacity);
    float added = 1.0 - max(passed.r, max(passed.g, passed.b));
    bool bends = isPart(k_nearestWall);

    if(bends)
    {
        BentRay ray = bendRay(inWorldPosition, shading.v, surface.normal, surface.geometricNormal, curvature, material.refraction, material.thickness);
        behind = findBentBehind(ray, own, size);
        passed *= passedOnce * tintAlong(material.tint, ray.pathShare);

        if(gl_FragCoord.z > loadNearestFace() + k_sameFace)
            discard;
    }
    else
        passed *= tintOfWall(material);

    float seen = max(passed.r, max(passed.g, passed.b));
    float sharp = seen * (1.0 - smoothstep(k_sharpRoughness, k_blurredRoughness, surface.roughness));
    bool followsSurface = sharp < added;
    bool keepsSolid = !followsSurface && !bends;

    float other = (followsSurface ? mix(sharp, seen, k_blurredDoubt) : added) / max(seen + added, 1e-4);

    if(bends && !followsSurface)
        other = max(other, k_bentDoubt);

    float doubt = other * clamp(length(own - behind.solidShift) / k_visibleShift, 0.0, 1.0);
    float share = keepsSolid ? 0.0 : 1.0;

    outMotion = vec4((followsSurface ? own : behind.shift) / size, 0.0, 1.0) * share;
    outDepth = vec4(gl_FragCoord.z, 0.0, 0.0, 1.0) * share;
    outDoubt = vec4(doubt, 0.0, 0.0, keepsSolid ? other : 1.0);
}
