#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace bhrv
{
    struct Rgba8
    {
        std::uint8_t r{};
        std::uint8_t g{};
        std::uint8_t b{};
        std::uint8_t a{255};
    };

    // Palette IDs used by GTA V's HUD colour table.
    enum class HudColorId : int
    {
        RedDark = 8,
        GreenDark = 20,
        RadarHealth = 25,
        RadarDamage = 27
    };

    struct HealthMeterColors
    {
        Rgba8 fill{};
        Rgba8 empty{};
    };

    // Mirrors GTa4StyleRadar's MINIMAP.as health warning transition:
    // 25% and below is the low-health state.
    inline bool IsLowHealth(double normalizedHealth) noexcept
    {
        return std::isfinite(normalizedHealth) && normalizedHealth <= 0.25;
    }

    // The caller supplies colours resolved from GTA V's live HUD palette.
    // This keeps the policy independent from the game's native-call layer
    // and avoids hard-coded RGB values.
    inline HealthMeterColors SelectHealthMeterColors(
        double normalizedHealth,
        const Rgba8& radarHealth,
        const Rgba8& greenDark,
        const Rgba8& radarDamage,
        const Rgba8& redDark) noexcept
    {
        if (IsLowHealth(normalizedHealth))
            return { radarDamage, redDark };

        return { radarHealth, greenDark };
    }

    inline double NormalizeHealth(double health, double maximumHealth) noexcept
    {
        if (!std::isfinite(health) || !std::isfinite(maximumHealth) ||
            health <= 0.0 || maximumHealth <= 0.0)
            return 0.0;

        return std::clamp(health / maximumHealth, 0.0, 1.0);
    }
}
