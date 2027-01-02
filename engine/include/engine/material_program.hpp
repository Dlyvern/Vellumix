#ifndef VLX_ENGINE_MATERIAL_PROGRAM_HPP
#define VLX_ENGINE_MATERIAL_PROGRAM_HPP

#include "vellumix/gpu/shader.hpp"

#include <cstddef>
#include <string>

namespace vlx::engine
{
    struct MaterialProgram
    {
        std::string setup;
        size_t valueCount{0};
        bool moves{false};
        gpu::Shader preview;
        gpu::Shader cutOut;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_MATERIAL_PROGRAM_HPP
