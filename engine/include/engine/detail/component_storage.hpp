#ifndef VLX_ENGINE_DETAIL_COMPONENT_STORAGE_HPP
#define VLX_ENGINE_DETAIL_COMPONENT_STORAGE_HPP

#include "engine/entity_id.hpp"

#include <cstdint>
#include <span>
#include <utility>
#include <vector>
#include <memory>

// Internal: used by Scene's templates, not meant to be used directly
namespace vlx::engine::detail
{
    struct IComponentStorage
    {
        virtual ~IComponentStorage() = default;
        virtual void remove(EntityId entity) = 0;
        virtual std::unique_ptr<IComponentStorage> clone() const = 0;
        virtual bool contains(EntityId entity) const = 0;
        virtual void copyTo(std::unique_ptr<IComponentStorage>& target, EntityId source, EntityId entity) const = 0;
    };

    // Sparse set: components packed in m_dense, m_sparse maps entity index -> position in m_dense
    template<typename T>
    class ComponentStorage : public IComponentStorage
    {
    public:
        std::unique_ptr<IComponentStorage> clone() const override
        {
            return std::make_unique<ComponentStorage<T>>(*this);
        }

        bool contains(EntityId entity) const override
        {
            return findPosition(entity) != k_none;
        }

        void copyTo(std::unique_ptr<IComponentStorage>& target, EntityId source, EntityId entity) const override
        {
            const uint32_t position = findPosition(source);

            if(position == k_none)
                return;

            if(!target)
                target = std::make_unique<ComponentStorage<T>>();

            T value = m_dense[position];
            static_cast<ComponentStorage<T>&>(*target).add(entity, std::move(value));
        }

        T& add(EntityId entity, T value)
        {
            if(T* existing = get(entity))
            {
                *existing = std::move(value);
                return *existing;
            }

            if(entity.index >= m_sparse.size())
                m_sparse.resize(entity.index + 1, k_none);

            m_sparse[entity.index] = static_cast<uint32_t>(m_dense.size());
            m_entities.push_back(entity);
            m_dense.push_back(std::move(value));

            return m_dense.back();
        }

        T* get(EntityId entity)
        {
            const uint32_t position = findPosition(entity);
            return position != k_none ? &m_dense[position] : nullptr;
        }

        void remove(EntityId entity) override
        {
            if(!get(entity))
                return;

            const uint32_t position = m_sparse[entity.index];
            const uint32_t last = static_cast<uint32_t>(m_dense.size() - 1);

            // Swap with the last one, so the array stays packed
            if(position != last)
            {
                m_dense[position] = std::move(m_dense[last]);
                m_entities[position] = m_entities[last];
                m_sparse[m_entities[position].index] = position;
            }

            m_dense.pop_back();
            m_entities.pop_back();
            m_sparse[entity.index] = k_none;
        }

        // fn(EntityId, T&). Do not add or remove T inside fn
        template<typename Fn>
        void each(Fn&& fn)
        {
            for(size_t index = 0; index < m_dense.size(); ++index)
                fn(m_entities[index], m_dense[index]);
        }

        std::span<const EntityId> getEntities() const { return m_entities; }
        std::span<const T> getComponents() const { return m_dense; }

    private:
        static constexpr uint32_t k_none = UINT32_MAX;

        uint32_t findPosition(EntityId entity) const
        {
            if(entity.index >= m_sparse.size())
                return k_none;

            const uint32_t position = m_sparse[entity.index];

            // Same index but other generation means an old, destroyed entity
            return position != k_none && m_entities[position].generation == entity.generation ? position : k_none;
        }

        std::vector<uint32_t> m_sparse;
        std::vector<EntityId> m_entities;
        std::vector<T> m_dense;
    };
} //namespace vlx::engine::detail

#endif //VLX_ENGINE_DETAIL_COMPONENT_STORAGE_HPP
