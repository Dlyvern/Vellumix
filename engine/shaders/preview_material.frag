#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "preview_floor.glsl"
#include "preview_translucent.glsl"
#include "static_mesh.glsl"

layout(location = 0) out vec4 outColor;

float lampOn(Surface surface)
{
    const float k_edgeSoftness = 0.1;
    const float k_normalOffset = 0.01;

    float facing = dot(surface.geometricNormal, pc.scene.sunDirection);

    if(facing < 0.0)
        return surface.shinesThrough ? 1.0 : 0.0;

    if(k_alphaMask)
        return previewShadow(pc.scene, surface.position + surface.geometricNormal * k_normalOffset);

    return min(facing / k_edgeSoftness, 1.0);
}

float opennessAboveFloor(vec3 position)
{
    float height = clamp(position.y / k_ballRadius, 0.0, 1.0);
    return 1.0 - pow(1.0 - height, 3.0);
}

vec3 mirroredFloorShare(Surface surface, Shading shading, float openness)
{
    vec3 mirrored = reflect(-shading.v, surface.normal);

    if(mirrored.y >= 0.0)
        return vec3(1.0);

    vec3 position = surface.position - mirrored * (max(surface.position.y, 0.0) / mirrored.y);
    vec3 share = floorIlluminanceAt(pc.scene, position) / max(floorIlluminance(pc.scene, 1.0, 1.0), vec3(1e-3));

    return mix(share, vec3(openness), shading.roughness);
}

void main()
{
    MeshSurface mesh = loadMeshSurface();
    Surface surface = mesh.surface;

    if(k_translucent)
    {
        outColor = vec4(min(translucentColor(mesh, lampOn(surface)), vec3(k_maxColor)), 1.0);
        return;
    }

    Shading shading = makeShading(surface, pc.scene.cameraPosition);
    SoftLight soft = evaluateSoftLight(makeSoftSurface(surface, shading), pc.scene);

    float openness = opennessAboveFloor(surface.position);
    vec3 light = evaluateDirectLight(shading, surface, pc.scene, lampOn(surface), gl_FragCoord.xy);
    light += (soft.total - soft.reflection) * openness + soft.reflection * mirroredFloorShare(surface, shading, openness);

    outColor = vec4(min((light + mesh.emissive) * pc.scene.exposure, vec3(k_maxColor)), 1.0);
}
