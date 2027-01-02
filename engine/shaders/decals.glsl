#ifndef VLX_DECALS_GLSL
#define VLX_DECALS_GLSL

#include "static_mesh.glsl"
#include "decal_layers.glsl"

const uint k_receivesNoDecals = 1u << 16u;

vec4 loadDecalPixel(uint index)
{
    return texelFetch(sampler2D(textures[index], samplers[k_samplerNearestClamp]), ivec2(gl_FragCoord.xy), 0);
}

void addDecal(inout MeshSurface mesh, DecalLayers layers)
{
    float uncovered = 1.0 - layers.color.a;
    mesh.surface.albedo = mesh.surface.albedo * uncovered + layers.color.rgb;
    mesh.surface.subsurface *= uncovered;
    mesh.emissive = mesh.emissive * (1.0 - layers.glow.a) + layers.glow.rgb;

    if(layers.slope.a > 0.0)
    {
        mesh.surface.normal = normalize(mix(mesh.surface.normal, mesh.surface.geometricNormal, layers.slope.a) + layers.slope.rgb);
        mesh.surface.openDirection = mesh.surface.normal;
    }

    vec3 values = vec3(mesh.surface.roughness, mesh.surface.metallic, mesh.surface.occlusion) * (1.0 - layers.roughness.a) + layers.roughness.rgb;
    mesh.surface.roughness = values.x;
    mesh.surface.metallic = values.y;
    mesh.surface.occlusion = values.z;
}

void applyDecals(inout MeshSurface mesh)
{
    if(pc.scene.decalColorTexture == k_noTexture || (inObjectFlags & k_receivesNoDecals) != 0u)
        return;

    DecalLayers layers;
    layers.color = loadDecalPixel(pc.scene.decalColorTexture);
    layers.slope = loadDecalPixel(pc.scene.decalSlopeTexture);
    layers.roughness = loadDecalPixel(pc.scene.decalRoughnessTexture);
    layers.glow = loadDecalPixel(pc.scene.decalGlowTexture);
    layers.glow.rgb = clamp(layers.glow.rgb, vec3(0.0), vec3(k_maxColor)) / pc.scene.exposure;

    addDecal(mesh, layers);
}

#endif
