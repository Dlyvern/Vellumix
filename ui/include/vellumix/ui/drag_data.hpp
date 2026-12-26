#ifndef VLX_UI_DRAG_DATA_HPP
#define VLX_UI_DRAG_DATA_HPP

#include "icon_function.hpp"

#include <any>
#include <string>

namespace vlx::ui
{
    struct DragData
    {
        std::any value;
        std::string text;
        IconFunction icon{nullptr};

        template<typename T>
        const T* get() const
        {
            return std::any_cast<T>(&value);
        }
    };
} //namespace vlx::ui

#endif //VLX_UI_DRAG_DATA_HPP
