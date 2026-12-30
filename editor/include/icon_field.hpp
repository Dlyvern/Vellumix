#ifndef VLX_EDITOR_ICON_FIELD_HPP
#define VLX_EDITOR_ICON_FIELD_HPP

#include "asset_pictures.hpp"
#include "game_icon.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_id.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/ui/button.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/widget.hpp"

#include <filesystem>
#include <functional>
#include <future>
#include <string>

namespace vlx::editor
{
    class IconField : public ui::Widget
    {
    public:
        IconField(core::ThreadPool& threadPool, engine::assets::AssetDatabase& database, AssetPictures& assetPictures);

        void setIcon(engine::assets::AssetId id);
        void update();

        bool isLoading() const;
        bool isMissing() const;
        const GameIcon& getIcon() const;

        std::function<void(engine::assets::AssetId)> onPicked;

    private:
        class Picture;
        class Picker;

        void choose();
        void pick(engine::assets::AssetId id);
        void show(std::string state, ui::TextStyle style);

        core::ThreadPool& m_threadPool;
        engine::assets::AssetDatabase& m_database;

        engine::assets::AssetId m_id;
        GameIcon m_icon;
        std::future<GameIcon> m_loading;

        Picture* m_picture{nullptr};
        ui::Button* m_choice{nullptr};
        Picker* m_picker{nullptr};
        ui::Label* m_state{nullptr};
        ui::Button* m_remove{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_ICON_FIELD_HPP
