#include "bhrv/config.hpp"

#include <cassert>
#include <cmath>

using namespace bhrv;

int main()
{
    const ModConfig defaults = ParseConfig("");
    assert(!defaults.pedSelection.showTargetedPed);
    assert(defaults.pedSelection.showNearbyPeds);
    assert(!defaults.pedSelection.showAttackingPeds);
    assert(defaults.rings.showArmorRing);
    assert(defaults.rings.hideArmorRingWhenEmpty);
    assert(defaults.ringRadius == 0.7);
    assert(defaults.enableWaveEffect);
    assert(defaults.rings.outerHealthRadius == 0.7);
    assert(defaults.hudColorRefreshMs == 250);

    const char* ini = R"ini(
[OtherSection]
ShowNearbyPeds=0
[BullyHealthRingV]
; The three selection modes can be combined.
showtargetedped = 1
ShowNearbyPeds=0
ShowAttackingPeds=yes
TintByHealth=off
EnableWaveEffect=0
SkipPedsInVehicles=0
RingRadius=1.25
MaxDistance=42
MaxHeightDiff=8
FootOffset=1.1
GroundLift=0.08
ShowArmorRing=1
HideArmorRingWhenEmpty=0
ArmorRingRadiusScale=0.7
HudColorRefreshMs=500
)ini";

    const ModConfig parsed = ParseConfig(ini);
    assert(parsed.pedSelection.showTargetedPed);
    assert(!parsed.pedSelection.showNearbyPeds);
    assert(parsed.pedSelection.showAttackingPeds);
    assert(!parsed.tintByHealth);
    assert(!parsed.enableWaveEffect);
    assert(!parsed.skipPedsInVehicles);
    assert(parsed.ringRadius == 1.25);
    assert(parsed.rings.outerHealthRadius == 1.25);
    assert(parsed.maxDistance == 42.0);
    assert(parsed.maxHeightDiff == 8.0);
    assert(parsed.footOffset == 1.1);
    assert(parsed.groundLift == 0.08);
    assert(parsed.rings.showArmorRing);
    assert(!parsed.rings.hideArmorRingWhenEmpty);
    assert(parsed.rings.innerArmorRadiusScale == 0.7);
    assert(parsed.hudColorRefreshMs == 500);

    // Empty-armour visibility is deliberately controlled by the INI switch.
    PedMeterValues meters{ 80.0, 100.0, 0.0, 100.0 };
    const Rgba8 c{ 1, 2, 3, 255 };
    auto visible = BuildPedRingVisuals(
        parsed.rings, meters, c, c, c, c, c, c);
    assert(visible.outerHealth.visible);
    assert(visible.innerArmor.visible);

    meters.armor = 0.0;
    ModConfig hideEmpty = parsed;
    hideEmpty.rings.hideArmorRingWhenEmpty = true;
    visible = BuildPedRingVisuals(
        hideEmpty.rings, meters, c, c, c, c, c, c);
    assert(!visible.innerArmor.visible);

    // Values outside supported ranges are clamped; malformed values fall back.
    const ModConfig bounded = ParseConfig(
        "[BullyHealthRingV]\nRingRadius=99\nMaxDistance=-4\n"
        "HudColorRefreshMs=90000\nArmorRingRadiusScale=nan\n");
    assert(bounded.ringRadius == 5.0);
    assert(bounded.maxDistance == 1.0);
    assert(bounded.hudColorRefreshMs == 5000);
    assert(bounded.rings.innerArmorRadiusScale == 0.62);

    return 0;
}
