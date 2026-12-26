#ifndef VLX_PLATFORM_SPLASH_WINDOW_HPP
#define VLX_PLATFORM_SPLASH_WINDOW_HPP

#include "vellumix/platform/window.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace vlx::platform
{
    struct SplashWindowDesc
    {
        std::string title;
        uint32_t width{480};
        uint32_t height{180};
        NativeWindowHandle sameMonitorAs;
        bool focusOnShow{true};
    };

    class SplashWindow
    {
    public:
        static std::unique_ptr<SplashWindow> create(const SplashWindowDesc& desc);

        SplashWindow() = default;
        virtual ~SplashWindow() = default;
        SplashWindow(const SplashWindow&) = delete;
        SplashWindow& operator=(const SplashWindow&) = delete;

        virtual float getContentScale() const = 0;
        virtual uint32_t getPixelWidth() const = 0;
        virtual uint32_t getPixelHeight() const = 0;

        virtual void show(std::vector<uint32_t> pixels) = 0;
        virtual void waitEvents(double timeoutSeconds) = 0;
    };
} //namespace vlx::platform

#endif //VLX_PLATFORM_SPLASH_WINDOW_HPP
