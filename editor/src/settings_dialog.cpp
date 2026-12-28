#include "settings_dialog.hpp"

#include "vellumix/core/text.hpp"
#include "vellumix/ui/checkbox.hpp"
#include "vellumix/ui/combo_box.hpp"
#include "vellumix/ui/number_field.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <memory>
#include <type_traits>
#include <utility>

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

        constexpr std::array<const char*, 5> k_pageNames{"Display", "Quality", "Scene look", "Light probes", "Debugging"};

        constexpr std::array<const char*, 5> k_pageNotes{
            "How frames get onto the monitor.",
            "What the picture costs. The highest level is always the full picture.",
            "Brightness, colours and glow of the picture.",
            "Light that bounces off walls and comes in through windows. Spacing and strengths are set on the Light Probes component, because they belong to the scene.",
            "For finding problems. Nothing on this page is saved."};
    } //namespace

    const std::array<SettingsDialog::Preset, 4> SettingsDialog::k_presets{{
        {"Low", engine::Upscaling::Performance, 1024, 512, engine::SoftSunQuality::Low, engine::ContactShadowQuality::Low, engine::AmbientOcclusionQuality::Low, engine::ReflectionQuality::Low, engine::BouncedLightQuality::Low, engine::CloudQuality::Low, engine::FogQuality::Low, engine::WindShadowQuality::Low, engine::DetailLevel::Low},
        {"Medium", engine::Upscaling::Quality, 2048, 512, engine::SoftSunQuality::Medium, engine::ContactShadowQuality::Medium, engine::AmbientOcclusionQuality::Medium, engine::ReflectionQuality::Medium, engine::BouncedLightQuality::Medium, engine::CloudQuality::Medium, engine::FogQuality::Medium, engine::WindShadowQuality::Medium, engine::DetailLevel::Normal},
        {"High", engine::Upscaling::Off, 2048, 1024, engine::SoftSunQuality::High, engine::ContactShadowQuality::High, engine::AmbientOcclusionQuality::High, engine::ReflectionQuality::High, engine::BouncedLightQuality::High, engine::CloudQuality::High, engine::FogQuality::High, engine::WindShadowQuality::High, engine::DetailLevel::High},
        {"Ultra", engine::Upscaling::Off, 4096, 2048, engine::SoftSunQuality::High, engine::ContactShadowQuality::High, engine::AmbientOcclusionQuality::High, engine::ReflectionQuality::High, engine::BouncedLightQuality::High, engine::CloudQuality::High, engine::FogQuality::High, engine::WindShadowQuality::High, engine::DetailLevel::Full}}};

    SettingsDialog::SettingsDialog(EditorSettings& settings, const gpu::Device& device, const gpu::Swapchain& swapchain, const ui::Font& font, const ui::Font& titleFont) : ui::Dialog("Settings"), m_settings(settings), m_device(device), m_swapchain(swapchain), m_font(font)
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

        m_pages = &body.add<ui::TreeView>();
        m_pages->setSize({k_pagesWidth, 0.0f});

        for(size_t i = 0; i < k_pageNames.size(); ++i)
            m_pages->addItem(k_pageNames[i]).setId(i);

        m_pages->onSelected = [this](ui::TreeItem* item)
        {
            if(!item)
                return;

            m_page = static_cast<Page>(item->getId());
            m_search->setText("");
            m_area->setScroll(0.0f);
            showRows();
        };

        auto& side = body.add<ui::Widget>();
        side.setLayout({ui::Direction::Column, k_gap});
        side.setStretch(1.0f);

        auto& header = side.add<ui::Widget>();
        header.setLayout({ui::Direction::Row, k_gap, {}, ui::Align::Center});

        m_heading = &header.add<ui::Label>("");
        m_heading->setFont(titleFont);
        m_heading->setStretch(1.0f);

        m_resetPage = &header.add<ui::Button>("Reset this page");
        m_resetPage->onClicked = [this]
        {
            for(const Entry& entry : m_entries)
                if(entry.page == m_page && entry.row->isChanged())
                    entry.row->reset();
        };

        m_note = &side.add<ui::Label>("");
        m_note->setStyle(ui::TextStyle::Dim);

        addPresets(side);

        m_area = &side.add<ui::ScrollArea>();
        m_area->setStretch(1.0f);
        m_area->getContent().setLayout({ui::Direction::Column});

        addDisplay();
        addQuality();
        addSceneLook();
        addLightProbes();
        addDebugging();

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

        showRows();
        open();
        m_search->requestFocus();
    }

    void SettingsDialog::update()
    {
        if(!isOpen())
            return;

        bool pageChanged = false;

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

    void SettingsDialog::addPresets(ui::Widget& parent)
    {
        constexpr float k_buttonGap = 6.0f;

        m_presetBar = &parent.add<ui::Widget>();
        m_presetBar->setLayout({ui::Direction::Row, k_buttonGap, {}, ui::Align::Center});
        m_presetBar->setTooltip("Sets upscaling, model and shadow detail, both shadow resolutions, soft shadow quality, contact shadow quality, ambient occlusion quality, reflection quality, bounced light quality, cloud quality, fog quality and wind shadow quality at once. It does not switch soft sun shadows, contact shadows, reflections or bounced light on or off.\nEvery value can still be changed afterwards.");
        m_presetBar->add<ui::Label>("Overall quality").setStyle(ui::TextStyle::Dim);

        for(size_t i = 0; i < k_presets.size(); ++i)
        {
            m_presetButtons[i] = &m_presetBar->add<ui::Button>(k_presets[i].name);
            m_presetButtons[i]->onClicked = [this, i] { applyPreset(k_presets[i]); };
        }

        m_customPreset = &m_presetBar->add<ui::Label>("Custom");
        m_customPreset->setStyle(ui::TextStyle::Accent);
    }

    void SettingsDialog::addDisplay()
    {
        using S = EditorSettings;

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

        addToggle(Page::Display, "Vsync", "Waits for the monitor before a frame is shown. No tearing, and the frame rate stops at the rate of the monitor.", [](S& s) -> bool& { return s.vsync; })
            .afterEdit(reportDisplay);
        addNumber<int>(Page::Display, "Frame rate limit", "0 = no limit. Keeps the GPU and the fans calm when Vsync is off.", {.min = 0.0f, .max = 1000.0f, .speed = 1.0f, .decimals = 0, .suffix = " fps"}, [](S& s) -> int& { return s.maxFps; })
            .afterEdit(reportDisplay);
        addStatus(Page::Display, "Present mode", "How the graphics card hands frames to the monitor right now. It follows Vsync.", getPresentMode);
        addGpu();
    }

    void SettingsDialog::addGpu()
    {
        SettingRow& row = addRow(Page::Display, "Graphics card", "Every card of this computer that can run the editor. Automatic prefers a dedicated card. The editor starts again after a change.");
        bind<std::string>(row, [](EditorSettings& s) -> std::string& { return s.gpu; });

        const std::vector<std::string>& names = m_device.getGpuNames();

        std::vector<std::string> items{"Automatic"};
        items.insert(items.end(), names.begin(), names.end());

        auto& box = row.getContent().add<ui::ComboBox>();
        box.setItems(std::move(items));
        box.setStretch(1.0f);
        box.onSelected = [this, &row, &names](size_t index)
        {
            m_settings.gpu = index > 0 ? names[index - 1] : "";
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

    void SettingsDialog::addQuality()
    {
        using S = EditorSettings;
        using Occlusion = engine::AmbientOcclusionSettings;
        using Mirrors = engine::ReflectionSettings;

        const auto needsUpscaling = [this]() -> std::string { return m_settings.upscaling == engine::Upscaling::Off ? "Only used while Upscaling is on." : ""; };
        const auto needsSun = [this]() -> std::string { return m_settings.shadows.enabled ? "" : "Off, because Sun shadows is off."; };
        const auto needsShadows = [this]() -> std::string { return m_settings.shadows.enabled || m_settings.shadows.localLights ? "" : "Off, because Sun shadows and Lamp shadows are off."; };
        const auto needsOcclusion = [this]() -> std::string { return m_settings.ambientOcclusion.enabled ? "" : "Off, because Ambient occlusion is off."; };
        const auto needsReflections = [this]() -> std::string { return m_settings.reflections.enabled ? "" : "Off, because Reflections is off."; };
        const auto needsSoftSun = [this]() -> std::string { return m_settings.shadows.softSun && m_settings.shadows.enabled ? "" : "Off, because Soft sun shadows or Sun shadows is off."; };
        const auto needsContactShadows = [this]() -> std::string { return m_settings.contactShadows.enabled && m_settings.shadows.enabled ? "" : "Off, because Contact shadows or Sun shadows is off."; };

        addOptions<engine::Upscaling>(Page::Quality, "Upscaling", "Draws the scene with fewer pixels and builds the full picture from the last frames. Faster, most of all at 4K. At 1080p the scene is drawn with 720 lines (Quality), 635 (Balanced) or 540 (Performance).", {"Off", "Quality", "Balanced", "Performance"}, [](S& s) -> engine::Upscaling& { return s.upscaling; });
        addOptions<engine::UpscalingMethod>(Page::Quality, "Upscaler", "What builds the full picture. FSR 3.1 is from AMD and works on every graphics card. DLSS is from NVIDIA and needs an RTX card: if it can not start, this goes back to FSR and the console says why.", {"FSR 3.1", "DLSS"}, [](S& s) -> engine::UpscalingMethod& { return s.upscalingMethod; })
            .blockIf(needsUpscaling);
        addOptions<engine::AntiAliasing>(Page::Quality, "Anti-aliasing", "Smooths the stairs on edges. FXAA finds edges in the finished picture and blends them: fast, a little softer. TAA mixes every frame with the ones before it: smoothest edges, less flicker.", {"Off", "FXAA", "TAA"}, [](S& s) -> engine::AntiAliasing& { return s.antiAliasing; })
            .blockIf([this]() -> std::string { return m_settings.upscaling == engine::Upscaling::Off ? "" : "Not used while Upscaling is on: it smooths the edges itself."; });
        addNumber<float>(Page::Quality, "Sharpness", "Makes the picture crisp again after TAA or Upscaling. 0 = off, 0.3 is natural, 1 is too much for most scenes.", {.min = 0.0f, .max = 1.0f, .speed = 0.005f}, [](S& s) -> float& { return s.sharpness; })
            .blockIf([this]() -> std::string { return m_settings.antiAliasing == engine::AntiAliasing::Taa || m_settings.upscaling != engine::Upscaling::Off ? "" : "Only used with TAA or Upscaling."; });
        addOptions<engine::DetailLevel>(Page::Quality, "Model detail", "When far away models switch to simpler versions. Full = never, every triangle is drawn: can be very slow in big scenes. High, Normal, Low = a simpler version may differ by half a pixel, one pixel or two pixels on the screen. Shadows and light probes have their own choice. Single meshes can be changed in the import settings of their model.", {"Full", "High", "Normal", "Low"}, [](S& s) -> engine::DetailLevel& { return s.modelDetail; });

        addToggle(Page::Quality, "Sun shadows", "Shadows of the sun.", [](S& s) -> bool& { return s.shadows.enabled; });
        addChoice<uint32_t>(Page::Quality, "Sun shadow resolution", "Sharper shadow edges. The sun has 4 shadow maps of this size: 2048 takes 64 MB of video memory, 4096 takes 256 MB.", {512, 1024, 2048, 4096}, "", [](S& s) -> uint32_t& { return s.shadows.resolution; })
            .blockIf(needsSun);
        addOptions<engine::DetailLevel>(Page::Quality, "Shadow detail", "When models switch to simpler versions in the shadows of the sun and of lamps. Full = never, every triangle is drawn: can be very slow in big scenes. High, Normal, Low = a simpler version may differ by half a pixel, one pixel or two pixels of the shadow picture.", {"Full", "High", "Normal", "Low"}, [](S& s) -> engine::DetailLevel& { return s.shadows.detail; })
            .blockIf(needsShadows);
        addNumber<float>(Page::Quality, "Sun shadow distance", "Things farther away than this have no sun shadow.", {.min = 1.0f, .max = 2000.0f, .speed = 1.0f, .decimals = 0, .suffix = " m"}, [](S& s) -> float& { return s.shadows.distance; })
            .blockIf(needsSun);
        addToggle(Page::Quality, "Soft sun shadows", "The farther away the thing that casts a sun shadow, the softer the edge, as in reality: sharp under a chair, blurry below a roof or a tree. How soft depends on \"Sun size\" on the Sky component. For the sun, not for lamps.", [](S& s) -> bool& { return s.shadows.softSun; })
            .blockIf(needsSun);
        addOptions<engine::SoftSunQuality>(Page::Quality, "Soft shadow quality", "Places looked at in the shadow map for every pixel in a soft edge: 24, 48 or 96. Fewer is faster, but wide edges get grainy.", {"Low", "Medium", "High"}, [](S& s) -> engine::SoftSunQuality& { return s.shadows.softSunQuality; })
            .blockIf(needsSoftSun);
        addToggle(Page::Quality, "Contact shadows", "Fine sun shadows right where things touch: under pebbles, bolts, leaves and the edge of a box. The normal sun shadow is too coarse for them and starts a little beside the object. Only what is on the screen can cast them. For the sun, not for lamps.", [](S& s) -> bool& { return s.contactShadows.enabled; })
            .blockIf(needsSun);
        addOptions<engine::ContactShadowQuality>(Page::Quality, "Contact shadow quality", "Places looked at on the way to the sun, for every pixel: at most 16, 32 or 64. Fewer is faster, but thin things close to the camera lose their shadow.", {"Low", "Medium", "High"}, [](S& s) -> engine::ContactShadowQuality& { return s.contactShadows.quality; })
            .blockIf(needsContactShadows);
        addToggle(Page::Quality, "Lamp shadows", "Shadows of spot and point lights. All of them share 32 tiles: a spot takes 1, a point light 6. Lights that are large and close to the camera come first, the rest shine without shadows.", [](S& s) -> bool& { return s.shadows.localLights; });
        addChoice<uint32_t>(Page::Quality, "Lamp shadow resolution", "Per tile. 512 takes 32 MB of video memory, 1024 takes 128 MB, 2048 takes 512 MB. Nothing is allocated until a light needs it.", {512, 1024, 2048}, "", [](S& s) -> uint32_t& { return s.shadows.localResolution; })
            .blockIf([this]() -> std::string { return m_settings.shadows.localLights ? "" : "Off, because Lamp shadows is off."; });
        addOptions<engine::WindShadowQuality>(Page::Quality, "Wind shadow quality", "How often the shadows of lamps, and of the sun in the fog, are drawn again while the wind moves the plants in them: every fourth frame, every second or every frame. Less often is faster, but those shadows move in small steps. The sun shadows on the ground always move in every frame. Costs nothing without wind.", {"Low", "Medium", "High"}, [](S& s) -> engine::WindShadowQuality& { return s.shadows.windQuality; });

        addToggle(Page::Quality, "Ambient occlusion", "Darkens corners, gaps and the ground under things, where little light from around gets in. Only the light of the sky, the light probes and the flat ambient light gets darker, never the light of the sun or a lamp.", [](S& s) -> bool& { return s.ambientOcclusion.enabled; });
        addOptions<engine::AmbientOcclusionQuality>(Page::Quality, "Ambient occlusion quality", "Places looked at around every pixel: 16, 36 or 64. Lower is faster and more noisy.", {"Low", "Medium", "High"}, [](S& s) -> engine::AmbientOcclusionQuality& { return s.ambientOcclusion.quality; })
            .blockIf(needsOcclusion);
        addNumber<float>(Page::Quality, "Ambient occlusion strength", "1 = as dark as in reality, above it is a matter of taste, 0 = off.", {.min = 0.0f, .max = Occlusion::k_maxStrength, .speed = 0.01f}, [](S& s) -> float& { return s.ambientOcclusion.strength; })
            .blockIf(needsOcclusion);

        addToggle(Page::Quality, "Reflections", "Screen-space reflections (SSR). Shiny surfaces mirror the things around them: polished metal sharp, rougher surfaces soft. Only what is on the screen can be mirrored, elsewhere the soft reflection of the sky and the light probes stays. Slow in scenes full of shiny metal, most of all at 4K. Seen in the Lit view.", [](S& s) -> bool& { return s.reflections.enabled; });
        addOptions<engine::ReflectionQuality>(Page::Quality, "Reflection quality", "High follows one ray for every pixel. Medium follows one ray for every four pixels and still smooths every pixel: small bumps in metal look smoother. Low does everything for every fourth pixel: fastest and takes the least video memory, but thin lines in shiny surfaces get stairs.", {"Low", "Medium", "High"}, [](S& s) -> engine::ReflectionQuality& { return s.reflections.quality; })
            .blockIf(needsReflections);

        addToggle(Page::Quality, "Bounced light", "Screen-space bounced light (SSGI). Things that are close together light and colour each other: a red wall gives the floor a red glow, a lamp strip lights the wall beside it. Finer than the light probes. Only what is on the screen can do that, elsewhere the light of the probes and the sky stays. Seen in the Lit view.", [](S& s) -> bool& { return s.bouncedLight.enabled; });
        addOptions<engine::BouncedLightQuality>(Page::Quality, "Bounced light quality", "High follows one ray for every pixel. Medium follows one ray for every four pixels, Low for every sixteen, and both smooth only every fourth pixel: faster, less video memory, softer in small corners.", {"Low", "Medium", "High"}, [](S& s) -> engine::BouncedLightQuality& { return s.bouncedLight.quality; })
            .blockIf([this]() -> std::string { return m_settings.bouncedLight.enabled ? "" : "Off, because Bounced light is off."; });

        addOptions<engine::CloudQuality>(Page::Quality, "Cloud quality", "Steps through the cloud layer per pixel: 32, 56 or 96. Only matters in a scene with a Sky.", {"Low", "Medium", "High"}, [](S& s) -> engine::CloudQuality& { return s.sky.cloudQuality; });
        addOptions<engine::FogQuality>(Page::Quality, "Fog quality", "How fine the light in the fog is worked out. Medium and Low are faster and need less video memory, sun rays and lamp cones get softer edges. Only matters in a scene with a Fog.", {"Low", "Medium", "High"}, [](S& s) -> engine::FogQuality& { return s.fog.quality; });
        addToggle(Page::Quality, "Aerial perspective","Far geometry fades into the colour of the air. Needs a Sky in the scene.", [](S& s) -> bool& { return s.sky.aerialPerspective; });

        addNumber<float>(Page::Quality, "Shadow detail near the camera", "0 spreads the shadow detail evenly over the distance, 1 puts most of it close to the camera. Old name: Split lambda.", {.min = 0.0f, .max = 1.0f, .speed = 0.005f}, [](S& s) -> float& { return s.shadows.splitLambda; })
            .setAdvanced().blockIf(needsSun);
        addNumber<float>(Page::Quality, "Shadow offset", "Lifts shadows off the surface so that no stripes appear. Too much and shadows come loose from the objects. Old name: Normal bias.", {.min = 0.0f, .max = 10.0f, .speed = 0.05f, .suffix = " texels"}, [](S& s) -> float& { return s.shadows.normalBias; })
            .setAdvanced().blockIf(needsShadows);
        addNumber<float>(Page::Quality, "Shadow softness", "How wide the edge of a shadow is blurred. Old name: Filter radius.", {.min = 0.0f, .max = 4.0f, .speed = 0.05f, .suffix = " texels"}, [](S& s) -> float& { return s.shadows.filterRadius; })
            .setAdvanced().blockIf(needsShadows);
        addNumber<float>(Page::Quality, "Contact shadow length", "How long a contact shadow can get. Longer also fills larger gaps, but costs more and can put shadows behind things that do not cast any.", {.min = engine::ContactShadowSettings::k_minLength, .max = engine::ContactShadowSettings::k_maxLength, .speed = 0.005f, .suffix = " m"}, [](S& s) -> float& { return s.contactShadows.length; })
            .setAdvanced().blockIf(needsContactShadows);
        addNumber<float>(Page::Quality, "Ambient occlusion radius", "How far away things can still darken a surface. Small = thin dark lines in corners, large = soft wide shade.", {.min = Occlusion::k_minRadius, .max = Occlusion::k_maxRadius, .speed = 0.01f, .suffix = " m"}, [](S& s) -> float& { return s.ambientOcclusion.radius; })
            .setAdvanced().blockIf(needsOcclusion);
        addNumber<float>(Page::Quality, "Reflection roughness limit", "Surfaces rougher than this keep only the soft reflection of the sky and the light probes. 1 = every surface sends rays: the full picture, but slow in every scene. 0.6 leaves out dull surfaces, where the difference is small.", {.min = Mirrors::k_minRoughnessLimit, .max = Mirrors::k_maxRoughnessLimit, .speed = 0.005f}, [](S& s) -> float& { return s.reflections.roughnessLimit; })
            .setAdvanced().blockIf(needsReflections);
    }

    void SettingsDialog::addSceneLook()
    {
        using S = EditorSettings;

        const NumberStyle range{.min = -6.0f, .max = 18.0f, .speed = 0.05f, .decimals = 1, .suffix = " EV"};
        const auto needsAutomatic = [this]() -> std::string { return m_settings.autoExposure.enabled ? "" : "Only used with Auto exposure."; };
        const auto needsBloom = [this]() -> std::string { return m_settings.bloom.enabled ? "" : "Off, because Bloom is off."; };

        addToggle(Page::SceneLook, "Auto exposure", "The camera adapts to the brightness of the picture, like an eye. Turning it off keeps the exposure it has at that moment.", [](S& s) -> bool& { return s.autoExposure.enabled; });
        addNumber<float>(Page::SceneLook, "Exposure", "Brightness the camera is set to (EV100), higher is darker. Sunny day about 15, bright office 7, room with a few lamps 2 to 4, night 0.", {.min = -6.0f, .max = 18.0f, .speed = 0.05f, .suffix = " EV"}, [](S& s) -> float& { return s.exposure; })
            .blockIf([this]() -> std::string { return m_settings.autoExposure.enabled ? "Set by the camera while Auto exposure is on." : ""; });
        addNumber<float>(Page::SceneLook, "Exposure compensation", "Added to what the camera picks. +1 is twice as bright, -1 half as bright.", {.min = -5.0f, .max = 5.0f, .speed = 0.02f, .suffix = " EV"}, [](S& s) -> float& { return s.autoExposure.compensation; })
            .blockIf(needsAutomatic);
        addOptions<engine::TonemapCurve>(Page::SceneLook, "Tonemap", "How very bright colours are brought onto the screen.", {"AgX", "PBR Neutral", "Clamp"}, [](S& s) -> engine::TonemapCurve& { return s.tonemapCurve; });
        addToggle(Page::SceneLook, "Bloom", "Bright things get a soft glow around them.", [](S& s) -> bool& { return s.bloom.enabled; });
        addNumber<float>(Page::SceneLook, "Bloom strength", "Share of the picture replaced by its blurred copy. A real lens scatters a few percent, 0.04 is natural.", {.min = 0.0f, .max = 0.5f, .speed = 0.001f, .decimals = 3}, [](S& s) -> float& { return s.bloom.strength; })
            .blockIf(needsBloom);

        addNumber<float>(Page::SceneLook, "Darkest exposure", "Auto exposure does not go below this. It keeps dark places dark: lower it to see more at night. Old name: Lowest EV.", range, [](S& s) -> float& { return s.autoExposure.minimum; })
            .setAdvanced().blockIf(needsAutomatic).afterEdit([this] { m_settings.autoExposure.minimum = std::min(m_settings.autoExposure.minimum, m_settings.autoExposure.maximum); });
        addNumber<float>(Page::SceneLook, "Brightest exposure", "Auto exposure does not go above this, so very bright places stay bright. Old name: Highest EV.", range, [](S& s) -> float& { return s.autoExposure.maximum; })
            .setAdvanced().blockIf(needsAutomatic).afterEdit([this] { m_settings.autoExposure.maximum = std::max(m_settings.autoExposure.maximum, m_settings.autoExposure.minimum); });
        addNumber<float>(Page::SceneLook, "Adaptation speed", "At 3 the camera has adapted after about a second, at 1 after three.", {.min = 0.1f, .max = 20.0f, .speed = 0.02f, .decimals = 1}, [](S& s) -> float& { return s.autoExposure.speed; })
            .setAdvanced().blockIf(needsAutomatic);
        addNumber<float>(Page::SceneLook, "Bloom radius", "0 = tight glow around bright things, 1 = wide haze.", {.min = 0.0f, .max = 1.0f, .speed = 0.005f}, [](S& s) -> float& { return s.bloom.radius; })
            .setAdvanced().blockIf(needsBloom);
        addNumber<float>(Page::SceneLook, "Flat ambient light", "Fake light: the same amount on every surface, from no source and without shadows. 0 = off. Stands in for bounced light, or for the light of the sky in a scene without a Sky: day about 15000. Old name: Ambient.", {.min = 0.0f, .max = 100000.0f, .speed = 0.1f, .suffix = " lx", .growing = true}, [](S& s) -> float& { return s.ambient; })
            .setAdvanced();
        addNumber<float>(Page::SceneLook, "Glow strength", "Multiplies the glow of every glowing material. Imported materials glow at 500 cd/m2, about as bright as a monitor. Old name: Emissive strength.", {.min = 0.0f, .max = 100.0f, .speed = 0.01f, .suffix = " x", .growing = true}, [](S& s) -> float& { return s.emissiveStrength; })
            .setAdvanced();
    }

    void SettingsDialog::addLightProbes()
    {
        using S = EditorSettings;

        const auto needsProbes = [this]() -> std::string { return m_settings.probes.enabled ? "" : "Off, because Light probes is off."; };

        addToggle(Page::LightProbes, "Light probes", "Off = every scene looks as if it had no Light Probes component, the sky lights everything evenly.", [](S& s) -> bool& { return s.probes.enabled; });
        addStatus(Page::LightProbes, "Probes in this scene", "To add light probes select any entity and press Add Component > Light Probes.", [this] { return describeProbes(); });
        addOptions<engine::DetailLevel>(Page::LightProbes, "Light probe detail", "When models switch to simpler versions in the small pictures the probes take of their surroundings. Full = never, every triangle is drawn: the light looks nearly the same, and in big scenes the probes take very long to get ready. High, Normal, Low = a simpler version may differ by half a pixel, one pixel or two pixels of such a picture. A change starts all probes again.", {"Full", "High", "Normal", "Low"}, [](S& s) -> engine::DetailLevel& { return s.probes.detail; })
            .blockIf(needsProbes);
        addChoice<float>(Page::LightProbes, "Area width", "How far the probes reach, with the camera in the middle. Outside of it the far area takes over. At most 64 probes a side and 16384 in all, then the area gets smaller.", {16.0f, 24.0f, 32.0f, 36.0f, 48.0f, 64.0f}, " m", [](S& s) -> float& { return s.probes.areaWidth; })
            .blockIf(needsProbes);
        addChoice<float>(Page::LightProbes, "Area height", "How far the probes reach up and down.", {4.0f, 8.0f, 9.0f, 12.0f, 16.0f}, " m", [](S& s) -> float& { return s.probes.areaHeight; })
            .blockIf(needsProbes);
        addToggle(Page::LightProbes, "Far area", "A second set of probes around the first, 4 times as wide and high, with its probes 4 times as far apart. It lights what the first one does not reach or has not looked at yet. Off = the sky lights that evenly, which looks like fog. Old name: Coarse grid.", [](S& s) -> bool& { return s.probes.coarseGrid; })
            .blockIf(needsProbes);
        addToggle(Page::LightProbes, "Many bounces", "Light goes on from wall to wall, so it reaches deep into a room. Off = sun, lamps and glow bounce once.", [](S& s) -> bool& { return s.probes.manyBounces; })
            .blockIf(needsProbes);
        addToggle(Page::LightProbes, "Reflections", "Shiny things reflect the room around them, softly. Off = they reflect only the sky, so metal is black in rooms.", [](S& s) -> bool& { return s.probes.reflections; })
            .blockIf(needsProbes);

        addChoice<uint32_t>(Page::LightProbes, "Probe updates per frame", "The most probes that take new pictures in one frame. This is the slow part: more fills the area sooner. When the graphics card needs too long for them, fewer are taken. Old name: Looks per frame.", {1, 2, 4, 8, 16, 32}, "", [](S& s) -> uint32_t& { return s.probes.looksPerFrame; })
            .setAdvanced().blockIf(needsProbes);
        addChoice<uint32_t>(Page::LightProbes, "Relights per frame", "Probes that work out their light again each frame from what they remember. The cheap part.", {128, 256, 512, 1024, 2048, 4096}, "", [](S& s) -> uint32_t& { return s.probes.relightsPerFrame; })
            .setAdvanced().blockIf(needsProbes);
        addChoice<uint32_t>(Page::LightProbes, "Memory for visited places", "Main memory for the pictures of places you have already been, so coming back there needs no new work. When something moves, the places near it are forgotten. 0 = off. Old name: Picture memory.", {0, 256, 512, 1024, 2048, 4096}, " MB", [](S& s) -> uint32_t& { return s.probes.cacheMegabytes; })
            .setAdvanced().blockIf(needsProbes);
        addStatus(Page::LightProbes, "Visited places", "", [this] { return describeProbeCache(); })
            .setAdvanced();
        addToggle(Page::LightProbes, "Rest when still", "Probes stop taking pictures once all of them are up to date, and start again at full speed when an object or material changes. The light itself never rests. Off = they take new pictures all the time.", [](S& s) -> bool& { return s.probes.restWhenStill; })
            .setAdvanced().blockIf(needsProbes);
    }

    void SettingsDialog::addDebugging()
    {
        using S = EditorSettings;

        addToggle(Page::Debugging, "Cluster lights", "Off = every pixel checks every visible light. Same picture, only for comparing speed.", [](S& s) -> bool& { return s.lightClustering; });
        addToggle(Page::Debugging, "Show probes", "Every light probe as a ball in its own light. Red = inside a wall, so it is off. Blue = has not looked yet.", [](S& s) -> bool& { return s.probes.showProbes; });
        addStatus(Page::Debugging, "View mode", "Lit, Base color, Normal and the other views are in the bar above the viewport.", [] { return std::string(); });
    }

    SettingRow& SettingsDialog::addRow(Page page, std::string name, std::string description)
    {
        auto& row = m_area->getContent().add<SettingRow>(std::move(name), std::move(description), k_pageNames[static_cast<size_t>(page)], m_font);
        row.onEdited = [this] { reportChange(); };
        m_entries.push_back({&row, page});
        return row;
    }

    SettingRow& SettingsDialog::addStatus(Page page, std::string name, std::string description, std::function<std::string()> getText)
    {
        SettingRow& row = addRow(page, std::move(name), std::move(description));

        auto& label = row.getContent().add<ui::Label>("");
        label.setElide(ui::Elide::End);
        label.setStretch(1.0f);

        row.onUpdate = [&label, getText = std::move(getText)] { label.setText(getText()); };
        return row;
    }

    SettingRow& SettingsDialog::addToggle(Page page, std::string name, std::string description, Field<bool> field)
    {
        SettingRow& row = addRow(page, std::move(name), std::move(description));
        bind(row, field);

        auto& box = row.getContent().add<ui::Checkbox>();
        box.onChanged = [this, &row, field](bool checked)
        {
            field(m_settings) = checked;
            row.reportEdit();
        };

        row.onUpdate = [this, &box, field] { box.setChecked(field(m_settings)); };
        return row;
    }

    template<typename T>
    SettingRow& SettingsDialog::addNumber(Page page, std::string name, std::string description, NumberStyle style, Field<T> field)
    {
        constexpr float k_growth = 0.01f;

        SettingRow& row = addRow(page, std::move(name), std::move(description));
        bind(row, field);

        auto& number = row.getContent().add<ui::NumberField>();
        number.setRange(style.min, style.max);
        number.setSpeed(style.speed);
        number.setDecimals(style.decimals);
        number.setSuffix(style.suffix);
        number.setStretch(1.0f);
        number.onChanged = [this, &row, field](float value)
        {
            if constexpr(std::is_integral_v<T>)
                field(m_settings) = static_cast<T>(std::lround(value));
            else
                field(m_settings) = value;

            row.reportEdit();
        };

        row.onUpdate = [this, &number, field, growing = style.growing, speed = style.speed]
        {
            number.setValue(static_cast<float>(field(m_settings)));

            if(growing)
                number.setSpeed(std::max(std::abs(number.getValue()) * k_growth, speed));
        };

        return row;
    }

    template<typename T>
    SettingRow& SettingsDialog::addChoice(Page page, std::string name, std::string description, std::vector<T> values, std::string suffix, Field<T> field)
    {
        SettingRow& row = addRow(page, std::move(name), std::move(description));
        bind(row, field);

        const auto choices = std::make_shared<std::vector<T>>(std::move(values));
        const auto getTexts = [choices, suffix = std::move(suffix)]
        {
            std::vector<std::string> texts;

            for(const T value : *choices)
                texts.push_back(std::format("{}{}", value, suffix));

            return texts;
        };

        auto& box = row.getContent().add<ui::ComboBox>();
        box.setItems(getTexts());
        box.setStretch(1.0f);
        box.onSelected = [this, &row, choices, field](size_t index)
        {
            field(m_settings) = (*choices)[index];
            row.reportEdit();
        };

        row.onUpdate = [this, &box, choices, getTexts, field]
        {
            const T value = field(m_settings);
            auto place = std::ranges::lower_bound(*choices, value);

            if(place == choices->end() || *place != value)
            {
                place = choices->insert(place, value);
                box.setItems(getTexts());
            }

            box.setSelected(static_cast<size_t>(place - choices->begin()));
        };

        return row;
    }

    template<typename E>
    SettingRow& SettingsDialog::addOptions(Page page, std::string name, std::string description, std::vector<std::string> options, Field<E> field)
    {
        SettingRow& row = addRow(page, std::move(name), std::move(description));
        bind(row, field);

        auto& box = row.getContent().add<ui::ComboBox>();
        box.setItems(std::move(options));
        box.setStretch(1.0f);
        box.onSelected = [this, &row, field](size_t index)
        {
            field(m_settings) = static_cast<E>(index);
            row.reportEdit();
        };

        row.onUpdate = [this, &box, field] { box.setSelected(static_cast<size_t>(field(m_settings))); };
        return row;
    }

    template<typename T>
    void SettingsDialog::bind(SettingRow& row, Field<T> field)
    {
        row.isDifferent = [this, field] { return field(m_settings) != field(m_defaults); };
        row.onReset = [this, field] { field(m_settings) = field(m_defaults); };
    }

    void SettingsDialog::showRows()
    {
        const std::string words = core::toLower(m_search->getText());
        const bool searching = !words.empty();
        const size_t page = static_cast<size_t>(m_page);

        if(searching != m_searching)
        {
            m_searching = searching;
            m_pages->setSelected(searching ? nullptr : &m_pages->getItem(page));
        }

        size_t shown = 0;
        size_t advanced = 0;

        for(const Entry& entry : m_entries)
        {
            const bool onPage = entry.page == m_page;
            const bool visible = searching ? entry.row->matches(words) : onPage && (m_showsAdvanced || !entry.row->isAdvanced());

            entry.row->setVisible(visible);
            entry.row->setPageShown(searching);
            shown += visible ? 1 : 0;
            advanced += onPage && entry.row->isAdvanced() ? 1 : 0;
        }

        m_heading->setText(searching ? "Search results" : k_pageNames[page]);
        m_note->setText(searching ? std::format("{} found in all pages", shown) : m_font.wrap(k_pageNotes[page], k_width - k_pagesWidth - k_gap * 6.0f));
        m_resetPage->setVisible(!searching);
        m_presetBar->setVisible(!searching && m_page == Page::Quality);
        m_empty->setVisible(shown == 0);
        m_advancedArea->setVisible(!searching && advanced > 0);
        m_advanced->setText(m_showsAdvanced ? "Hide advanced" : std::format("Show advanced ({})", advanced));
    }

    void SettingsDialog::showPresets()
    {
        bool custom = true;

        for(size_t i = 0; i < k_presets.size(); ++i)
        {
            const bool current = isCurrent(k_presets[i]);
            m_presetButtons[i]->setStyle(current ? ui::ButtonStyle::Accent : ui::ButtonStyle::Normal);
            custom &= !current;
        }

        m_customPreset->setVisible(custom);
    }

    void SettingsDialog::applyPreset(const Preset& preset)
    {
        m_settings.upscaling = preset.upscaling;
        m_settings.shadows.resolution = preset.shadowResolution;
        m_settings.shadows.localResolution = preset.localShadowResolution;
        m_settings.shadows.softSunQuality = preset.softSun;
        m_settings.contactShadows.quality = preset.contactShadows;
        m_settings.ambientOcclusion.quality = preset.occlusion;
        m_settings.reflections.quality = preset.reflections;
        m_settings.bouncedLight.quality = preset.bouncedLight;
        m_settings.sky.cloudQuality = preset.clouds;
        m_settings.fog.quality = preset.fog;
        m_settings.shadows.windQuality = preset.windShadows;
        m_settings.modelDetail = preset.detail;
        m_settings.shadows.detail = preset.detail;
        reportChange();
    }

    bool SettingsDialog::isCurrent(const Preset& preset) const
    {
        return m_settings.upscaling == preset.upscaling && m_settings.shadows.resolution == preset.shadowResolution && m_settings.shadows.localResolution == preset.localShadowResolution
            && m_settings.ambientOcclusion.quality == preset.occlusion && m_settings.reflections.quality == preset.reflections && m_settings.bouncedLight.quality == preset.bouncedLight
            && m_settings.shadows.softSunQuality == preset.softSun && m_settings.contactShadows.quality == preset.contactShadows && m_settings.sky.cloudQuality == preset.clouds && m_settings.fog.quality == preset.fog && m_settings.shadows.windQuality == preset.windShadows && m_settings.modelDetail == preset.detail && m_settings.shadows.detail == preset.detail;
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
        return std::format("{} remembered, {:.0f} MB", stats.cachedProbes, static_cast<double>(stats.probeCacheBytes) / k_megabyte);
    }
} //namespace vlx::editor
