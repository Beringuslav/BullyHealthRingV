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
        BlueDark = 11,
        GreenDark = 20,
        RadarHealth = 25,
        RadarArmour = 26,
        RadarDamage = 27
    };

    struct HealthMeterColors
    {
        Rgba8 fill{};
        Rgba8 empty{};
    };

    // Mirrors GTa4StyleRadar's health warning transition:
    // 25% and below is the low-health state.
    inline bool IsLowHealth(double normalizedHealth) noexcept
    {
        return std::isfinite(normalizedHealth) && normalizedHealth <= 0.25;
    }

    // The caller supplies colours resolved from GTA V's live HUD palette.
    // No RGB values are hard-coded here.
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

    inline HealthMeterColors SelectArmorMeterColors(
        const Rgba8& radarArmor,
        const Rgba8& blueDark) noexcept
    {
        return { radarArmor, blueDark };
    }

    inline double NormalizeMeter(double value, double maximum) noexcept
    {
        if (!std::isfinite(value) || !std::isfinite(maximum) ||
            value <= 0.0 || maximum <= 0.0)
            return 0.0;

        return std::clamp(value / maximum, 0.0, 1.0);
    }

    inline double NormalizeHealth(double health, double maximumHealth) noexcept
    {
        return NormalizeMeter(health, maximumHealth);
    }

    inline double NormalizeArmor(double armor, double maximumArmor) noexcept
    {
        return NormalizeMeter(armor, maximumArmor);
    }
}
