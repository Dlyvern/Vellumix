#ifndef VLX_MATERIAL_BOXES_GLSL
#define VLX_MATERIAL_BOXES_GLSL

struct BoxValue
{
    uint textureIndex;
    float red;
    float green;
    float blue;
};

struct TexturePlace
{
    vec2 uv;
    float repeat;
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer BoxValues
{
    BoxValue items[];
};

BoxValue loadBoxValue(MaterialData material, uint index)
{
    return BoxValues(findBoxValues()).items[material.firstBoxValue + index];
}

float readNumber(BoxValue value)
{
    return value.red;
}

vec3 readColor(BoxValue value)
{
    return vec3(value.red, value.green, value.blue);
}

vec4 readTexture(BoxValue value, TexturePlace place)
{
    if(value.textureIndex == k_noTexture)
        return vec4(readColor(value), 1.0);

    return sampleMaterialTexture(value.textureIndex, place.uv, place.repeat);
}

vec4 readNormalTexture(BoxValue value, TexturePlace place)
{
    if(value.textureIndex == k_noTexture)
        return vec4(0.0, 0.0, 1.0, 1.0);

    return vec4(sampleNormalTexture(value.textureIndex, place.uv, place.repeat), 1.0);
}

MaterialInputs makePlainInputs(MaterialData material)
{
    MaterialInputs inputs;
    inputs.baseColor = material.baseColorFactor.rgb;
    inputs.normal = vec3(0.0, 0.0, 1.0);
    inputs.hasNormal = false;
    inputs.roughness = material.roughness;
    inputs.metallic = material.metallic;
    inputs.occlusion = 1.0;
    inputs.emissive = material.emissive;
    inputs.subsurface = material.subsurfaceColor * material.subsurface;
    inputs.opacity = material.opacity;
    inputs.alpha = material.baseColorFactor.a;

    return inputs;
}

float limitNumber(float value, float largest)
{
    return isnan(value) ? 0.0 : clamp(value, 0.0, largest);
}

vec3 limitColor(vec3 color, float largest)
{
    return vec3(limitNumber(color.r, largest), limitNumber(color.g, largest), limitNumber(color.b, largest));
}

float mixBoxes(float a, float b, float amount)
{
    return mix(a, b, limitNumber(amount, 1.0));
}

vec3 mixBoxes(vec3 a, vec3 b, float amount)
{
    return mix(a, b, limitNumber(amount, 1.0));
}

vec2 runTime(float speed)
{
    const float k_timeLoop = 4096.0;
    const float k_fullTurn = 6.28318530718;

    float seconds = round(speed * k_timeLoop) / k_timeLoop * findMaterialTime();
    return vec2(seconds, 0.5 + 0.5 * sin(fract(seconds) * k_fullTurn));
}

TexturePlace moveTexture(vec2 uv, float sideways, float upAndDown, float repeat)
{
    return TexturePlace(uv * repeat + vec2(-sideways, upAndDown), repeat);
}

uvec2 scrambleCell(uvec2 cell)
{
    const uint k_factor = 1664525u;
    const uint k_offset = 1013904223u;

    cell = cell * k_factor + k_offset;

    for(int i = 0; i < 2; ++i)
    {
        cell.x += cell.y * k_factor;
        cell.y += cell.x * k_factor;
        cell ^= cell >> 16u;
    }

    return cell;
}

vec2 findCellSlope(ivec2 cell)
{
    const float k_largest = 16777215.0;
    return vec2(scrambleCell(uvec2(cell)) >> 8u) / k_largest * 2.0 - 1.0;
}

float makeNoiseLayer(vec2 place)
{
    vec2 corner = floor(place);
    vec2 inside = place - corner;
    vec2 share = inside * inside * inside * (inside * (inside * 6.0 - 15.0) + 10.0);
    ivec2 cell = ivec2(corner);

    float bottomLeft = dot(findCellSlope(cell), inside);
    float bottomRight = dot(findCellSlope(cell + ivec2(1, 0)), inside - vec2(1.0, 0.0));
    float topLeft = dot(findCellSlope(cell + ivec2(0, 1)), inside - vec2(0.0, 1.0));
    float topRight = dot(findCellSlope(cell + ivec2(1, 1)), inside - vec2(1.0, 1.0));

    return mix(mix(bottomLeft, bottomRight, share.x), mix(topLeft, topRight, share.x), share.y);
}

float makeNoise(float size, TexturePlace place, float uvStep)
{
    const int k_layers = 4;
    const float k_smallestSize = 0.01;
    const float k_farthest = 1e6;
    const float k_finestPixel = 0.5;
    const mat2 k_turnAndDouble = mat2(1.6, -1.2, 1.2, 1.6);
    const vec2 k_nextLayer = vec2(17.3, 31.7);

    float cellsPerUv = 1.0 / max(size, k_smallestSize);
    float cellsPerPixel = uvStep * abs(place.repeat) * cellsPerUv;
    vec2 point = clamp(place.uv * cellsPerUv, vec2(-k_farthest), vec2(k_farthest));
    float strength = 1.0;
    float noise = 0.5;

    for(int layer = 0; layer < k_layers && cellsPerPixel < 1.0; ++layer)
    {
        noise += strength * (1.0 - smoothstep(k_finestPixel, 1.0, cellsPerPixel)) * makeNoiseLayer(point);
        point = k_turnAndDouble * point + k_nextLayer;
        cellsPerPixel *= 2.0;
        strength *= 0.5;
    }

    return smoothstep(-0.2, 1.2, noise);
}

float makeEdgeGlow(float sharpness)
{
    const float k_smallestEdge = 1e-4;
    return pow(clamp(1.0 - findFacing(), k_smallestEdge, 1.0), max(sharpness, 0.0));
}

MaterialInputs limitInputs(MaterialInputs inputs)
{
    const float k_smallestNormal = 1e-4;
    const float k_largestNormal = 1e4;

    float normalLength = length(inputs.normal);

    if(!(normalLength > k_smallestNormal && normalLength < k_largestNormal))
        inputs.hasNormal = false;

    inputs.baseColor = limitColor(inputs.baseColor, 1.0);
    inputs.roughness = limitNumber(inputs.roughness, 1.0);
    inputs.metallic = limitNumber(inputs.metallic, 1.0);
    inputs.occlusion = limitNumber(inputs.occlusion, 1.0);
    inputs.emissive = limitColor(inputs.emissive, findBrightestGlow());
    inputs.subsurface = limitColor(inputs.subsurface, 1.0);
    inputs.opacity = limitNumber(inputs.opacity, 1.0);

    return inputs;
}

#endif
