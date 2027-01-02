#include "settings_dialog.hpp"

#include "linear_color.hpp"

#include "vellumix/core/text.hpp"
#include "vellumix/ui/checkbox.hpp"
#include "vellumix/ui/color_picker.hpp"
#include "vellumix/ui/combo_box.hpp"
#include "vellumix/ui/number_field.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <memory>
#include <utility>
#include <variant>

namespace vlx::editor
{
    namespace
    {
        constexpr float k_width = 980.0f;
        constexpr float k_height = 600.0f;
        constexpr float k_minHeight = 240.0f;
        constexpr float k_windowMargin = 160.0f;
        constexpr float k_gap = 12.0f;
        constexpr float k_pagesWidth = 170.0f;
        constexpr double k_megabyte = 1024.0 * 1024.0;
        constexpr math::Vec2 k_groupPadding{0.0f, 8.0f};
        constexpr const char* k_separator = " \xC2\xB7 ";
        constexpr std::array<const char*, 5> k_presetNames{"Default", "Low", "Medium", "High", "Ultra"};
    } //namespace

    const std::array<SettingsDialog::PageText, 10> SettingsDialog::k_pages{{
        {"Editor", "Display", "How frames get onto the monitor. Only for you, on this computer."},
        {"Editor", "Quality", "What the picture costs in the editor, only for you. The highest level is always the full picture."},
        {"Editor", "Light probes", "Light that bounces off walls and comes in through windows, only for you. Spacing and strengths are set on the Light Probes component, because they belong to the scene."},
        {"Editor", "Scripts", "Where you write your scripts. Only for you, on this computer."},
        {"Editor", "Debugging", "For finding problems. Nothing on this page is saved."},
        {"This game", "Look", "Brightness, colours and glow of the picture. Saved in the project, so everybody who opens it sees the same."},
        {"This game", "Quality", "What this game starts with. Saved in the project. Where you chose something else for the editor, you see your own choice."},
        {"This game", "Light probes", "What this game starts with. Saved in the project. Where you chose something else for the editor, you see your own choice."},
        {"This game", "Shaders", "Every graphics card has to make the shaders of a game for itself, once: at the first start and again after a new driver. Saved in the project, players do not see it."},
        {"This game", "World", "Play and the finished game load only the part of the world around the camera. How far that is, is set in the World Map panel, because it belongs to the scene. Saved in the project, players do not see it."}}};

    SettingsDialog::SettingsDialog(EditorSettings& settings, engine::SettingsLayers& layers, const gpu::Device& device, const gpu::Swapchain& swapchain, const ui::Font& font, const ui::Font& titleFont) : ui::Dialog("Settings"), m_settings(settings), m_layers(layers), m_device(device), m_swapchain(swapchain), m_font(font), m_titleFont(titleFont)
    {
        setTitleFont(titleFont);
        setWidth(k_width);
        setContentHeight(k_height);
        getContent().setLayout({ui::Direction::Column, k_gap});

        m_search = &getContent().add<ui::TextField>();
        m_search->setPlaceholder("Search all settings...");
        m_search->onChanged = [this](const std::string&) { showRows(); };

        auto& body = getContent().add<ui::Widget>();
        body.setLayout({ui::Direction::Row, k_gap});
        body.setStretch(1.0f);

        addPages(body);

        auto& side = body.add<ui::Widget>();
        side.setLayout({ui::Direction::Column, k_gap});
        side.setStretch(1.0f);

        auto& header = side.add<ui::Widget>();
        header.setLayout({ui::Direction::Row, k_gap, {}, ui::Align::Center});

        m_heading = &header.add<ui::Label>("");
        m_heading->setFont(titleFont);
        m_heading->setStretch(1.0f);

        m_resetPage = &header.add<ui::Button>("Reset this page");
        m_resetPage->onClicked = [this] { resetPage(); };

        m_note = &side.add<ui::Label>("");
        m_note->setStyle(ui::TextStyle::Dim);

        addPresets(side);

        m_area = &side.add<ui::ScrollArea>();
        m_area->setStretch(1.0f);
        m_area->getContent().setLayout({ui::Direction::Column});

        addDisplay(Page::Display);
        addGpu();
        addQuality(Page::Quality);
        addLightProbes(Page::LightProbes);
        addScripts();
        addDebugging();
        addSceneLook();
        addGroup(Page::GameQuality, "Display");
        addDisplay(Page::GameQuality);
        addQuality(Page::GameQuality);
        addLightProbes(Page::GameLightProbes);
        addShaders();
        addWorld();

        m_empty = &m_area->getContent().add<ui::Label>("No setting matches this search");
        m_empty->setStyle(ui::TextStyle::Dim);

        m_advancedArea = &m_area->getContent().add<ui::Widget>();
        m_advancedArea->setLayout({ui::Direction::Row, 0.0f, math::Vec2(0.0f, k_gap)});

        m_advanced = &m_advancedArea->add<ui::Button>("");
        m_advanced->onClicked = [this]
        {
            m_showsAdvanced = !m_showsAdvanced;
            showRows();
        };

        addButton("Close").onClicked = [this] { close(); };
    }

    void SettingsDialog::setSceneRenderer(const engine::SceneRenderer* sceneRenderer)
    {
        m_sceneRenderer = sceneRenderer;
    }

    void SettingsDialog::show()
    {
        if(const ui::Widget* parent = getParent())
            setContentHeight(std::clamp(parent->getSize().y - k_windowMargin, k_minHeight, k_height));

        readLayers();
        showRows();
        open();
        m_search->requestFocus();
    }

    void SettingsDialog::update()
    {
        if(!isOpen())
            return;

        bool pageChanged = hasPresets(m_page) && m_layers.hasOwnQuality(getLayer(m_page));

        for(const Entry& entry : m_entries)
        {
            entry.row->update();
            pageChanged |= entry.page == m_page && entry.row->isChanged();
        }

        m_resetPage->setEnabled(pageChanged);
        showPresets();
    }

    void SettingsDialog::onDraw(ui::Canvas& canvas)
    {

    }

    void SettingsDialog::addPages(ui::Widget& parent)
    {
        m_pages = &parent.add<ui::TreeView>();
        m_pages->setSize({k_pagesWidth, 0.0f});

        ui::TreeItem* place = nullptr;

        for(size_t i = 0; i < k_pages.size(); ++i)
        {
            if(!place || place->getText() != k_pages[i].place)
            {
                place = &m_pages->addItem(k_pages[i].place);
                place->setOpen(true);
            }

            ui::TreeItem& item = place->addItem(k_pages[i].name);
            item.setId(i);
            m_pageItems.push_back(&item);
        }

        m_pages->setSelected(m_pageItems[static_cast<size_t>(m_page)]);
        m_pages->onSelected = [this](ui::TreeItem* item)
        {
            if(!item)
                return;

            if(item->getChildCount() > 0)
            {
                item = &item->getChild(0);
                m_pages->setSelected(item);
            }

            m_page = static_cast<Page>(item->getId());
            m_search->setText("");
            m_area->setScroll(0.0f);
            showRows();
        };
    }

    void SettingsDialog::addPresets(ui::Widget& parent)
    {
        constexpr float k_buttonGap = 6.0f;

        m_presetBar = &parent.add<ui::Widget>();
        m_presetBar->setLayout({ui::Direction::Row, k_buttonGap, {}, ui::Align::Center});
        m_presetBar->setTooltip("Sets upscaling, model and shadow detail, both shadow resolutions and the quality of soft shadows, contact shadows, wind shadows, ambient occlusion, reflections, bounced light, clouds and fog at once.\nLow also switches soft sun shadows, contact shadows, reflections and bounced light off. The other levels do not switch them on again.\nDefault = your choices are removed: the editor uses what the game uses, and the game uses what Vellumix uses.\nEvery value can still be changed afterwards.");
        m_presetBar->add<ui::Label>("Overall quality").setStyle(ui::TextStyle::Dim);

        for(size_t i = 0; i < k_presetNames.size(); ++i)
        {
            m_presetButtons[i] = &m_presetBar->add<ui::Button>(k_presetNames[i]);
            m_presetButtons[i]->onClicked = [this, i] { applyLevel(i > 0 ? std::optional(i - 1) : std::nullopt); };
        }

        m_customPreset = &m_presetBar->add<ui::Label>("Custom");
        m_customPreset->setStyle(ui::TextStyle::Accent);
    }

    void SettingsDialog::addDisplay(Page page)
    {
        const auto reportDisplay = [this]
        {
            if(onDisplayChanged)
                onDisplayChanged();
        };

        const auto getPresentMode = [this]() -> std::string
        {
            switch(m_swapchain.getPresentMode())
            {
                case gpu::PresentMode::Fifo: return "Fifo (vsync)";
                case gpu::PresentMode::Mailbox: return "Mailbox (no vsync, no tearing)";
                case gpu::PresentMode::Immediate: return "Immediate (no vsync, may tear)";
            }

            return "Unknown";
        };

        if(page == Page::GameQuality)
        {
            addOptions(page, "window_mode", "Window mode", "How the finished game opens. Fullscreen fills the whole screen in the resolution of the screen, and other programs can still be opened in front of it. The player can choose something else in the settings.ini of the game. The editor does not change.", {"Fullscreen", "Window"});
            addChoice(page, "resolution", "Resolution", "Size of the window of the finished game in pixels. If the screen is smaller, the window gets smaller too. Any other size can be written into Config\\settings.ini of the project. In fullscreen the game uses the resolution of the screen: Upscaling or Render scale make it faster there.", "", {std::string("1280x720"), std::string("1600x900"), std::string("1920x1080"), std::string("2560x1440"), std::string("3840x2160")})
                .blockIf([this, page]() -> std::string { return getShown(page).window.mode == engine::WindowSettings::Mode::Window ? "" : "Only used with Window mode: Window."; });
        }

        addToggle(page, "vsync", "Vsync", "Waits for the monitor before a frame is shown. No tearing, and the frame rate stops at the rate of the monitor.")
            .afterEdit(reportDisplay);
        addNumber(page, "max_fps", "Frame rate limit", "0 = no limit. Keeps the GPU and the fans calm when Vsync is off.", {.speed = 1.0f, .decimals = 0, .suffix = " fps"})
            .afterEdit(reportDisplay);

        if(page == Page::Display)
            addStatus(page, "Present mode", "How the graphics card hands frames to the monitor right now. It follows Vsync.", getPresentMode);
    }

    void SettingsDialog::addGpu()
    {
        const engine::Setting& setting = engine::getSetting("gpu");
        SettingRow& row = addRow(Page::Display, "Graphics card", "Every card of this computer that can run the editor. Automatic prefers a dedicated card. The editor starts again after a change.");
        bind(row, Page::Display, setting);

        const std::vector<std::string>& names = m_device.getGpuNames();

        std::vector<std::string> items{"Automatic"};
        items.insert(items.end(), names.begin(), names.end());

        auto& box = row.getContent().add<ui::ComboBox>();
        box.setItems(std::move(items));
        box.setStretch(1.0f);
        box.onSelected = [this, &row, &names, &setting](size_t index)
        {
            edit(Page::Display, setting, index > 0 ? names[index - 1] : std::string());
            row.reportEdit();
        };

        row.onUpdate = [this, &box, &names]
        {
            const auto place = std::find(names.begin(), names.end(), m_settings.gpu);
            box.setSelected(place != names.end() ? static_cast<size_t>(place - names.begin()) + 1 : 0);
        };

        row.afterEdit([this, &names]
        {
            const std::string& wanted = m_settings.gpu.empty() ? names.front() : m_settings.gpu;

            if(wanted != m_device.getGpuName() && onRestartNeeded)
                onRestartNeeded(wanted);
        });
    }

    void SettingsDialog::addQuality(Page page)
    {
        const auto needs = [this, page](auto isUsed, const char* obstacle)
        {
            return [this, page, isUsed, obstacle]() -> std::string { return isUsed(getShown(page)) ? "" : obstacle; };
        };

        const auto needsUpscaling = needs([](const engine::Settings& s) { return s.upscaling != engine::Upscaling::Off; }, "Only used while Upscaling is on.");
        const auto needsNoUpscaling = needs([](const engine::Settings& s) { return s.upscaling == engine::Upscaling::Off; }, "Not used while Upscaling is on: it smooths the edges itself.");
        const auto needsHistory = needs([](const engine::Settings& s) { return s.antiAliasing == engine::AntiAliasing::Taa || s.upscaling != engine::Upscaling::Off; }, "Only used with TAA or Upscaling.");
        const auto needsSun = needs([](const engine::Settings& s) { return s.shadows.enabled; }, "Off, because Sun shadows is off.");
        const auto needsLamps = needs([](const engine::Settings& s) { return s.shadows.localLights; }, "Off, because Lamp shadows is off.");
        const auto needsShadows = needs([](const engine::Settings& s) { return s.shadows.enabled || s.shadows.localLights; }, "Off, because Sun shadows and Lamp shadows are off.");
        const auto needsSoftSun = needs([](const engine::Settings& s) { return s.shadows.softSun && s.shadows.enabled; }, "Off, because Soft sun shadows or Sun shadows is off.");
        const auto needsContactShadows = needs([](const engine::Settings& s) { return s.contactShadows.enabled && s.shadows.enabled; }, "Off, because Contact shadows or Sun shadows is off.");
        const auto needsOcclusion = needs([](const engine::Settings& s) { return s.ambientOcclusion.enabled; }, "Off, because Ambient occlusion is off.");
        const auto needsBouncedLight = needs([](const engine::Settings& s) { return s.bouncedLight.enabled; }, "Off, because Bounced light is off.");
        const auto needsStreaming = needs([](const engine::Settings& s) { return s.textureStreaming.enabled; }, "Off, because Texture streaming is off.");
        const auto needsReflections = needs([](const engine::Settings& s) { return s.reflections.enabled; }, "Off, because Reflections is off.");

        const std::vector<std::string> details{"Full", "High", "Normal", "Low"};
        const std::vector<std::string> qualities{"Low", "Medium", "High"};

        addGroup(page, "Picture");
        addOptions(page, "upscaling", "Upscaling", "Draws the scene with fewer pixels and builds the full picture from the last frames. Faster, most of all at 4K. At 1080p the scene is drawn with 720 lines (Quality), 635 (Balanced) or 540 (Performance).", {"Off", "Quality", "Balanced", "Performance"});
        addOptions(page, "upscaler", "Upscaler", "What builds the full picture. FSR 3.1 is from AMD and works on every graphics card. DLSS is from NVIDIA and needs an RTX card: if it can not start, this goes back to FSR and the console says why.", {"FSR 3.1", "DLSS"})
            .blockIf(needsUpscaling);
        addNumber(page, "render_scale", "Render scale", "How many pixels of the picture are drawn, per side. 50 % draws only every fourth pixel and stretches the result: much faster, but blurry. Upscaling looks better for the same number of pixels, so try that first. Both together are the fastest.", {.speed = 0.25f, .decimals = 0, .suffix = " %"});
        addOptions(page, "anti_aliasing", "Anti-aliasing", "Smooths the stairs on edges. FXAA finds edges in the finished picture and blends them: fast, a little softer. TAA mixes every frame with the ones before it: smoothest edges, less flicker.", {"Off", "FXAA", "TAA"})
            .blockIf(needsNoUpscaling);
        addNumber(page, "sharpness", "Sharpness", "Makes the picture crisp again after TAA or Upscaling. 0 = off, 0.3 is natural, 1 is too much for most scenes.", {.speed = 0.005f})
            .blockIf(needsHistory);
        addToggle(page, "bloom", "Bloom", "Bright things get a soft glow around them. How strong and how wide is set in This game > Look.");

        addGroup(page, "Models");
        addOptions(page, "model_detail", "Model detail", "When far away models switch to simpler versions. Full = never, every triangle is drawn: can be very slow in big scenes. High, Normal, Low = a simpler version may differ by half a pixel, one pixel or two pixels on the screen. Shadows and light probes have their own choice. Single meshes can be changed in the import settings of their model.", details);
        addOptions(page, "far_detail", "Far detail", "How fine the distance of a big world is, where cells are not loaded and only a simple version of them is shown. Full = as fine as Model detail asks for. High, Normal, Low = the simple versions may differ 2, 4 or 8 times as much: less video memory and fewer triangles, but rough edges in the distance. The World Map panel shows the cells.", details);
        addNumber(page, "world_distance", "World distance", "How much of the load distance of a scene is used in Play and in the finished game. 50 % loads objects only half as far around the camera: needs less memory and is faster, but far objects are missing. The load distance itself is set in the World Map panel. Scenes with Load everything are not changed by this.", {.speed = 0.25f, .decimals = 0, .suffix = " %"});

        addGroup(page, "Textures");
        addOptions(page, "texture_quality", "Texture quality", "The largest size a texture may have, on its longer side: 2048 pixels (High), 1024 (Normal) or 512 (Low). Full = as large as the file. Smaller textures need much less video memory and load faster, but look blurry from close up. The files are not changed.", details);
        addToggle(page, "texture_streaming", "Texture streaming", "Keeps only the detail of a texture in video memory that can be seen from where the camera is, and loads the rest from disk when the camera comes closer. The picture looks the same with much less video memory. Right after a big jump of the camera textures can be soft for a moment. Off = everything stays loaded.");
        addNumber(page, "texture_memory", "Texture memory", "The most video memory textures may take. When it is full, textures outside the picture get softer first, then all others step by step. 0 = as much as is free.", {.speed = 8.0f, .decimals = 0, .suffix = " MB"})
            .blockIf(needsStreaming);

        addGroup(page, "Shadows");
        addOptions(page, "shadow_detail", "Shadow detail", "When models switch to simpler versions in the shadows of the sun and of lamps. Full = never, every triangle is drawn: can be very slow in big scenes. High, Normal, Low = a simpler version may differ by half a pixel, one pixel or two pixels of the shadow picture.", details)
            .blockIf(needsShadows);
        addOptions(page, "wind_shadow_quality", "Wind shadow quality", "How often the shadows of lamps, and of the sun in the fog, are drawn again while something in them moves by itself, plants in the wind or the holes of a material with Time: every fourth frame, every second or every frame. Less often is faster, but those shadows move in small steps. The sun shadows on the ground always move in every frame. Costs nothing when nothing moves.", qualities);

        addGroup(page, "Sun shadows");
        addToggle(page, "shadows", "Sun shadows", "Shadows of the sun.");
        addChoice(page, "shadow_resolution", "Sun shadow resolution", "Sharper shadow edges. The sun has 4 shadow maps of this size: 2048 takes 64 MB of video memory, 4096 takes 256 MB.")
            .blockIf(needsSun);
        addNumber(page, "shadow_distance", "Sun shadow distance", "Things farther away than this have no sun shadow.", {.speed = 1.0f, .decimals = 0, .suffix = " m"})
            .blockIf(needsSun);
        addToggle(page, "soft_sun_shadows", "Soft sun shadows", "The farther away the thing that casts a sun shadow, the softer the edge, as in reality: sharp under a chair, blurry below a roof or a tree. How soft depends on \"Sun size\" on the Sky component. For the sun, not for lamps.")
            .blockIf(needsSun);
        addOptions(page, "soft_sun_shadow_quality", "Soft shadow quality", "Places looked at in the shadow map for every pixel in a soft edge: 24, 48 or 96. Fewer is faster, but wide edges get grainy.", qualities)
            .blockIf(needsSoftSun);
        addToggle(page, "contact_shadows", "Contact shadows", "Fine sun shadows right where things touch: under pebbles, bolts, leaves and the edge of a box. The normal sun shadow is too coarse for them and starts a little beside the object. Only what is on the screen can cast them. For the sun, not for lamps.")
            .blockIf(needsSun);
        addOptions(page, "contact_shadow_quality", "Contact shadow quality", "Places looked at on the way to the sun, for every pixel: at most 16, 32 or 64. Fewer is faster, but thin things close to the camera lose their shadow.", qualities)
            .blockIf(needsContactShadows);

        addGroup(page, "Lamp shadows");
        addToggle(page, "local_shadows", "Lamp shadows", "Shadows of spot and point lights. All of them share 32 tiles: a spot takes 1, a point light 6. Lights that are large and close to the camera come first, the rest shine without shadows.");
        addChoice(page, "local_shadow_resolution", "Lamp shadow resolution", "Per tile. 512 takes 32 MB of video memory, 1024 takes 128 MB, 2048 takes 512 MB. Nothing is allocated until a light needs it.")
            .blockIf(needsLamps);

        addGroup(page, "Light");
        addToggle(page, "ambient_occlusion", "Ambient occlusion", "Darkens corners, gaps and the ground under things, where little light from around gets in. Only the light of the sky, the light probes and the flat ambient light gets darker, never the light of the sun or a lamp.");
        addOptions(page, "ambient_occlusion_quality", "Ambient occlusion quality", "Places looked at around every pixel: 16, 36 or 64. Lower is faster and more noisy.", qualities)
            .blockIf(needsOcclusion);
        addToggle(page, "bounced_light", "Bounced light", "Screen-space bounced light (SSGI). Things that are close together light and colour each other: a red wall gives the floor a red glow, a lamp strip lights the wall beside it. Finer than the light probes. Only what is on the screen can do that, elsewhere the light of the probes and the sky stays. Seen in the Lit view.");
        addOptions(page, "bounced_light_quality", "Bounced light quality", "High follows one ray for every pixel. Medium follows one ray for every four pixels, Low for every sixteen, and both smooth only every fourth pixel: faster, less video memory, softer in small corners.", qualities)
            .blockIf(needsBouncedLight);

        addGroup(page, "Reflections");
        addToggle(page, "reflections", "Reflections", "Screen-space reflections (SSR). Shiny surfaces mirror the things around them: polished metal sharp, rougher surfaces soft. Only what is on the screen can be mirrored, elsewhere the soft reflection of the sky and the light probes stays. Slow in scenes full of shiny metal, most of all at 4K. Seen in the Lit view.");
        addOptions(page, "reflection_quality", "Reflection quality", "High follows one ray for every pixel. Medium follows one ray for every four pixels and still smooths every pixel: small bumps in metal look smoother. Low does everything for every fourth pixel: fastest and takes the least video memory, but thin lines in shiny surfaces get stairs.", qualities)
            .blockIf(needsReflections);
        addNumber(page, "reflection_roughness_limit", "Reflection roughness limit", "Surfaces rougher than this keep only the soft reflection of the sky and the light probes. 1 = every surface sends rays: the full picture, but slow in every scene. 0.6 leaves out dull surfaces, where the difference is small.", {.speed = 0.005f})
            .setAdvanced().blockIf(needsReflections);

        addGroup(page, "Sky and fog");
        addOptions(page, "cloud_quality", "Cloud quality", "Steps through the cloud layer per pixel: 32, 56 or 96. Only matters in a scene with a Sky.", qualities);
        addOptions(page, "fog_quality", "Fog quality", "How fine the light in the fog is worked out. Medium and Low are faster and need less video memory, sun rays and lamp cones get softer edges. Only matters in a scene with a Fog.", qualities);
        addToggle(page, "aerial_perspective", "Aerial perspective", "Far geometry fades into the colour of the air. Needs a Sky in the scene.");
    }

    void SettingsDialog::addSceneLook()
    {
        constexpr Page k_page = Page::GameLook;

        const NumberStyle exposureStyle{.speed = 0.05f, .decimals = 1, .suffix = " EV"};
        const engine::Setting& exposure = engine::getSetting("exposure");
        const auto needsAutomatic = [this]() -> std::string { return m_settings.autoExposure.enabled ? "" : "Only used with Auto exposure."; };
        const auto needsBloom = [this]() -> std::string { return m_settings.bloom.enabled ? "" : "Off, because Bloom is off."; };
        const auto needsShadows = [this]() -> std::string { return m_settings.shadows.enabled || m_settings.shadows.localLights ? "" : "Off, because Sun shadows and Lamp shadows are off."; };
        const auto needsSun = [this]() -> std::string { return m_settings.shadows.enabled ? "" : "Off, because Sun shadows is off."; };
        const auto needsContactShadows = [this]() -> std::string { return m_settings.contactShadows.enabled && m_settings.shadows.enabled ? "" : "Off, because Contact shadows or Sun shadows is off."; };
        const auto needsOcclusion = [this]() -> std::string { return m_settings.ambientOcclusion.enabled ? "" : "Off, because Ambient occlusion is off."; };

        addGroup(k_page, "Exposure");
        addToggle(k_page, "auto_exposure", "Auto exposure", "The camera adapts to the brightness of the picture, like an eye. Turning it off keeps the exposure it has at that moment.")
            .afterEdit([this, &exposure]
            {
                if(m_settings.autoExposure.enabled)
                    m_layers.reset(getLayer(k_page), exposure.getName());
                else
                    edit(k_page, exposure, m_settings.exposure);
            });
        addNumber(k_page, "exposure", "Exposure", "Brightness the camera is set to (EV100), higher is darker. Sunny day about 15, bright office 7, room with a few lamps 2 to 4, night 0.", {.speed = 0.05f, .suffix = " EV"})
            .blockIf([this]() -> std::string { return m_settings.autoExposure.enabled ? "Set by the camera while Auto exposure is on." : ""; });
        addNumber(k_page, "exposure_compensation", "Exposure compensation", "Added to what the camera picks. +1 is twice as bright, -1 half as bright.", {.speed = 0.02f, .suffix = " EV"})
            .blockIf(needsAutomatic);
        addNumber(k_page, "exposure_min", "Darkest exposure", "Auto exposure does not go below this. It keeps dark places dark: lower it to see more at night. Old name: Lowest EV.", exposureStyle, [this, &exposure] { return math::Vec2(exposure.getMinimum(), m_settings.autoExposure.maximum); })
            .setAdvanced().blockIf(needsAutomatic);
        addNumber(k_page, "exposure_max", "Brightest exposure", "Auto exposure does not go above this, so very bright places stay bright. Old name: Highest EV.", exposureStyle, [this, &exposure] { return math::Vec2(m_settings.autoExposure.minimum, exposure.getMaximum()); })
            .setAdvanced().blockIf(needsAutomatic);
        addNumber(k_page, "exposure_speed", "Adaptation speed", "At 3 the camera has adapted after about a second, at 1 after three.", {.speed = 0.02f, .decimals = 1})
            .setAdvanced().blockIf(needsAutomatic);

        addGroup(k_page, "Local exposure");
        addNumber(k_page, "local_exposure_highlight_contrast", "Highlight contrast", "Below 1, bright areas get calmer while the rest stays: the street behind a window is no longer white. 1 = off, 0.8 is natural, below 0.5 looks painted.", {.speed = 0.005f});
        addNumber(k_page, "local_exposure_shadow_contrast", "Shadow contrast", "Below 1, dark areas get brighter while the rest stays: a room beside a sunny street can be seen. 1 = off, 0.8 is natural, below 0.5 looks painted.", {.speed = 0.005f});
        addNumber(k_page, "local_exposure_detail_strength", "Detail strength", "How strong small differences inside an area are, like grain in wood. Above 1 = crisper, below 1 = softer, 1 = off.", {.speed = 0.005f});

        addGroup(k_page, "Color");
        addNumber(k_page, "color_temperature", "Temperature", "Higher = warmer, like evening sun. Lower = colder, like a winter day. 6500 = off.", {.speed = 20.0f, .decimals = 0, .suffix = " K"});
        addNumber(k_page, "color_tint", "Tint", "Above 0 = more pink, below 0 = more green. 0 = off.", {.speed = 0.005f});
        addNumber(k_page, "color_contrast", "Contrast", "Above 1, bright gets brighter and dark gets darker. Below 1, the picture gets flatter. 1 = off.", {.speed = 0.005f});
        addNumber(k_page, "color_saturation", "Saturation", "How strong colours are. 0 = black and white, 1 = off.", {.speed = 0.005f});

        addGroup(k_page, "Color: Shadows");
        addColor(k_page, "color_shadows", "Shadows color", "Colours the dark parts of the picture, not only what lies in a shadow. They keep their brightness, so a dark and a bright red do the same. Pale colours are natural, strong ones look like a filter. White = off.");
        addNumber(k_page, "color_shadows_brightness", "Shadows brightness", "How bright the dark parts are. 0 = black, 2 = twice as bright, 1 = off.", {.speed = 0.005f});
        addNumber(k_page, "color_shadows_saturation", "Shadows saturation", "How strong colours are in the dark parts. 0 = black and white, 1 = off.", {.speed = 0.005f});

        addGroup(k_page, "Color: Midtones");
        addColor(k_page, "color_midtones", "Midtones color", "Colours the parts that are neither dark nor bright, most of a normal picture. They keep their brightness. White = off.");
        addNumber(k_page, "color_midtones_brightness", "Midtones brightness", "How bright the parts in between are. 0 = black, 2 = twice as bright, 1 = off.", {.speed = 0.005f});
        addNumber(k_page, "color_midtones_saturation", "Midtones saturation", "How strong colours are in the parts in between. 0 = black and white, 1 = off.", {.speed = 0.005f});

        addGroup(k_page, "Color: Highlights");
        addColor(k_page, "color_highlights", "Highlights color", "Colours the bright parts of the picture: sky, lamps, walls in the sun. They keep their brightness. White = off.");
        addNumber(k_page, "color_highlights_brightness", "Highlights brightness", "How bright the bright parts are. 0 = black, 2 = twice as bright, 1 = off.", {.speed = 0.005f});
        addNumber(k_page, "color_highlights_saturation", "Highlights saturation", "How strong colours are in the bright parts. 0 = black and white, 1 = off.", {.speed = 0.005f});

        addGroup(k_page, "Tonemap");
        addOptions(k_page, "tonemap", "Tonemap", "How very bright colours are brought onto the screen.", {"AgX", "PBR Neutral", "Clamp"});

        addGroup(k_page, "Bloom");
        addNumber(k_page, "bloom_strength", "Bloom strength", "Share of the picture replaced by its blurred copy. A real lens scatters a few percent, 0.04 is natural.", {.speed = 0.001f, .decimals = 3})
            .blockIf(needsBloom);
        addNumber(k_page, "bloom_radius", "Bloom radius", "0 = tight glow around bright things, 1 = wide haze.", {.speed = 0.005f})
            .setAdvanced().blockIf(needsBloom);

        addGroup(k_page, "Light");
        addNumber(k_page, "ambient_occlusion_strength", "Ambient occlusion strength", "1 = as dark as in reality, above it is a matter of taste, 0 = off.", {.speed = 0.01f})
            .blockIf(needsOcclusion);
        addNumber(k_page, "ambient_occlusion_radius", "Ambient occlusion radius", "How far away things can still darken a surface. Small = thin dark lines in corners, large = soft wide shade.", {.speed = 0.01f, .suffix = " m"})
            .setAdvanced().blockIf(needsOcclusion);
        addNumber(k_page, "ambient", "Flat ambient light", "Fake light: the same amount on every surface, from no source and without shadows. 0 = off. Stands in for bounced light, or for the light of the sky in a scene without a Sky: day about 15000. Old name: Ambient.", {.speed = 0.1f, .suffix = " lx", .growing = true})
            .setAdvanced();
        addNumber(k_page, "emissive_strength", "Glow strength", "Multiplies the glow of every glowing material. Imported materials glow at 500 cd/m2, about as bright as a monitor. Old name: Emissive strength.", {.speed = 0.01f, .suffix = " x", .growing = true})
            .setAdvanced();

        addGroup(k_page, "Shadows");
        addNumber(k_page, "shadow_filter_radius", "Shadow softness", "How wide the edge of a shadow is blurred. Old name: Filter radius.", {.speed = 0.05f, .suffix = " texels"})
            .blockIf(needsShadows);
        addNumber(k_page, "shadow_normal_bias", "Shadow offset", "Lifts shadows off the surface so that no stripes appear. Too much and shadows come loose from the objects. Old name: Normal bias.", {.speed = 0.05f, .suffix = " texels"})
            .setAdvanced().blockIf(needsShadows);
        addNumber(k_page, "shadow_split_lambda", "Shadow detail near the camera", "0 spreads the shadow detail evenly over the distance, 1 puts most of it close to the camera. Old name: Split lambda.", {.speed = 0.005f})
            .setAdvanced().blockIf(needsSun);
        addNumber(k_page, "contact_shadow_length", "Contact shadow length", "How long a contact shadow can get. Longer also fills larger gaps, but costs more and can put shadows behind things that do not cast any.", {.speed = 0.005f, .suffix = " m"})
            .setAdvanced().blockIf(needsContactShadows);
    }

    void SettingsDialog::addLightProbes(Page page)
    {
        const bool own = page == Page::LightProbes;
        const auto needsProbes = [this, page]() -> std::string { return getShown(page).probes.enabled ? "" : "Off, because Light probes is off."; };

        addToggle(page, "probes", "Light probes", "Off = every scene looks as if it had no Light Probes component, the sky lights everything evenly.");

        if(own)
            addStatus(page, "Probes in this scene", "To add light probes select any entity and press Add Component > Light Probes.", [this] { return describeProbes(); });

        addOptions(page, "probe_detail", "Light probe detail", "When models switch to simpler versions in the small pictures the probes take of their surroundings. Full = never, every triangle is drawn: the light looks nearly the same, and in big scenes the probes take very long to get ready. High, Normal, Low = a simpler version may differ by half a pixel, one pixel or two pixels of such a picture. A change starts all probes again.", {"Full", "High", "Normal", "Low"})
            .blockIf(needsProbes);
        addChoice(page, "probe_area_width", "Area width", "How far the probes reach, with the camera in the middle. Outside of it the far area takes over. At most 64 probes a side and 16384 in all, then the area gets smaller.", " m", {16.0f, 24.0f, 32.0f, 36.0f, 48.0f, 64.0f})
            .blockIf(needsProbes);
        addChoice(page, "probe_area_height", "Area height", "How far the probes reach up and down.", " m", {4.0f, 8.0f, 9.0f, 12.0f, 16.0f})
            .blockIf(needsProbes);
        addToggle(page, "probe_coarse_grid", "Far area", "A second set of probes around the first, 4 times as wide and high, with its probes 4 times as far apart. It lights what the first one does not reach or has not looked at yet. Off = the sky lights that evenly, which looks like fog. Old name: Coarse grid.")
            .blockIf(needsProbes);
        addToggle(page, "probe_many_bounces", "Many bounces", "Light goes on from wall to wall, so it reaches deep into a room. Off = sun, lamps and glow bounce once.")
            .blockIf(needsProbes);
        addToggle(page, "probe_reflections", "Probe reflections", "Shiny things reflect the room around them, softly. Off = they reflect only the sky, so metal is black in rooms.")
            .blockIf(needsProbes);

        addChoice(page, "probe_looks", "Probe updates per frame", "The most probes that take new pictures in one frame. This is the slow part: more fills the area sooner. When the graphics card needs too long for them, fewer are taken. Old name: Looks per frame.", "", {1, 2, 4, 8, 16, 32})
            .setAdvanced().blockIf(needsProbes);
        addChoice(page, "probe_relights", "Relights per frame", "Probes that work out their light again each frame from what they remember. The cheap part.", "", {128, 256, 512, 1024, 2048, 4096})
            .setAdvanced().blockIf(needsProbes);
        addChoice(page, "probe_picture_memory", "Memory for visited places", "Main memory for the saved light around you and for the pictures of places you have already been, so coming back there needs no new work. The rest of the saved light waits on the disk. When something moves, the places near it are forgotten. 0 = off, saved light is not used either. Old name: Picture memory.", " MB", {0, 256, 512, 1024, 2048, 4096})
            .setAdvanced().blockIf(needsProbes);

        if(own)
            addStatus(page, "Visited places", "", [this] { return describeProbeCache(); })
                .setAdvanced();

        addToggle(page, "probe_rest", "Rest when still", "Probes stop taking pictures once all of them are up to date, and start again at full speed when an object or material changes. The light itself never rests. Off = they take new pictures all the time.")
            .setAdvanced().blockIf(needsProbes);
    }

    void SettingsDialog::addScripts()
    {
        addOptions(Page::Scripts, "code_editor", "Code editor", "The program that opens your scripts: a new one from Play > New Script, and the place of an error you click in the Script Errors panel. Automatic takes VS Code if it is installed. System default takes the program this computer uses for .cpp files, it opens the file without your project and without the line.", {"Automatic", "VS Code", "System default"});
    }

    void SettingsDialog::addShaders()
    {
        addToggle(Page::GameShaders, "compile_shaders_at_start", "Compile shaders at start", "The finished game makes the shaders of its first scene while it loads and keeps them on the computer. The first start takes some seconds longer, later starts do not. Off = the game starts at once and makes every shader when it is needed for the first time. Turn it off only when your game prepares its shaders itself with engine::Pipelines. The editor does not change.");
        addOptions(Page::GameShaders, "shader_not_ready", "Shader not ready while playing", "What happens when an object needs a shader that is not ready. Wait = the picture stops until it is ready, nothing pops up. Show later = the game goes on and the object appears when its shader is ready. The console names the material when it happens. Also used in Play, from the next time you press it. The code of a game can change it at any time.", {"Wait", "Show later"});
    }

    void SettingsDialog::addWorld()
    {
        addOptions(Page::GameWorld, "world_not_ready", "World not ready while playing", "What happens when the camera gets to a place whose objects are not loaded yet, for example right after a teleport. Wait = the game and its picture stop until everything close to the camera is there, so nobody falls through a missing floor. Show later = the game goes on and the objects appear when they are loaded. Also used in Play.", {"Wait", "Show later"});
    }

    void SettingsDialog::addDebugging()
    {
        addSwitch(Page::Debugging, "Cluster lights", "Off = every pixel checks every visible light. Same picture, only for comparing speed.", m_settings.lightClustering, true);
        addSwitch(Page::Debugging, "Show probes", "Every light probe as a ball in its own light. Red = inside a wall, so it is off. Blue = has not looked yet.", m_settings.probes.showProbes, false);
        addStatus(Page::Debugging, "View mode", "Lit, Base color, Normal and the other views are in the bar above the viewport.", [] { return std::string(); });
    }

    void SettingsDialog::addGroup(Page page, std::string name)
    {
        auto& section = m_area->getContent().add<ui::Section>(name);
        section.setFont(m_titleFont);
        section.getContent().setFont(m_font);
        section.getContent().setLayout({ui::Direction::Column, 0.0f, k_groupPadding});
        section.onToggled = [this, index = m_groups.size()](bool open) { m_groups[index].open = open; };
        m_groups.push_back({&section, page, std::move(name)});
    }

    SettingRow& SettingsDialog::addRow(Page page, std::string title, std::string description)
    {
        const Group* group = !m_groups.empty() && m_groups.back().page == page ? &m_groups.back() : nullptr;
        const PageText& text = k_pages[static_cast<size_t>(page)];
        std::string place = std::string(text.place) + k_separator + text.name;

        if(group)
            place += k_separator + group->name;

        ui::Widget& parent = group ? group->section->getContent() : m_area->getContent();
        auto& row = parent.add<SettingRow>(std::move(title), std::move(description), std::move(place), m_font);
        row.onEdited = [this] { reportChange(); };
        m_entries.push_back({&row, page, group ? group->section : nullptr});
        return row;
    }

    SettingRow& SettingsDialog::addStatus(Page page, std::string title, std::string description, std::function<std::string()> getText)
    {
        SettingRow& row = addRow(page, std::move(title), std::move(description));

        auto& label = row.getContent().add<ui::Label>("");
        label.setElide(ui::Elide::End);
        label.setStretch(1.0f);

        row.onUpdate = [&label, getText = std::move(getText)] { label.setText(getText()); };
        return row;
    }

    SettingRow& SettingsDialog::addSwitch(Page page, std::string title, std::string description, bool& value, bool normal)
    {
        SettingRow& row = addRow(page, std::move(title), std::move(description));
        row.isDifferent = [&value, normal] { return value != normal; };
        row.onReset = [&value, normal] { value = normal; };

        auto& box = row.getContent().add<ui::Checkbox>();
        box.onChanged = [&value](bool checked) { value = checked; };
        row.onUpdate = [&box, &value] { box.setChecked(value); };
        return row;
    }

    SettingRow& SettingsDialog::addToggle(Page page, std::string_view name, std::string title, std::string description)
    {
        const engine::Setting& setting = engine::getSetting(name);
        SettingRow& row = bind(addRow(page, std::move(title), std::move(description)), page, setting);

        auto& box = row.getContent().add<ui::Checkbox>();
        box.onChanged = [this, &row, &setting, page](bool checked)
        {
            edit(page, setting, checked);
            row.reportEdit();
        };

        row.onUpdate = [this, &box, &setting, page] { box.setChecked(std::get<bool>(setting.read(getShown(page)))); };
        return row;
    }

    SettingRow& SettingsDialog::addNumber(Page page, std::string_view name, std::string title, std::string description, NumberStyle style, std::function<math::Vec2()> getRange)
    {
        constexpr float k_growth = 0.01f;

        const engine::Setting& setting = engine::getSetting(name);
        const bool whole = setting.getType() == engine::Setting::Type::Whole;
        SettingRow& row = bind(addRow(page, std::move(title), std::move(description)), page, setting);

        auto& number = row.getContent().add<ui::NumberField>();
        number.setRange(setting.getMinimum(), setting.getMaximum());
        number.setSpeed(style.speed);
        number.setDecimals(style.decimals);
        number.setSuffix(style.suffix);
        number.setStretch(1.0f);
        number.onChanged = [this, &row, &setting, page, whole](float value)
        {
            edit(page, setting, whole ? engine::SettingValue(static_cast<int64_t>(std::lround(value))) : engine::SettingValue(value));
            row.reportEdit();
        };

        row.onUpdate = [this, &number, &setting, page, whole, getRange = std::move(getRange), growing = style.growing, speed = style.speed]
        {
            const engine::SettingValue value = setting.read(getShown(page));

            if(getRange)
                number.setRange(getRange().x, getRange().y);

            number.setValue(whole ? static_cast<float>(std::get<int64_t>(value)) : std::get<float>(value));

            if(growing)
                number.setSpeed(std::max(std::abs(number.getValue()) * k_growth, speed));
        };

        return row;
    }

    SettingRow& SettingsDialog::addChoice(Page page, std::string_view name, std::string title, std::string description, std::string suffix, std::vector<engine::SettingValue> choices)
    {
        const engine::Setting& setting = engine::getSetting(name);
        SettingRow& row = bind(addRow(page, std::move(title), std::move(description)), page, setting);

        if(choices.empty())
            choices.assign(setting.getChoices().begin(), setting.getChoices().end());

        const auto values = std::make_shared<std::vector<engine::SettingValue>>(std::move(choices));
        const auto getTexts = [values, &setting, suffix = std::move(suffix)]
        {
            std::vector<std::string> texts;

            for(const engine::SettingValue& value : *values)
                texts.push_back(setting.format(value) + suffix);

            return texts;
        };

        auto& box = row.getContent().add<ui::ComboBox>();
        box.setItems(getTexts());
        box.setStretch(1.0f);
        box.onSelected = [this, &row, &setting, page, values](size_t index)
        {
            edit(page, setting, (*values)[index]);
            row.reportEdit();
        };

        row.onUpdate = [this, &box, &setting, page, values, getTexts]
        {
            const engine::SettingValue value = setting.read(getShown(page));
            auto place = std::lower_bound(values->begin(), values->end(), value);

            if(place == values->end() || *place != value)
            {
                place = values->insert(place, value);
                box.setItems(getTexts());
            }

            box.setSelected(static_cast<size_t>(place - values->begin()));
        };

        return row;
    }

    SettingRow& SettingsDialog::addOptions(Page page, std::string_view name, std::string title, std::string description, std::vector<std::string> options)
    {
        const engine::Setting& setting = engine::getSetting(name);
        SettingRow& row = bind(addRow(page, std::move(title), std::move(description)), page, setting);

        auto& box = row.getContent().add<ui::ComboBox>();
        box.setItems(std::move(options));
        box.setStretch(1.0f);
        box.onSelected = [this, &row, &setting, page](size_t index)
        {
            edit(page, setting, setting.getOptions()[index]);
            row.reportEdit();
        };

        row.onUpdate = [this, &box, &setting, page]
        {
            const std::vector<std::string>& words = setting.getOptions();
            box.setSelected(static_cast<size_t>(std::ranges::find(words, std::get<std::string>(setting.read(getShown(page)))) - words.begin()));
        };

        return row;
    }

    SettingRow& SettingsDialog::addColor(Page page, std::string_view name, std::string title, std::string description)
    {
        const engine::Setting& setting = engine::getSetting(name);
        SettingRow& row = bind(addRow(page, std::move(title), std::move(description)), page, setting);

        auto& picker = row.getContent().add<ui::ColorPicker>();
        picker.setStretch(1.0f);
        picker.onChanged = [this, &row, &setting, page](ui::Color color)
        {
            edit(page, setting, engine::Setting::formatColor(toLinear(color)));
            row.reportEdit();
        };

        row.onUpdate = [this, &picker, &setting, page]
        {
            if(const auto color = engine::Setting::readColor(std::get<std::string>(setting.read(getShown(page)))))
                picker.setColor(toSrgb(*color));
        };

        return row;
    }

    engine::SettingsLayer SettingsDialog::getLayer(Page page)
    {
        const bool game = page == Page::GameLook || page == Page::GameQuality || page == Page::GameLightProbes || page == Page::GameShaders || page == Page::GameWorld;
        return game ? engine::SettingsLayer::Project : engine::SettingsLayer::Person;
    }

    const engine::Settings& SettingsDialog::getShown(Page page) const
    {
        return page == Page::GameQuality || page == Page::GameLightProbes || page == Page::GameShaders || page == Page::GameWorld ? m_gameSettings : m_settings;
    }

    SettingRow& SettingsDialog::bind(SettingRow& row, Page page, const engine::Setting& setting)
    {
        row.isDifferent = [this, page, &setting] { return isDifferent(page, setting); };
        row.onReset = [this, page, &setting] { reset(page, setting); };
        return row;
    }

    void SettingsDialog::edit(Page page, const engine::Setting& setting, const engine::SettingValue& value)
    {
        m_layers.set(getLayer(page), setting.getName(), value);
        readLayers();
        setting.write(m_settings, setting.read(m_saved));
    }

    void SettingsDialog::reset(Page page, const engine::Setting& setting)
    {
        m_layers.reset(getLayer(page), setting.getName());
        readLayers();
        setting.write(m_settings, setting.read(m_saved));
    }

    void SettingsDialog::readLayers()
    {
        m_saved = m_layers.getSettings();
        m_gameSettings = m_layers.getSettings(engine::SettingsLayer::Project);
        m_levels = m_layers.getLevels();
    }

    bool SettingsDialog::isDifferent(Page page, const engine::Setting& setting) const
    {
        if(m_layers.getFile(getLayer(page)).find(setting.getName()))
            return true;

        const bool measured = setting.getName() == "exposure" && m_settings.autoExposure.enabled;
        return !measured && &getShown(page) == &m_settings && setting.read(m_settings) != setting.read(m_saved);
    }

    void SettingsDialog::showRows()
    {
        const std::string words = core::toLower(m_search->getText());
        const bool searching = !words.empty();
        const size_t page = static_cast<size_t>(m_page);

        if(searching != m_searching)
        {
            m_searching = searching;
            m_pages->setSelected(searching ? nullptr : m_pageItems[page]);
        }

        size_t shown = 0;
        size_t advanced = 0;

        for(const Group& group : m_groups)
        {
            group.section->setVisible(false);
            group.section->setOpen(searching || group.open);
        }

        for(const Entry& entry : m_entries)
        {
            const bool onPage = entry.page == m_page;
            const bool visible = searching ? entry.row->matches(words) : onPage && (m_showsAdvanced || !entry.row->isAdvanced());

            if(visible && entry.section)
                entry.section->setVisible(true);

            entry.row->setVisible(visible);
            entry.row->setPageShown(searching);
            shown += visible ? 1 : 0;
            advanced += onPage && entry.row->isAdvanced() ? 1 : 0;
        }

        const PageText& text = k_pages[page];
        const bool forgets = getLayer(m_page) == engine::SettingsLayer::Project && m_layers.getFile(engine::SettingsLayer::Project).getPath().empty();
        const char* note = forgets ? "No project is open: changes on this page are forgotten when the editor closes." : text.note;

        m_heading->setText(searching ? "Search results" : std::string(text.place) + k_separator + text.name);
        m_note->setText(searching ? std::format("{} found in all pages", shown) : m_font.wrap(note, k_width - k_pagesWidth - k_gap * 6.0f));
        m_resetPage->setVisible(!searching);
        m_presetBar->setVisible(!searching && hasPresets(m_page));
        m_empty->setVisible(shown == 0);
        m_advancedArea->setVisible(!searching && advanced > 0);
        m_advanced->setText(m_showsAdvanced ? "Hide advanced" : std::format("Show advanced ({})", advanced));
    }

    void SettingsDialog::showPresets()
    {
        if(!hasPresets(m_page))
            return;

        std::optional<size_t> current;

        if(!m_layers.hasOwnQuality(getLayer(m_page)))
            current = 0;

        for(size_t level = 0; level < engine::SettingLevels::k_names.size() && !current; ++level)
            if(m_levels.isCurrent(level, getShown(m_page)))
                current = level + 1;

        for(size_t i = 0; i < m_presetButtons.size(); ++i)
            m_presetButtons[i]->setStyle(current == i ? ui::ButtonStyle::Accent : ui::ButtonStyle::Normal);

        m_customPreset->setVisible(!current);
    }

    bool SettingsDialog::hasPresets(Page page) const
    {
        return page == Page::Quality || page == Page::GameQuality;
    }

    void SettingsDialog::applyLevel(std::optional<size_t> level)
    {
        m_layers.setLevel(getLayer(m_page), level);
        readLayers();

        for(size_t i = 0; i < engine::SettingLevels::k_names.size(); ++i)
        {
            for(const auto& [name, value] : m_levels.getValues(i))
            {
                const engine::Setting& setting = engine::getSetting(name);
                setting.write(m_settings, setting.read(m_saved));
            }
        }

        reportChange();
    }

    void SettingsDialog::resetPage()
    {
        if(hasPresets(m_page))
            applyLevel(std::nullopt);

        for(const Entry& entry : m_entries)
            if(entry.page == m_page && entry.row->isChanged())
                entry.row->reset();
    }

    void SettingsDialog::reportChange()
    {
        if(onChanged)
            onChanged();
    }

    engine::SceneRenderer::Stats SettingsDialog::getStats() const
    {
        return m_sceneRenderer ? m_sceneRenderer->getStats() : engine::SceneRenderer::Stats{};
    }

    std::string SettingsDialog::describeProbes() const
    {
        const engine::SceneRenderer::Stats stats = getStats();

        if(stats.probes == 0)
            return "No Light Probes component";

        const bool resting = stats.probeLooks == 0 && stats.readyProbes == stats.probes;
        return std::format("{} of {} ready, {:.0f} MB{}", stats.readyProbes, stats.probes, static_cast<double>(stats.probeMemoryBytes) / k_megabyte, resting ? ", resting" : "");
    }

    std::string SettingsDialog::describeProbeCache() const
    {
        const engine::SceneRenderer::Stats stats = getStats();
        const std::string saved = stats.savedProbes > 0 ? std::format(", {:.0f} MB on the disk", static_cast<double>(stats.savedProbeBytes) / k_megabyte) : "";
        return std::format("{} remembered, {:.0f} MB{}", stats.cachedProbes, static_cast<double>(stats.probeCacheBytes) / k_megabyte, saved);
    }
} //namespace vlx::editor
