#ifndef VLX_GPU_COMMAND_QUEUE_HPP
#define VLX_GPU_COMMAND_QUEUE_HPP

#include "command_list.hpp"
#include "device.hpp"
#include "swapchain.hpp"
#include <memory>

namespace vlx::gpu
{
    class CommandQueue
    {
    public:
        static std::unique_ptr<CommandQueue> create(Device& device);
        ~CommandQueue();
        CommandQueue(const CommandQueue&) = delete;
        CommandQueue& operator=(const CommandQueue&) = delete;

        CommandList& begin();

        //Nullptr for offscreen
        void submit(CommandList& commands, Swapchain* presentTo = nullptr);

    private:
        struct Impl;
        explicit CommandQueue(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> m_impl;
    };

} //namespace vlx::gpu

#endif //VLX_GPU_COMMAND_QUEUE_HPP