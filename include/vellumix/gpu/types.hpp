#ifndef VLX_GPU_TYPES_HPP
#define VLX_GPU_TYPES_HPP

#include <cstdint>

namespace vlx::gpu
{
    struct Rect2D
    {
        int32_t x{0};
        int32_t y{0};
        uint32_t width{0};
        uint32_t height{0};
    };

} //namespace vlx::gpu

#endif //VLX_GPU_TYPES_HPP