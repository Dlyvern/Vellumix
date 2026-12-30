#include "vellumix/gpu/shader.hpp"

#include "vellumix/core/hash.hpp"

#include <utility>

namespace vlx::gpu
{
    Shader::Shader(std::vector<uint32_t> code)
    {
        if(code.empty())
            return;

        core::Hash hash;

        for(const uint32_t word : code)
            hash.add(word);

        m_id = hash.get();
        m_code = std::make_shared<const std::vector<uint32_t>>(std::move(code));
    }

    bool Shader::empty() const
    {
        return !m_code;
    }

    std::span<const uint32_t> Shader::getCode() const
    {
        return m_code ? std::span<const uint32_t>(*m_code) : std::span<const uint32_t>();
    }

    uint64_t Shader::getId() const
    {
        return m_id;
    }

    bool Shader::operator==(const Shader& other) const
    {
        return m_id == other.m_id && getCode().size() == other.getCode().size();
    }
} //namespace vlx::gpu
