#include "box_values.hpp"

#include <algorithm>

namespace vlx::engine
{
    BoxValues::Range BoxValues::replace(Range previous, std::span<const BoxValueGpuData> values)
    {
        Range range = previous;

        if(previous.count != values.size())
        {
            if(previous.count > 0)
                m_free[previous.count].push_back(previous.first);

            range = {0, static_cast<uint32_t>(values.size())};

            if(values.empty())
                return range;

            if(const auto free = m_free.find(range.count); free != m_free.end() && !free->second.empty())
            {
                range.first = free->second.back();
                free->second.pop_back();
            }
            else
            {
                range.first = static_cast<uint32_t>(m_values.size());
                m_values.resize(m_values.size() + values.size());
            }
        }

        std::ranges::copy(values, m_values.begin() + range.first);
        return range;
    }

    bool BoxValues::contains(Range range, std::span<const BoxValueGpuData> values) const
    {
        return std::ranges::equal(getAll().subspan(range.first, range.count), values);
    }

    std::span<const BoxValueGpuData> BoxValues::getAll() const
    {
        return m_values;
    }
} //namespace vlx::engine
