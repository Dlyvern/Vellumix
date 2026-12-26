#include "vellumix/platform/clipboard.hpp"

#include "GLFW/glfw3.h"

namespace vlx::platform
{
    std::string getClipboardText()
    {
        const char* text = glfwGetClipboardString(nullptr);
        return text ? text : "";
    }

    void setClipboardText(const std::string& text)
    {
        glfwSetClipboardString(nullptr, text.c_str());
    }
} //namespace vlx::platform
