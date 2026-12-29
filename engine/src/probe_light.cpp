#include "probe_light.hpp"

#include "glm/gtc/packing.hpp"

#include <algorithm>
#include <cmath>

namespace vlx::engine
{
    namespace
    {
        bool isSimilarBrightness(const math::Vec3& a, const math::Vec3& b)
        {
            constexpr float k_share = 0.1f;

            const float strongest = std::max({a.x, a.y, a.z, b.x, b.y, b.z});
            const math::Vec3 difference = glm::abs(a - b);

            return std::max({difference.x, difference.y, difference.z}) <= strongest * k_share;
        }
    } //namespace

    bool ProbeLighting::isSimilar(const ProbeLighting& other) const
    {
        constexpr float k_leastCosine = 0.9986f;

        components::Sky otherSky = other.sky;
        otherSky.windDirection = sky.windDirection;
        otherSky.windSpeed = sky.windSpeed;

        if(sky != otherSky || bounceStrength != other.bounceStrength || glowStrength != other.glowStrength)
            return false;

        if(!isSimilarBrightness(sunIlluminance, other.sunIlluminance) || !isSimilarBrightness(skyBrightness, other.skyBrightness))
            return false;

        const bool isDark = sunIlluminance == math::Vec3(0.0f) && skyBrightness == math::Vec3(0.0f);
        return isDark || math::dot(sunDirection, other.sunDirection) >= k_leastCosine;
    }

    bool ProbeLight::isClose(Words other) const
    {
        constexpr float k_share = 0.03f;
        constexpr float k_unseen = 0.001f;

        float difference = 0.0f;
        float total = 0.0f;

        for(uint32_t i = 0; i < k_softLightWords; ++i)
        {
            const math::Vec3 mine = glm::unpackF3x9_E1x5(words[i]);
            const math::Vec3 theirs = glm::unpackF3x9_E1x5(other[i]);

            for(int channel = 0; channel < 3; ++channel)
            {
                difference += std::abs(mine[channel] - theirs[channel]);
                total += mine[channel];
            }
        }

        return difference <= total * k_share + k_unseen * k_softLightWords;
    }
} //namespace vlx::engine
