#ifndef VLX_ENGINE_LOCAL_EXPOSURE_SETTINGS_HPP
#define VLX_ENGINE_LOCAL_EXPOSURE_SETTINGS_HPP

namespace vlx::engine
{
    struct LocalExposureSettings
    {
        static constexpr float k_mostDetail = 2.0f;

        float highlightContrast{0.8f};
        float shadowContrast{0.8f};
        float detailStrength{1.0f};

        static constexpr LocalExposureSettings off() { return {1.0f, 1.0f, 1.0f}; }

        bool operator==(const LocalExposureSettings&) const = default;
        bool changesPicture() const { return *this != off(); }
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_LOCAL_EXPOSURE_SETTINGS_HPP
