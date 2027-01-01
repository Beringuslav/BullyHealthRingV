#pragma once

#include "bhrv/health_meter_color.hpp"

namespace bhrv
{
    struct PedRingSettings
    {
        bool showArmorRing{ true };
        bool hideArmorRingWhenEmpty{ true };
        double outerHealthRadius{ 0.7 };
        double innerArmorRadiusScale{ 0.62 };
    };

    struct PedMeterValues
    {
        double health{};
        double maximumHealth{};
        double armor{};
        double maximumArmor{};
    };

    struct RingLayer
    {
        bool visible{ false };
        // hpbg is drawn as a complete base ring; hpfg is drawn as the
        // value-dependent foreground sweep over it.
        double backgroundSweep{ 1.0 };
        double foregroundSweep{};
        double normalizedFill{};
        double radius{};
        HealthMeterColors colors{};
    };

    struct PedRingVisuals
    {
        // The health meter is always the outer ring.
        RingLayer outerHealth{};
        // The armor meter, when present, is always the inner ring.
        RingLayer innerArmor{};
    };

    inline PedRingVisuals BuildPedRingVisuals(
        const PedRingSettings& settings,
        const PedMeterValues& values,
        const Rgba8& radarHealth,
        const Rgba8& greenDark,
        const Rgba8& radarDamage,
        const Rgba8& redDark,
        const Rgba8& radarArmor,
        const Rgba8& blueDark) noexcept
    {
        PedRingVisuals result{};

        result.outerHealth.visible = true;
        result.outerHealth.normalizedFill =
            NormalizeHealth(values.health, values.maximumHealth);
        result.outerHealth.foregroundSweep = result.outerHealth.normalizedFill;
        result.outerHealth.radius = settings.outerHealthRadius;
        result.outerHealth.colors = SelectHealthMeterColors(
            result.outerHealth.normalizedFill,
            radarHealth, greenDark, radarDamage, redDark);

        const double normalizedArmor =
            NormalizeArmor(values.armor, values.maximumArmor);
        const bool armorHasValue = normalizedArmor > 0.0;

        result.innerArmor.visible =
            settings.showArmorRing &&
            (!settings.hideArmorRingWhenEmpty || armorHasValue);
        result.innerArmor.normalizedFill = normalizedArmor;
        result.innerArmor.foregroundSweep = normalizedArmor;
        result.innerArmor.radius =
            settings.outerHealthRadius * settings.innerArmorRadiusScale;
        result.innerArmor.colors =
            SelectArmorMeterColors(radarArmor, blueDark);

        return result;
    }
}
