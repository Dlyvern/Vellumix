#ifndef VLX_GPU_FORMAT_HPP
#define VLX_GPU_FORMAT_HPP

namespace vlx::gpu
{
    enum class Format
    {
        Undefined,
        BGRA8Srgb,
        D32Sfloat,
        RGBA8Srgb,
        RGBA8Unorm
    };
} //namespace vlx::gpu  

#endif //VLX_GPU_FORMAT_HPP