#include "preferences_view.hpp"

#include "vellumix/ui/section.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace vlx::editor
{
    namespace
    {
        constexpr float k_nameWidth = 128.0f;
        constexpr double k_megabyte = 1024.0 * 1024.0;

        std::string getName(gpu::PresentMode mode)
        {
            switch(mode)
            {
                case gpu::PresentMode::Fifo: return "Fifo (vsync)";
                case gpu::PresentMode::Mailbox: return "Mailbox (no vsync, no tearing)";
                case gpu::PresentMode::Immediate: return "Immediate (no vsync, may tear)";
            }

            return "Unknown";
        }
    } //namespace

    PreferencesView::PreferencesView(EditorSettings& settings, const gpu::Swapchain& swapchain) : m_settings(settings), m_swapchain(swapchain)
    {
        constexpr float k_gap = 8.0f;

        setLayout({ui::Direction::Column, 0.0f, math::Vec2(k_gap)});

        m_area = &add<ui::ScrollArea>();
        m_area->setStretch(1.0f);
        m_area->getContent().setLayout({ui::Direction::Column, k_gap});

        addDisplay();
        addRendering();
        addSky();
        addBloom();
        addShadows();
        addAmbientOcclusion();
        addLightProbes();
    }

    void PreferencesView::setSceneRenderer(const engine::SceneRenderer* sceneRenderer)
    {
        m_sceneRenderer = sceneRenderer;
    }

    void PreferencesView::update()
    {
        for(PropertyList* list : m_lists)
            if(list->getParent()->isVisible())
                list->update();
    }

    PropertyList& PreferencesView::addSection(std::string title)
    {
        auto& section = m_area->getContent().add<ui::Section>(std::move(title));
        m_lists.push_back(&section.getContent().add<PropertyList>(k_nameWidth));
        return *m_lists.back();
    }

    void PreferencesView::addDisplay()
    {
        PropertyList& list = addSection("Display");

        const auto getVsync = [this] { return m_settings.vsync; };
        const auto setVsync = [this](bool vsync)
        {
            m_settings.vsync = vsync;
            reportDisplay();
        };

        const auto getMaxFps = [this] { return static_cast<float>(m_settings.maxFps); };
        const auto setMaxFps = [this](float maxFps)
        {
            m_settings.maxFps = static_cast<int>(std::lround(maxFps));
            reportDisplay();
        };

        list.addCheckbox("Vsync", getVsync, setVsync);
        list.addText([this] { return "Present mode: " + getName(m_swapchain.getPresentMode()); });
        list.addNumber("Max FPS", {.min = 0.0f, .max = 1000.0f, .speed = 1.0f, .decimals = 0}, getMaxFps, setMaxFps)
            .describe("0 = unlimited. Keeps the GPU and fans calm when vsync is off.");
    }

    void PreferencesView::addRendering()
    {
        engine::AutoExposureSettings& exposure = m_settings.autoExposure;
        const NumberStyle range{.min = -6.0f, .max = 18.0f, .speed = 0.05f, .decimals = 1, .suffix = " EV"};
        const auto isAutomatic = [&exposure] { return exposure.enabled; };
        PropertyList& list = addSection("Rendering");

        list.addCheckbox("Auto exposure", makeProperty(exposure.enabled))
            .describe("The camera adapts to the brightness of the picture, like an eye.\nTurning it off keeps the exposure it has at that moment.");
        list.addNumber("Exposure", {.min = -6.0f, .max = 18.0f, .speed = 0.05f, .suffix = " EV"}, makeProperty(m_settings.exposure))
            .describe("Editor camera exposure (EV100), higher is darker.\nSunny day ~15, bright office ~7, room with a few lamps ~2 to 4, night ~0.")
            .enableIf([&exposure] { return !exposure.enabled; });
        list.addNumber("Compensation", {.min = -5.0f, .max = 5.0f, .speed = 0.02f, .suffix = " EV"}, makeProperty(exposure.compensation))
            .describe("Added to what the camera picks. +1 is twice as bright, -1 half as bright.")
            .showIf(isAutomatic);
        list.addNumber("Lowest EV", range, [&exposure] { return exposure.minimum; }, [&exposure](float value) { exposure.minimum = std::min(value, exposure.maximum); })
            .describe("The camera does not go below this. It keeps dark places dark: lower it to see more at night.")
            .showIf(isAutomatic);
        list.addNumber("Highest EV", range, [&exposure] { return exposure.maximum; }, [&exposure](float value) { exposure.maximum = std::max(value, exposure.minimum); })
            .describe("The camera does not go above this, so very bright places stay bright.")
            .showIf(isAutomatic);
        list.addNumber("Adaptation speed", {.min = 0.1f, .max = 20.0f, .speed = 0.02f, .decimals = 1}, makeProperty(exposure.speed))
            .describe("At 3 the camera has adapted after about a second, at 1 after three.")
            .showIf(isAutomatic);
        list.addNumber("Ambient", {.min = 0.0f, .max = 100000.0f, .speed = 0.1f, .suffix = " lx", .growing = true}, makeProperty(m_settings.ambient))
            .describe("Fake light: the same amount on every surface, from no source and without shadows. 0 = off.\nStands in for bounced light, or for the light of the sky in a scene without a Sky: day ~15000.");
        list.addNumber("Emissive strength", {.min = 0.0f, .max = 100.0f, .speed = 0.01f, .suffix = " x", .growing = true}, makeProperty(m_settings.emissiveStrength))
            .describe("Multiplies the glow of every emissive material.\nImported materials glow at 500 cd/m2, about as bright as a monitor.");
        list.addOptions("Tonemap", {"AgX", "PBR Neutral", "Clamp"}, makeProperty(m_settings.tonemapCurve));
        list.addOptions("Anti-aliasing", {"Off", "FXAA", "TAA"}, makeProperty(m_settings.antiAliasing))
            .describe("Smooths the stairs on edges.\nFXAA = finds edges in the finished picture and blends them. Fast, a little softer.\nTAA = mixes every frame with the ones before it. Smoothest edges, less flicker.");
        list.addNumber("Sharpness", {.min = 0.0f, .max = 1.0f, .speed = 0.005f}, makeProperty(m_settings.sharpness))
            .describe("Makes the picture crisp again after TAA. 0 = off, 0.3 is natural, 1 is too much for most scenes.")
            .showIf([this] { return m_settings.antiAliasing == engine::AntiAliasing::Taa; });
        list.addOptions("View", {"Lit", "Base color", "Normal", "Roughness", "Metallic", "Occlusion", "Cascades", "Light count", "Emissive", "Motion"}, makeProperty(m_settings.debugView))
            .describe("What the viewport shows.\nMotion = how far every pixel moved since the last frame, red sideways, green up and down.");
        list.addCheckbox("Cluster lights", makeProperty(m_settings.lightClustering))
            .describe("Off = every pixel checks every visible light. Same picture, only for comparing speed.");
    }

    void PreferencesView::addSky()
    {
        PropertyList& list = addSection("Sky");

        list.addOptions("Cloud quality", {"Low", "Medium", "High"}, makeProperty(m_settings.sky.cloudQuality))
            .describe("Steps through the cloud layer per pixel: 32, 56 or 96. Clouds are drawn at half resolution.");
        list.addCheckbox("Aerial perspective", makeProperty(m_settings.sky.aerialPerspective))
            .describe("Far geometry fades into the colour of the air. Needs a Sky in the scene.");
    }

    void PreferencesView::addBloom()
    {
        engine::BloomSettings& bloom = m_settings.bloom;
        const auto isOn = [&bloom] { return bloom.enabled; };
        PropertyList& list = addSection("Bloom");

        list.addCheckbox("Bloom", makeProperty(bloom.enabled));
        list.addNumber("Strength", {.min = 0.0f, .max = 0.5f, .speed = 0.001f, .decimals = 3}, makeProperty(bloom.strength))
            .describe("Share of the picture replaced by its blurred copy.\nA real lens scatters a few percent, 0.04 is natural.")
            .enableIf(isOn);
        list.addNumber("Radius", {.min = 0.0f, .max = 1.0f, .speed = 0.005f}, makeProperty(bloom.radius))
            .describe("0 = tight glow around bright things, 1 = wide haze.")
            .enableIf(isOn);
    }

    void PreferencesView::addShadows()
    {
        engine::ShadowSettings& shadows = m_settings.shadows;
        const auto hasSun = [&shadows] { return shadows.enabled; };
        const auto hasLocal = [&shadows] { return shadows.localLights; };
        const auto hasAny = [&shadows] { return shadows.enabled || shadows.localLights; };
        PropertyList& list = addSection("Shadows");

        list.addCheckbox("Sun shadows", makeProperty(shadows.enabled));
        list.addChoice("Resolution", {512.0f, 1024.0f, 2048.0f, 4096.0f}, "", makeProperty(shadows.resolution))
            .describe("Per cascade. The atlas holds 4 cascades, so 2048 is a 4096x4096 depth texture (64 MB).")
            .enableIf(hasSun);
        list.addNumber("Distance", {.min = 1.0f, .max = 2000.0f, .speed = 1.0f, .decimals = 0, .suffix = " m"}, makeProperty(shadows.distance))
            .enableIf(hasSun);
        list.addNumber("Split lambda", {.min = 0.0f, .max = 1.0f, .speed = 0.005f}, makeProperty(shadows.splitLambda))
            .describe("0 = even splits, 1 = logarithmic (more detail near the camera).")
            .enableIf(hasSun);
        list.addCheckbox("Local light shadows", makeProperty(shadows.localLights))
            .describe("Shadows of spot and point lights. All of them share 32 tiles: a spot takes 1, a point light 6.\nLights that are large and close to the camera come first, the rest shine without shadows.");
        list.addChoice("Local resolution", {512.0f, 1024.0f, 2048.0f}, "", makeProperty(shadows.localResolution))
            .describe("Per tile. 512 takes 32 MB of video memory, 1024 takes 128 MB, 2048 takes 512 MB.\nNothing is allocated until a light needs it.")
            .enableIf(hasLocal);
        list.addNumber("Normal bias", {.min = 0.0f, .max = 10.0f, .speed = 0.05f, .suffix = " texels"}, makeProperty(shadows.normalBias))
            .enableIf(hasAny);
        list.addNumber("Filter radius", {.min = 0.0f, .max = 4.0f, .speed = 0.05f, .suffix = " texels"}, makeProperty(shadows.filterRadius))
            .enableIf(hasAny);
    }

    void PreferencesView::addAmbientOcclusion()
    {
        using Settings = engine::AmbientOcclusionSettings;

        Settings& occlusion = m_settings.ambientOcclusion;
        const auto isOn = [&occlusion] { return occlusion.enabled; };
        PropertyList& list = addSection("Ambient Occlusion");

        list.addCheckbox("Ambient occlusion", makeProperty(occlusion.enabled))
            .describe("Darkens corners, gaps and the ground under things, where little light from around gets in.\nOnly the light of the sky, the light probes and Ambient gets darker, never the light of the sun or a lamp.\nThe View \"Occlusion\" shows it alone.");
        list.addNumber("Strength", {.min = 0.0f, .max = Settings::k_maxStrength, .speed = 0.01f}, makeProperty(occlusion.strength))
            .describe("1 = as dark as in reality, above it is a matter of taste, 0 = off.")
            .enableIf(isOn);
        list.addNumber("Radius", {.min = Settings::k_minRadius, .max = Settings::k_maxRadius, .speed = 0.01f, .suffix = " m"}, makeProperty(occlusion.radius))
            .describe("How far away things can still darken a surface.\nSmall = thin dark lines in corners, large = soft wide shade.")
            .enableIf(isOn);
        list.addOptions("Quality", {"Low", "Medium", "High"}, makeProperty(occlusion.quality))
            .describe("Places looked at around every pixel: 16, 36 or 64. Lower is faster and more noisy.")
            .enableIf(isOn);
    }

    void PreferencesView::addLightProbes()
    {
        engine::ProbeSettings& probes = m_settings.probes;
        const auto isOn = [&probes] { return probes.enabled; };
        PropertyList& list = addSection("Light Probes");

        list.addCheckbox("Light probes", makeProperty(probes.enabled))
            .describe("Off = every scene looks as if it had no Light Probes component, the sky lights everything evenly.\nSpacing, detail and strengths are set on the component, because they belong to the scene.");
        list.addText([this] { return describeProbes(); })
            .describe("To add light probes select any entity and press Add Component > Light Probes.")
            .showIf(isOn);
        list.addText([this] { return describeProbeCache(); })
            .showIf([this, &probes] { return probes.enabled && probes.cacheMegabytes > 0 && getStats().probes > 0; });
        list.addChoice("Area width", {16.0f, 24.0f, 32.0f, 36.0f, 48.0f, 64.0f}, " m", makeProperty(probes.areaWidth))
            .describe("How far the grid reaches, with the camera in the middle. Outside of it the coarse grid takes over.\nAt most 64 probes a side and 16384 in all, then the area gets smaller.")
            .showIf(isOn);
        list.addChoice("Area height", {4.0f, 8.0f, 9.0f, 12.0f, 16.0f}, " m", makeProperty(probes.areaHeight))
            .showIf(isOn);
        list.addCheckbox("Coarse grid", makeProperty(probes.coarseGrid))
            .describe("A second grid around the first, 4 times as wide and high, with its probes 4 times as far apart.\nIt lights what the first one does not reach or has not looked at yet.\nOff = the sky lights that evenly, which looks like fog.")
            .showIf(isOn);
        list.addChoice("Looks per frame", {1.0f, 2.0f, 4.0f, 8.0f, 16.0f, 32.0f}, "", makeProperty(probes.looksPerFrame))
            .describe("Probes that take new pictures each frame.\nThis is the slow part, mostly on the CPU: more fills the grid sooner.")
            .showIf(isOn);
        list.addCheckbox("Rest when still", makeProperty(probes.restWhenStill))
            .describe("Probes stop taking pictures once all of them are up to date,\nand start again at full speed when an object or material changes.\nThe light itself never rests. Off = they take new pictures all the time.")
            .showIf(isOn);
        list.addChoice("Relights per frame", {128.0f, 256.0f, 512.0f, 1024.0f, 2048.0f, 4096.0f}, "", makeProperty(probes.relightsPerFrame))
            .describe("Probes that work out their light again each frame from what they remember. The cheap part.")
            .showIf(isOn);
        list.addChoice("Picture memory", {0.0f, 256.0f, 512.0f, 1024.0f, 2048.0f, 4096.0f}, " MB", makeProperty(probes.cacheMegabytes))
            .describe("Main memory for the pictures of places you have already been, so coming back there needs no new looks.\nOnly pictures are kept, the light is always worked out fresh.\nWhen something moves, the places near it are forgotten. 0 = off.")
            .showIf(isOn);
        list.addCheckbox("Many bounces", makeProperty(probes.manyBounces))
            .describe("Light goes on from wall to wall, so it reaches deep into a room.\nOff = sun, lamps and glow bounce once.")
            .showIf(isOn);
        list.addCheckbox("Reflections", makeProperty(probes.reflections))
            .describe("Shiny things reflect the room around them, softly.\nOff = they reflect only the sky, so metal is black in rooms.")
            .showIf(isOn);
        list.addCheckbox("Show probes", makeProperty(probes.showProbes))
            .describe("Every probe as a ball in its own light.\nRed = inside a wall, so it is off. Blue = has not looked yet.")
            .showIf(isOn);
    }

    void PreferencesView::reportDisplay() const
    {
        if(onDisplayChanged)
            onDisplayChanged();
    }

    engine::SceneRenderer::Stats PreferencesView::getStats() const
    {
        return m_sceneRenderer ? m_sceneRenderer->getStats() : engine::SceneRenderer::Stats{};
    }

    std::string PreferencesView::describeProbes() const
    {
        const engine::SceneRenderer::Stats stats = getStats();

        if(stats.probes == 0)
            return "No Light Probes component in this scene";

        const bool resting = stats.probeLooks == 0 && stats.readyProbes == stats.probes;
        return std::format("{} of {} ready, {:.0f} MB{}", stats.readyProbes, stats.probes, static_cast<double>(stats.probeMemoryBytes) / k_megabyte, resting ? ", resting" : "");
    }

    std::string PreferencesView::describeProbeCache() const
    {
        const engine::SceneRenderer::Stats stats = getStats();
        return std::format("{} remembered, {:.0f} MB of main memory", stats.cachedProbes, static_cast<double>(stats.probeCacheBytes) / k_megabyte);
    }
} //namespace vlx::editor
