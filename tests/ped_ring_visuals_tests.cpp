#include "bhrv/ped_ring_visuals.hpp"

#include <cassert>

using namespace bhrv;

int main()
{
    const Rgba8 health{ 1, 2, 3, 255 };
    const Rgba8 greenDark{ 4, 5, 6, 255 };
    const Rgba8 damage{ 7, 8, 9, 255 };
    const Rgba8 redDark{ 10, 11, 12, 255 };
    const Rgba8 armor{ 13, 14, 15, 255 };
    const Rgba8 blueDark{ 16, 17, 18, 255 };

    PedRingSettings settings{};
    PedMeterValues values{ 80.0, 100.0, 40.0, 100.0 };

    const auto both = BuildPedRingVisuals(
        settings, values, health, greenDark, damage, redDark, armor, blueDark);

    assert(both.outerHealth.visible);
    assert(both.innerArmor.visible);
    assert(both.outerHealth.normalizedFill == 0.8);
    assert(both.innerArmor.normalizedFill == 0.4);
    assert(both.outerHealth.radius > both.innerArmor.radius);
    assert(both.outerHealth.colors.fill.r == health.r);
    assert(both.innerArmor.colors.fill.r == armor.r);

    // Both indicators draw the complete hpbg base, then reveal hpfg
    // only across the current meter fraction.
    assert(both.outerHealth.backgroundSweep == 1.0);
    assert(both.innerArmor.backgroundSweep == 1.0);
    assert(both.outerHealth.foregroundSweep == 0.8);
    assert(both.innerArmor.foregroundSweep == 0.4);

    // No armour means only the outer health ring is shown.
    values.armor = 0.0;
    const auto noArmor = BuildPedRingVisuals(
        settings, values, health, greenDark, damage, redDark, armor, blueDark);
    assert(noArmor.outerHealth.visible);
    assert(!noArmor.innerArmor.visible);

    // An exhausted armour meter also disappears by default.
    settings.hideArmorRingWhenEmpty = false;
    const auto emptyArmorVisible = BuildPedRingVisuals(
        settings, values, health, greenDark, damage, redDark, armor, blueDark);
    assert(emptyArmorVisible.innerArmor.visible);
    assert(emptyArmorVisible.innerArmor.normalizedFill == 0.0);
    assert(emptyArmorVisible.innerArmor.foregroundSweep == 0.0);
    assert(emptyArmorVisible.innerArmor.backgroundSweep == 1.0);

    settings.showArmorRing = false;
    const auto disabled = BuildPedRingVisuals(
        settings, values, health, greenDark, damage, redDark, armor, blueDark);
    assert(!disabled.innerArmor.visible);
    assert(disabled.outerHealth.visible);

    return 0;
}
