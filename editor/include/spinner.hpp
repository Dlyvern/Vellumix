#ifndef VLX_EDITOR_SPINNER_HPP
#define VLX_EDITOR_SPINNER_HPP

#include "engine/script/script.hpp"

#include "vellumix/math/math.hpp"

namespace vlx::editor
{
    class Spinner : public engine::script::Script
    {
    public:
        void onUpdate(float deltaTime) override
        {
            auto& rotation = entity().transform().rotation;
            rotation = math::normalize(rotation * math::angleAxis(deltaTime, {0.0f, 1.0f, 0.0f}));
        }
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_SPINNER_HPP
