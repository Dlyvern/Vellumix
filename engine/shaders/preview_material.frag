#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "decals.glsl"
#include "preview_floor.glsl"
#include "preview_translucent.glsl"
#include "static_mesh.glsl"

layout(constant_id = 4) const bool k_decal = false;

layout(location = 0) out vec4 outColor;

uint findShapeTexture(MaterialData material)
{
    if(material.baseColorTexture != k_noTexture)
        return material.baseColorTexture;

    return material.normalTexture != k_noTexture ? material.normalTexture : material.ormTexture;
}

vec2 findPictureShape(MaterialData material)
{
    vec2 size = material.repeat;
    uint shapeTexture = findShapeTexture(material);

    if(shapeTexture != k_noTexture)
        size *= getTiledSize(shapeTexture);

    return size / max(size.x, size.y);
}

MeshSurface loadBareBall()
{
    const vec3 k_color = vec3(0.3);
    const float k_roughness = 0.5;

    Surface surface;
    surface.albedo = k_color;
    surface.shinesThrough = false;
    surface.subsurface = vec3(0.0);
    surface.geometricNormal = normalize(inNormal);
    surface.normal = surface.geometricNormal;
    surface.openDirection = surface.geometricNormal;
    surface.position = inWorldPosition;
    surface.roughness = k_roughness;
    surface.metallic = 0.0;
    surface.occlusion = 1.0;

    return MeshSurface(surface, vec3(0.0), 1.0);
}

MeshSurface loadBallWithDecal()
{
    const float k_largestSide = 0.7;

    MaterialData material = pc.materials.items[inMaterialIndex];
    vec3 center = vec3(0.0, k_ballRadius, 0.0);
    vec3 facing = normalize(pc.scene.cameraPosition - center);
    vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), facing));
    vec3 up = cross(facing, right);
    vec3 offset = inWorldPosition - center;
    vec2 place = vec2(dot(offset, right), dot(offset, up)) / (k_largestSide * findPictureShape(material));

    MaterialInputs inputs = loadMaterialInputs(material, vec2(place.x + 0.5, 0.5 - place.y) * material.repeat);
    bool isCovered = dot(offset, facing) > 0.0 && all(lessThan(abs(place), vec2(0.5)));
    float share = isCovered ? clamp(inputs.alpha * inputs.opacity, 0.0, 1.0) : 0.0;

    MeshSurface mesh = loadBareBall();
    addDecal(mesh, makeDecalLayers(material, inputs, right, up, share));
    return mesh;
}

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
    MeshSurface mesh;

    if(k_decal)
        mesh = loadBallWithDecal();
    else
        mesh = loadMeshSurface();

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
