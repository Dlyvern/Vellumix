#ifndef VLX_GPU_COMMAND_LIST_HPP
#define VLX_GPU_COMMAND_LIST_HPP

#include <memory>

#include "texture.hpp"

namespace vlx::gpu
{
    struct ClearColor 
    { 
        float r{0};
        float g{0};
        float b{0};
        float a{1};
    };

    class CommandList
    {
    public:
        struct Impl;
        explicit CommandList(std::unique_ptr<Impl> impl);
        ~CommandList();
        CommandList(const CommandList&) = delete;
        CommandList& operator=(const CommandList&) = delete;

        void beginRendering(TextureHandle target, const ClearColor& clear);
        void endRendering();


        Impl& impl();

    private:
        std::unique_ptr<Impl> m_impl{nullptr};
    };
} //namespace vlx::gpu

#endif //VLX_GPU_COMMAND_LIST_HPP