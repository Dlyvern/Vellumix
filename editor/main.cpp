#include "vellumix/gpu/command_queue.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/swapchain.hpp"
#include "vellumix/platform/window.hpp"

int main()
{
    vlx::platform::WindowDesc windowDesc;

    auto window = vlx::platform::Window::create(windowDesc);

    if(!window)
        return 1;

    //If device creation takes a long time, user just see freezed window, hide it
    window->hide();

    vlx::gpu::DeviceDesc desc;
    desc.applicationName = "Vellumix Editor";
#ifdef VLX_DEBUG
    desc.useValidation = true;
#endif

    auto device = vlx::gpu::Device::create(desc);

    if(!device)
        return 1;

    auto queue = vlx::gpu::CommandQueue::create(*device);

    if(!queue)
        return 1;

    auto swapchain = vlx::gpu::Swapchain::create(*device, *window);

    if(!swapchain)
        return 1;

    window->show();

    while(!window->shouldClose())
    {
        if (window->isMinimized())
        {
            window->waitEvents(0.5);
            continue;
        }

        if (window->isFocused())
            window->pollEvents();
        else
            window->waitEvents(0.1);

        auto& commands = queue->begin();

        auto backbuffer = swapchain->acquireImage();

        if(!backbuffer.valid())
            continue;

        commands.beginRendering(backbuffer,  {0.1f, 0.1f, 0.12f, 1.0f});
        commands.endRendering();

        queue->submit(commands, swapchain.get());

        swapchain->present();
    }
}