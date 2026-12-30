#ifndef VLX_EDITOR_TEXTURE_WINDOW_HPP
#define VLX_EDITOR_TEXTURE_WINDOW_HPP

#include "property_list.hpp"
#include "texture_document.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/model_loader.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/texture.hpp"
#include "vellumix/ui/button.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/slider.hpp"
#include "vellumix/ui/texture_view.hpp"
#include "vellumix/ui/widget.hpp"

#include <array>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace vlx::editor
{
    struct TextureWindowDesc
    {
        gpu::Device& device;
        core::ThreadPool& threadPool;
        engine::assets::AssetDatabase& database;
        engine::ModelLoader& models;
    };

    class TextureWindow : public ui::Widget
    {
    public:
        explicit TextureWindow(const TextureWindowDesc& desc);

        void open(const std::filesystem::path& texture);
        void focusPicture();
        void showAll();
        void update();

        TextureDocument& getDocument();
        const TextureDocument& getDocument() const;

        std::function<void()> onTextureChanged;

    private:
        void addToolbar(ui::Widget& parent);
        void addPicture(ui::Widget& parent);
        void addProperties(ui::Widget& parent);
        PropertyRow& addInfo(std::string name, std::function<std::string()> getText);
        PropertyRow& addChoice(std::string name, std::function<std::vector<std::string>()> getItems, std::function<size_t()> getSelected, std::function<void(size_t)> select);
        void addSettings();

        void showTexture();
        void showLook(const ui::TextureLook& look);
        void showToolbar();
        std::string getSizeText() const;
        std::string getLoadedText() const;
        std::string getUseText() const;
        std::string getFormatText() const;

        gpu::Device& m_device;
        const engine::assets::AssetDatabase& m_database;
        engine::ModelLoader& m_models;
        TextureDocument m_document;
        std::unique_ptr<gpu::Texture> m_texture;
        bool m_modelsWereLoading{false};
        engine::TextureId m_loadedTexture;

        ui::Label* m_path{nullptr};
        std::array<ui::Button*, 5> m_channels{};
        ui::Button* m_copies{nullptr};
        ui::Widget* m_levels{nullptr};
        ui::Slider* m_level{nullptr};
        ui::Label* m_levelText{nullptr};
        ui::Label* m_state{nullptr};
        ui::Button* m_zoom{nullptr};
        ui::TextureView* m_picture{nullptr};
        PropertyList* m_properties{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_TEXTURE_WINDOW_HPP
