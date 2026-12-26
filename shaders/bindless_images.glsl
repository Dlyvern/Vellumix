#ifndef VLX_BINDLESS_IMAGES_GLSL
#define VLX_BINDLESS_IMAGES_GLSL

layout(set = 0, binding = 2, r8) uniform image2D imagesR8[];
layout(set = 0, binding = 2, rgba8) uniform image2D imagesRgba8[];
layout(set = 0, binding = 2, r16f) uniform image2D imagesR16f[];
layout(set = 0, binding = 2, rg16f) uniform image2D imagesRg16f[];
layout(set = 0, binding = 2, rgba16f) uniform image2D imagesRgba16f[];
layout(set = 0, binding = 2, r32f) uniform image2D imagesR32f[];
layout(set = 0, binding = 2, r32ui) uniform uimage2D imagesR32ui[];

#endif
