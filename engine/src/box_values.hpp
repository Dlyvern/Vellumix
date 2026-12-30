#ifndef VLX_ENGINE_BOX_VALUES_HPP
#define VLX_ENGINE_BOX_VALUES_HPP

#include "mesh_gpu_data.hpp"

#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

namespace vlx::engine
{
    class BoxValues
    {
    public:
        struct Range
        {
            uint32_t first{0};
            uint32_t count{0};

            bool operator==(const Range&) const = default;
        };

        Range replace(Range previous, std::span<const BoxValueGpuData> values);
        bool contains(Range range, std::span<const BoxValueGpuData> values) const;
        std::span<const BoxValueGpuData> getAll() const;

    private:
        std::vector<BoxValueGpuData> m_values;
        std::unordered_map<uint32_t, std::vector<uint32_t>> m_free;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_BOX_VALUES_HPP
