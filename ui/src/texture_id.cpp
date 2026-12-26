#include "texture_id.hpp"

#include <atomic>

namespace vlx::ui
{
    uint64_t makeTextureId()
    {
        static std::atomic<uint64_t> s_nextId{1};
        return s_nextId++;
    }
} //namespace vlx::ui
