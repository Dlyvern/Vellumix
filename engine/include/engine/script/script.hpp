#ifndef VLX_ENGINE_SCRIPT_SCRIPT_HPP
#define VLX_ENGINE_SCRIPT_SCRIPT_HPP

#include "engine/entity.hpp"

namespace vlx::engine::script
{
    class Script
    {
    public:
        Script() = default;
        virtual ~Script() = default;
        Script(const Script&) = delete;
        Script& operator=(const Script&) = delete;

        virtual void onStart() {}
        virtual void onUpdate([[maybe_unused]] float deltaTime) {}

        bool needsToBeUpdated{true};

    protected:
        Entity entity() const { return m_entity; }
        Scene& scene() const { return *m_entity.getScene(); }

    private:
        friend class ScriptRunner;

        Entity m_entity;
    };
} //namespace vlx::engine::script

#endif //VLX_ENGINE_SCRIPT_SCRIPT_HPP