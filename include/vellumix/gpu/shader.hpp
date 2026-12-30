#ifndef VLX_GPU_SHADER_HPP
#define VLX_GPU_SHADER_HPP

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace vlx::gpu
{
    class Shader
    {
    public:
        Shader() = default;
        explicit Shader(std::vector<uint32_t> code);

        bool empty() const;
        std::span<const uint32_t> getCode() const;
        uint64_t getId() const;

        bool operator==(const Shader& other) const;

    private:
        std::shared_ptr<const std::vector<uint32_t>> m_code;
        uint64_t m_id{0};
    };
} //namespace vlx::gpu

#endif //VLX_GPU_SHADER_HPP
