#ifndef VLX_UI_SELECTION_HPP
#define VLX_UI_SELECTION_HPP

#include <algorithm>
#include <cstddef>
#include <unordered_set>
#include <utility>
#include <vector>

namespace vlx::ui
{
    template<typename T>
    class Selection
    {
    public:
        bool selectOnly(T* item)
        {
            const bool wasOnly = m_items.size() == (item ? 1 : 0) && (!item || contains(item));
            const bool changed = !wasOnly || item != m_current;

            clear();

            if(item)
                m_items.insert(item);

            m_current = item;
            m_anchor = item;
            return changed;
        }

        bool toggle(T& item)
        {
            if(m_items.erase(&item) == 0)
                m_items.insert(&item);

            m_current = &item;
            m_anchor = &item;
            return true;
        }

        bool selectRange(T& item, const std::vector<T*>& shown, bool keepOthers)
        {
            const auto to = std::ranges::find(shown, &item);
            auto from = std::ranges::find(shown, m_anchor);

            if(to == shown.end())
                return selectOnly(&item);

            if(from == shown.end())
            {
                from = to;
                m_anchor = &item;
            }

            std::unordered_set<const T*> items(std::min(from, to), std::max(from, to) + 1);

            if(keepOthers)
                items.insert(m_items.begin(), m_items.end());

            const bool changed = &item != m_current || items != m_items;
            m_items = std::move(items);
            m_current = &item;
            return changed;
        }

        bool selectAll(const std::vector<T*>& shown)
        {
            std::unordered_set<const T*> items(shown.begin(), shown.end());
            const bool changed = items != m_items;
            m_items = std::move(items);
            return changed;
        }

        bool setCurrent(T& item)
        {
            return std::exchange(m_current, &item) != &item;
        }

        void forget(const T& item)
        {
            m_items.erase(&item);

            if(m_current == &item)
                m_current = nullptr;

            if(m_anchor == &item)
                m_anchor = nullptr;
        }

        void clear()
        {
            m_items.clear();
            m_current = nullptr;
            m_anchor = nullptr;
        }

        bool contains(const T* item) const
        {
            return m_items.contains(item);
        }

        size_t getCount() const
        {
            return m_items.size();
        }

        T* getCurrent() const
        {
            return m_current;
        }

    private:
        std::unordered_set<const T*> m_items;
        T* m_current{nullptr};
        T* m_anchor{nullptr};
    };
} //namespace vlx::ui

#endif //VLX_UI_SELECTION_HPP
