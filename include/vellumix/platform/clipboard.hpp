#ifndef VLX_PLATFORM_CLIPBOARD_HPP
#define VLX_PLATFORM_CLIPBOARD_HPP

#include <string>

namespace vlx::platform
{
    std::string getClipboardText();
    void setClipboardText(const std::string& text);
} //namespace vlx::platform

#endif //VLX_PLATFORM_CLIPBOARD_HPP
