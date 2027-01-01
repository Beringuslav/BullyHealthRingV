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

    inline Rgba8 LerpColor(const Rgba8& from, const Rgba8& to, double amount) noexcept
    {
        amount = std::clamp(amount, 0.0, 1.0);
        const auto channel = [amount](std::uint8_t a, std::uint8_t b) noexcept
        {
            const double value = static_cast<double>(a) +
                (static_cast<double>(b) - static_cast<double>(a)) * amount;
            // Avoid floating-point representation error at exact half-channel values.
            return static_cast<std::uint8_t>(std::lround(value + 1.0e-9));
        };
        return { channel(from.r, to.r), channel(from.g, to.g),
                 channel(from.b, to.b), channel(from.a, to.a) };
    }

    // The Warriors-inspired health palette: green -> orange -> dark red -> black.
    // The four stops are evenly spaced over normalized health [0, 1].
    inline Rgba8 SelectHealthMeterColor(double normalizedHealth) noexcept
    {
        if (!std::isfinite(normalizedHealth))
            normalizedHealth = 0.0;
        const double health = std::clamp(normalizedHealth, 0.0, 1.0);
        constexpr Rgba8 green{ 98, 175, 2, 255 };   // #62AF02 at 100%
        constexpr Rgba8 orange{ 204, 99, 5, 255 };  // #CC6305 at 66.7%
        constexpr Rgba8 red{ 166, 28, 46, 255 };    // #A61C2E at 33.3%
        constexpr Rgba8 black{ 0, 0, 0, 255 };      // #000000 at 0%

        if (health >= 2.0 / 3.0)
            return LerpColor(orange, green, (health - 2.0 / 3.0) * 3.0);
        if (health >= 1.0 / 3.0)
            return LerpColor(red, orange, (health - 1.0 / 3.0) * 3.0);
        return LerpColor(black, red, health * 3.0);
    }

    inline constexpr Rgba8 SelectArmorMeterColor() noexcept
    {
        return { 120, 122, 123, 255 }; // #787A7B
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
