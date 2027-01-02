#ifndef VLX_STATIC_MESH_SURFACE_GLSL
#define VLX_STATIC_MESH_SURFACE_GLSL

#include "decals.glsl"
#include "static_mesh.glsl"

struct MeshPixel
{
    vec3 color;
    vec2 normal;
    vec4 mirror;
    vec4 diffuse;
    vec2 smoothNormal;
    vec3 subsurface;
};

vec2 packNormal(vec3 normal)
{
    return octahedralEncode(normal) * 2.0 - 1.0;
}

vec3 packColor(vec3 color)
{
    return sqrt(clamp(color, vec3(0.0), vec3(1.0)));
}

MeshPixel shadeMeshSurface()
{
    MeshSurface mesh = loadMeshSurface();
    applyDecals(mesh);

    Surface surface = mesh.surface;
    Shading shading = makeShading(surface, pc.scene.cameraPosition);
    vec3 light = evaluateDirectLight(shading, surface, pc.scene, sunShadowOn(surface), gl_FragCoord.xy);

    MeshPixel pixel;
    pixel.color = min((light + mesh.emissive) * pc.scene.exposure, vec3(k_maxColor));
    pixel.normal = packNormal(surface.normal);
    pixel.mirror = vec4(packColor(shading.f0), surface.roughness);
    pixel.diffuse = vec4(packColor(surface.albedo * (1.0 - surface.metallic)), surface.occlusion);
    pixel.smoothNormal = packNormal(surface.geometricNormal);
    pixel.subsurface = packColor(surface.subsurface);
    return pixel;
}

#endif
