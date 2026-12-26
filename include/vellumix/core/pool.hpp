#ifndef VLX_CORE_POOL_HPP
#define VLX_CORE_POOL_HPP

#include <vector>
#include <cstdint>
#include <optional>
#include <utility>

namespace vlx::core
{
    template <typename T, typename HandleT>
    class Pool
    {
    public:
        HandleT add(T value)
        {
            uint32_t index;

            if (!m_free.empty())
            {
                index = m_free.back();
                m_free.pop_back();
            }
            else
            {
                index = static_cast<uint32_t>(m_slots.size());
                m_slots.emplace_back();
            }

            m_slots[index].value = std::move(value);
            m_slots[index].alive = true;

            return HandleT{index, m_slots[index].generation};
        }

        T* get(HandleT handle)
        {
            if (handle.index >= m_slots.size())
                return nullptr;

            Slot& slot = m_slots[handle.index];

            return (slot.alive && slot.generation == handle.generation) ? &slot.value : nullptr;
        }

        const T* get(HandleT handle) const
        {
            if (handle.index >= m_slots.size())
                return nullptr;

            const Slot& slot = m_slots[handle.index];

            return (slot.alive && slot.generation == handle.generation) ? &slot.value : nullptr;
        }

        void remove(HandleT handle)
        {
            if (detach(handle))
                reuse(handle.index);
        }

        std::optional<T> detach(HandleT handle)
        {
            if (!get(handle))
                return std::nullopt;

            Slot& slot = m_slots[handle.index];
            std::optional<T> value = std::exchange(slot.value, T{});

            slot.alive = false;
            slot.generation++;      // old handles stop matching
            return value;
        }

        void reuse(uint32_t index)
        {
            m_free.push_back(index);
        }

        void clear()
        {
            for (uint32_t index = static_cast<uint32_t>(m_slots.size()); index-- > 0;)
                remove(HandleT{index, m_slots[index].generation});
        }

        template <typename Fn>
        void forEach(Fn&& fn)
        {
            for (Slot& slot : m_slots)
                if (slot.alive)
                    fn(slot.value);
        }

        template <typename Fn>
        void forEachWithHandle(Fn&& fn)
        {
            for (uint32_t index = 0; index < m_slots.size(); ++index)
            {
                Slot& slot = m_slots[index];

                if (slot.alive)
                    fn(HandleT{index, slot.generation}, slot.value);
            }
        }

        uint32_t getCount() const
        {
            return static_cast<uint32_t>(m_slots.size() - m_free.size());
        }

    private:
        struct Slot
        {
            T value{};
            uint32_t generation{1};
            bool alive{false};
        };

        std::vector<Slot> m_slots;
        std::vector<uint32_t> m_free;
    };
} //namespace vlx::core

#endif //VLX_CORE_POOL_HPP