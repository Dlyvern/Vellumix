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
        RGBA8Unorm,
        RGBA16Sfloat,
        R8Unorm,
        R32Uint,
        BC1Unorm,
        BC1Srgb,
        BC3Unorm,
        BC3Srgb,
        BC5Unorm,
        BC7Unorm,
        BC7Srgb
    };

    constexpr Format toSrgb(Format format)
    {
        switch (format)
        {
            case Format::RGBA8Unorm: return Format::RGBA8Srgb;
            case Format::BC1Unorm: return Format::BC1Srgb;
            case Format::BC3Unorm: return Format::BC3Srgb;
            case Format::BC7Unorm: return Format::BC7Srgb;
            default: return format;
        }
    }
} //namespace vlx::gpu  

#endif //VLX_GPU_FORMAT_HPP