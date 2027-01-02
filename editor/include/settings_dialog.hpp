#ifndef VLX_EDITOR_SETTINGS_DIALOG_HPP
#define VLX_EDITOR_SETTINGS_DIALOG_HPP

#include "editor_settings.hpp"
#include "property_list.hpp"
#include "setting_row.hpp"

#include "engine/scene_renderer.hpp"
#include "engine/settings/settings_layers.hpp"

#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/swapchain.hpp"
#include "vellumix/ui/button.hpp"
#include "vellumix/ui/dialog.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/scroll_area.hpp"
#include "vellumix/ui/section.hpp"
#include "vellumix/ui/text_field.hpp"
#include "vellumix/ui/tree_view.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::editor
{
    class SettingsDialog : public ui::Dialog
    {
    public:
        SettingsDialog(EditorSettings& settings, engine::SettingsLayers& layers, const gpu::Device& device, const gpu::Swapchain& swapchain, const ui::Font& font, const ui::Font& titleFont);

        void setSceneRenderer(const engine::SceneRenderer* sceneRenderer);
        void show();
        void update();

        std::function<void()> onDisplayChanged;
        std::function<void()> onChanged;
        std::function<void(const std::string& gpu)> onRestartNeeded;

    protected:
        void onDraw(ui::Canvas& canvas) override;

    private:
        enum class Page
        {
            Display,
            Quality,
            LightProbes,
            Scripts,
            Debugging,
            GameLook,
            GameQuality,
            GameLightProbes,
            GameShaders,
            GameWorld
        };

        struct PageText
        {
            const char* place{""};
            const char* name{""};
            const char* note{""};
        };

        struct Entry
        {
            SettingRow* row{nullptr};
            Page page{Page::Display};
            ui::Section* section{nullptr};
        };

        struct Group
        {
            ui::Section* section{nullptr};
            Page page{Page::Display};
            std::string name;
            bool open{true};
        };

        void addPages(ui::Widget& parent);
        void addPresets(ui::Widget& parent);
        void addDisplay(Page page);
        void addGpu();
        void addQuality(Page page);
        void addSceneLook();
        void addLightProbes(Page page);
        void addScripts();
        void addShaders();
        void addWorld();
        void addDebugging();

        void addGroup(Page page, std::string name);
        SettingRow& addRow(Page page, std::string title, std::string description);
        SettingRow& addStatus(Page page, std::string title, std::string description, std::function<std::string()> getText);
        SettingRow& addSwitch(Page page, std::string title, std::string description, bool& value, bool normal);
        SettingRow& addToggle(Page page, std::string_view name, std::string title, std::string description);
        SettingRow& addNumber(Page page, std::string_view name, std::string title, std::string description, NumberStyle style, std::function<math::Vec2()> getRange = {});
        SettingRow& addChoice(Page page, std::string_view name, std::string title, std::string description, std::string suffix = "", std::vector<engine::SettingValue> choices = {});
        SettingRow& addOptions(Page page, std::string_view name, std::string title, std::string description, std::vector<std::string> options);
        SettingRow& addColor(Page page, std::string_view name, std::string title, std::string description);

        static engine::SettingsLayer getLayer(Page page);
        const engine::Settings& getShown(Page page) const;
        SettingRow& bind(SettingRow& row, Page page, const engine::Setting& setting);
        void edit(Page page, const engine::Setting& setting, const engine::SettingValue& value);
        void reset(Page page, const engine::Setting& setting);
        void readLayers();
        bool isDifferent(Page page, const engine::Setting& setting) const;

        void showRows();
        void showPresets();
        bool hasPresets(Page page) const;
        void applyLevel(std::optional<size_t> level);
        void resetPage();
        void reportChange();

        engine::SceneRenderer::Stats getStats() const;
        std::string describeProbes() const;
        std::string describeProbeCache() const;

        static const std::array<PageText, 10> k_pages;

        EditorSettings& m_settings;
        engine::SettingsLayers& m_layers;
        engine::Settings m_saved;
        engine::Settings m_gameSettings;
        engine::SettingLevels m_levels;
        const gpu::Device& m_device;
        const gpu::Swapchain& m_swapchain;
        const ui::Font& m_font;
        const ui::Font& m_titleFont;
        const engine::SceneRenderer* m_sceneRenderer{nullptr};

        std::vector<Entry> m_entries;
        std::vector<Group> m_groups;
        Page m_page{Page::Quality};
        bool m_searching{false};
        bool m_showsAdvanced{false};

        ui::TextField* m_search{nullptr};
        ui::TreeView* m_pages{nullptr};
        std::vector<ui::TreeItem*> m_pageItems;
        ui::Label* m_heading{nullptr};
        ui::Label* m_note{nullptr};
        ui::Button* m_resetPage{nullptr};
        ui::Widget* m_presetBar{nullptr};
        std::array<ui::Button*, 5> m_presetButtons{};
        ui::Label* m_customPreset{nullptr};
        ui::ScrollArea* m_area{nullptr};
        ui::Label* m_empty{nullptr};
        ui::Widget* m_advancedArea{nullptr};
        ui::Button* m_advanced{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_SETTINGS_DIALOG_HPP
