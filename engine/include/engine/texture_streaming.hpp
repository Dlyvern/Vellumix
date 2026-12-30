#ifndef VLX_ENGINE_TEXTURE_STREAMING_HPP
#define VLX_ENGINE_TEXTURE_STREAMING_HPP

#include <cstdint>

namespace vlx::engine
{
    struct TextureStreamingSettings
    {
        bool enabled{true};
        int memoryMegabytes{0};

        bool operator==(const TextureStreamingSettings&) const = default;
    };

    struct TextureStreamingStats
    {
        uint32_t textures{0};
        uint32_t waiting{0};
        uint64_t loadedBytes{0};
        uint64_t wantedBytes{0};
        uint64_t fullBytes{0};
        uint64_t memoryLimit{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_TEXTURE_STREAMING_HPP
