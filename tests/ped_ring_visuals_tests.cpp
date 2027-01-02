#include "bhrv/ped_ring_visuals.hpp"

#include <cassert>

using namespace bhrv;

int main()
{
    PedRingSettings settings{};
    assert(settings.innerArmorRadiusScale == 0.74);
    assert(ShouldRenderWorldMeters(false));
    assert(!ShouldRenderWorldMeters(true));

    PedMeterValues values{ 80.0, 100.0, 40.0, 100.0 };
    const auto both = BuildPedRingVisuals(settings, values);

    assert(both.outerHealth.visible);
    assert(both.innerArmor.visible);
    assert(both.outerHealth.normalizedFill == 0.8);
    assert(both.innerArmor.normalizedFill == 0.4);
    assert(both.outerHealth.radius > both.innerArmor.radius);
    assert(both.innerArmor.radius == both.outerHealth.radius * 0.74);
    assert(both.outerHealth.color.r == SelectHealthMeterColor(0.8).r);
    assert(both.innerArmor.color.r == 120);
    assert(both.innerArmor.color.g == 122);
    assert(both.innerArmor.color.b == 123);

    assert(both.outerHealth.backgroundSweep == 1.0);
    assert(both.innerArmor.backgroundSweep == 1.0);
    assert(both.outerHealth.foregroundSweep == 0.8);
    assert(both.innerArmor.foregroundSweep == 0.4);

    values.armor = 0.0;
    const auto noArmor = BuildPedRingVisuals(settings, values);
    assert(noArmor.outerHealth.visible);
    assert(!noArmor.innerArmor.visible);

    // Armour visibility is automatic and cannot be disabled through settings.
    values.armor = 50.0;
    const auto automatic = BuildPedRingVisuals(settings, values);
    assert(automatic.innerArmor.visible);
    assert(automatic.outerHealth.visible);
    return 0;
}
