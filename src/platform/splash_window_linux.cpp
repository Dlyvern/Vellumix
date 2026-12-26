#include "vellumix/platform/splash_window.hpp"

namespace vlx::platform
{
    std::unique_ptr<SplashWindow> SplashWindow::create(const SplashWindowDesc&)
    {
        return nullptr;
    }
} //namespace vlx::platform
