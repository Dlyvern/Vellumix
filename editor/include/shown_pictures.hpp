#ifndef VLX_EDITOR_SHOWN_PICTURES_HPP
#define VLX_EDITOR_SHOWN_PICTURES_HPP

#include "asset_pictures.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <utility>
#include <vector>

namespace vlx::editor
{
    class ShownPictures
    {
    public:
        template<typename View, typename FindAsset>
        void update(View& view, AssetPictures& pictures, FindAsset&& findAsset)
        {
            std::vector<size_t> shown;

            for(auto* item : view.getVisibleItems())
            {
                const auto index = static_cast<size_t>(item->getId());
                const std::filesystem::path* asset = findAsset(index);

                if(!asset)
                    continue;

                pictures.request(*asset);
                item->setBitmap(pictures.find(*asset));
                shown.push_back(index);
            }

            for(const size_t index : m_shown)
            {
                if(!std::ranges::binary_search(shown, index))
                    view.getItem(index).setBitmap(nullptr);
            }

            m_shown = std::move(shown);
        }

        template<typename View>
        void clear(View& view)
        {
            for(const size_t index : m_shown)
                view.getItem(index).setBitmap(nullptr);

            m_shown.clear();
        }

        void forget()
        {
            m_shown.clear();
        }

    private:
        std::vector<size_t> m_shown;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_SHOWN_PICTURES_HPP
