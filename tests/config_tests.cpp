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
    assert(defaults.rings.innerArmorRadiusScale == 0.74);
    assert(defaults.ringRadius == 0.7);
    assert(defaults.enableWaveEffect);
    assert(defaults.rings.outerHealthRadius == 0.7);

    const char* ini = R"ini(
[OtherSection]
ShowNearbyPeds=0
[BullyHealthRingV]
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
ShowArmorRing=0
ArmorRingRadiusScale=0.7
; Legacy keys are ignored and cannot override mandatory empty-armour hiding.
HideArmorRingWhenEmpty=0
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
    assert(parsed.rings.innerArmorRadiusScale == 0.74);
    // Legacy ShowArmorRing=0 is ignored; armour visibility is not configurable.
    PedMeterValues legacyIniMeters{ 80.0, 100.0, 30.0, 100.0 };
    assert(BuildPedRingVisuals(parsed.rings, legacyIniMeters).innerArmor.visible);

    PedMeterValues meters{ 80.0, 100.0, 0.0, 100.0 };
    auto visuals = BuildPedRingVisuals(parsed.rings, meters);
    assert(visuals.outerHealth.visible);
    assert(!visuals.innerArmor.visible);

    meters.armor = 30.0;
    visuals = BuildPedRingVisuals(parsed.rings, meters);
    assert(visuals.innerArmor.visible);

    const ModConfig bounded = ParseConfig(
        "[BullyHealthRingV]\nRingRadius=99\nMaxDistance=-4\n"
        "ArmorRingRadiusScale=nan\n");
    assert(bounded.ringRadius == 5.0);
    assert(bounded.maxDistance == 1.0);
    assert(bounded.rings.innerArmorRadiusScale == 0.74);

    const ModConfig upgradedLegacyRadius = ParseConfig(
        "[BullyHealthRingV]\nArmorRingRadiusScale=0.62\n");
    assert(upgradedLegacyRadius.rings.innerArmorRadiusScale == 0.74);
    const ModConfig upgradedCurrentRadius = ParseConfig(
        "[BullyHealthRingV]\nArmorRingRadiusScale=0.70\n");
    assert(upgradedCurrentRadius.rings.innerArmorRadiusScale == 0.74);
    const ModConfig upgradedPreviousRadius = ParseConfig(
        "[BullyHealthRingV]\nArmorRingRadiusScale=0.82\n");
    assert(upgradedPreviousRadius.rings.innerArmorRadiusScale == 0.74);
    return 0;
}
