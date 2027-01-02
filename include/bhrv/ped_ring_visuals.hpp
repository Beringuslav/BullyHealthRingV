#pragma once

#include "bhrv/health_meter_color.hpp"

namespace bhrv
{
    struct PedRingSettings
    {
        double outerHealthRadius{ 0.7 };
        double innerArmorRadiusScale{ 0.70 };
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
        double backgroundSweep{ 1.0 };
        double foregroundSweep{};
        double normalizedFill{};
        double radius{};
        Rgba8 color{};
    };

    struct PedRingVisuals
    {
        RingLayer outerHealth{};
        RingLayer innerArmor{};
    };

    // Pause/front-end menus should not retain world-space ped indicators.
    inline bool ShouldRenderWorldMeters(bool pauseMenuActive) noexcept
    {
        return !pauseMenuActive;
    }

    inline PedRingVisuals BuildPedRingVisuals(
        const PedRingSettings& settings,
        const PedMeterValues& values) noexcept
    {
        PedRingVisuals result{};
        result.outerHealth.visible = true;
        result.outerHealth.normalizedFill =
            NormalizeHealth(values.health, values.maximumHealth);
        result.outerHealth.foregroundSweep = result.outerHealth.normalizedFill;
        result.outerHealth.radius = settings.outerHealthRadius;
        result.outerHealth.color =
            SelectHealthMeterColor(result.outerHealth.normalizedFill);

        const double normalizedArmor =
            NormalizeArmor(values.armor, values.maximumArmor);
        // Armour visibility is intrinsic: show the inner ring only while this
        // ped has armour. There is deliberately no user-facing toggle.
        result.innerArmor.visible = normalizedArmor > 0.0;
        result.innerArmor.normalizedFill = normalizedArmor;
        result.innerArmor.foregroundSweep = normalizedArmor;
        result.innerArmor.radius =
            settings.outerHealthRadius * settings.innerArmorRadiusScale;
        result.innerArmor.color = SelectArmorMeterColor();
        return result;
    }
}
