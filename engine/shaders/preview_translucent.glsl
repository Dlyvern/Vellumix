#ifndef VLX_PREVIEW_TRANSLUCENT_GLSL
#define VLX_PREVIEW_TRANSLUCENT_GLSL

#include "preview_floor.glsl"
#include "translucent.glsl"

layout(constant_id = 3) const bool k_translucent = false;

vec3 findSide(vec3 direction)
{
    return normalize(cross(direction, abs(direction.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
}

vec3 addFarWall(vec3 color, vec3 start, vec3 direction, float brightest)
{
    if(pc.pictureTexture == k_noTexture)
        return color;

    vec3 offset = start - vec3(0.0, k_ballRadius, 0.0);
    float along = dot(offset, direction);
    float way = sqrt(max(along * along - dot(offset, offset) + k_ballRadius * k_ballRadius, 0.0)) - along;
    vec4 clip = pc.viewProjection * vec4(start + direction * way, 1.0);
    vec4 wall = textureLod(sampler2D(textures[pc.pictureTexture], samplers[k_samplerLinearClamp]), clip.xy / clip.w * 0.5 + 0.5, 0.0);

    return color * (1.0 - wall.a) + min(wall.rgb, vec3(brightest));
}

vec3 lookThroughBall(vec3 start, vec3 direction, float spread)
{
    const uint k_rayCount = 64u;
    const float k_goldenAngle = 2.39996323;
    const float k_gapShare = 0.6;
    const float k_widestSharp = 0.02;

    float brightest = max(k_widestSharp / max(spread, 1e-4), 1.0);
    vec3 floorRadiance = floorIlluminance(pc.scene, 1.0, 1.0);
    vec3 side = findSide(direction);
    vec3 up = cross(side, direction);
    vec3 sum = vec3(0.0);

    for(uint i = 0u; i < k_rayCount; ++i)
    {
        float angle = float(i) * k_goldenAngle;
        float radius = spread * sqrt(-2.0 * log(1.0 - (float(i) + 0.5) / float(k_rayCount)));
        vec3 ray = normalize(direction + (side * cos(angle) + up * sin(angle)) * radius);
        sum += addFarWall(lookIntoStudio(start, ray, spread * k_gapShare, floorRadiance, pc.scene.exposure), start, ray, brightest);
    }

    return sum / float(k_rayCount);
}

vec3 mirroredTilesShare(Surface surface, Shading shading, float turnPerPixel)
{
    vec3 mirrored = reflect(-shading.v, surface.normal);

    if(mirrored.y >= 0.0)
        return vec3(1.0);

    float way = max(surface.position.y, 0.0) / -mirrored.y;
    vec3 position = surface.position + mirrored * way;
    vec2 width = vec2(2.0 * way * (turnPerPixel + shading.roughness * shading.roughness));

    return mix(vec3(1.0), tiledAlbedo(position, width) / k_floorAlbedo, floorShare(position));
}

vec3 translucentColor(MeshSurface mesh, float lampShare)
{
    const float k_ballWidth = 2.0 * k_ballRadius;
    const float k_ownBody = 1.1;

    MaterialData material = pc.materials.items[inMaterialIndex];
    Surface surface = mesh.surface;
    Shading shading = makeTranslucentShading(material, surface);
    float turnPerPixel = max(length(dFdx(surface.normal)), length(dFdy(surface.normal)));
    float cosine = dot(shading.v, surface.geometricNormal);

    if(!gl_FrontFacing && k_ballWidth * cosine * cosine <= material.thickness * k_ownBody)
        discard;

    vec3 start = surface.position;
    vec3 direction = -shading.v;
    vec3 passedOnce = 1.0 - findMirrorShare(shading.f0, shading.roughness, shading.n, shading.v);
    vec3 passed = passedOnce * (1.0 - mesh.opacity);
    float spread = 0.5 * surface.roughness * surface.roughness;

    if(gl_FrontFacing && material.thickness > 0.0 && material.refraction > 1.0)
    {
        vec3 side = findSide(surface.geometricNormal);
        Curvature curvature = Curvature(vec3[2](side, cross(surface.geometricNormal, side)), vec2(1.0 / k_ballRadius));
        BentRay ray = bendRay(start, shading.v, surface.normal, surface.geometricNormal, curvature, material.refraction, min(material.thickness, k_ballWidth));

        start = ray.exit;
        direction = ray.direction;
        passed *= passedOnce * tintAlong(material.tint, ray.pathShare);
        spread += (material.refraction - 1.0) * turnPerPixel;
    }
    else
    {
        passed *= tintOfWall(material);
    }

    SoftSurface soft = makeSoftSurface(surface, shading);
    shading.diffuseColor *= mesh.opacity;
    soft.diffuse *= mesh.opacity;

    SoftLight softLight = evaluateSoftLight(soft, pc.scene);
    vec3 light = evaluateDirectLight(shading, surface, pc.scene, lampShare, gl_FragCoord.xy);
    light += softLight.total - softLight.reflection + softLight.reflection * mirroredTilesShare(surface, shading, turnPerPixel);

    return (light + mesh.emissive) * pc.scene.exposure + passed * lookThroughBall(start, direction, spread);
}

#endif
