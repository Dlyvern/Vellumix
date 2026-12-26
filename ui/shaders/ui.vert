#version 460
#extension GL_EXT_buffer_reference : require

layout(location = 0) out vec2 outUv;
layout(location = 1) out vec4 outColor;
layout(location = 2) out vec2 outLocal;
layout(location = 3) out flat vec4 outShape;
layout(location = 4) out flat uint outTexture;
layout(location = 5) out flat uint outTextureKind;

const uint k_missingTexture = 3u;

const vec2 k_corners[6] = vec2[](vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(1.0, 1.0), vec2(1.0, 1.0), vec2(0.0, 1.0), vec2(0.0, 0.0));

struct Quad
{
    vec2 minimum;
    vec2 maximum;
    vec2 uvMin;
    vec2 uvMax;
    vec2 center;
    vec2 halfSize;
    float radius;
    float thickness;
    uint startColor;
    uint endColor;
    uint gradientAxis;
    uint source;
};

struct Source
{
    uint textureIndex;
    uint textureKind;
};

layout(buffer_reference, std430, buffer_reference_align = 8) readonly buffer Quads
{
    Quad values[];
};

layout(buffer_reference, std430, buffer_reference_align = 8) readonly buffer Sources
{
    Source values[];
};

layout(push_constant) uniform PushConstants
{
    vec2 scale;
    Quads quads;
    Sources sources;
} pc;

void main()
{
    Quad quad = pc.quads.values[gl_VertexIndex / 6];
    Source source = pc.sources.values[quad.source];

    vec2 corner = k_corners[gl_VertexIndex % 6];
    bvec2 atEnd = equal(corner, vec2(1.0));
    vec2 position = mix(quad.minimum, quad.maximum, atEnd);

    outUv = mix(quad.uvMin, quad.uvMax, atEnd);
    outColor = unpackUnorm4x8(corner[quad.gradientAxis] == 1.0 ? quad.endColor : quad.startColor);
    outLocal = position - quad.center;
    outShape = vec4(quad.halfSize, quad.radius, quad.thickness);
    outTexture = source.textureIndex;
    outTextureKind = source.textureKind;
    gl_Position = source.textureKind == k_missingTexture ? vec4(0.0) : vec4(position * pc.scale - 1.0, 0.0, 1.0);
}
