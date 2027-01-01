#include "bhrv/ped_selection.hpp"

#include <cassert>

int main()
{
    using bhrv::PedSelectionSettings;
    using bhrv::PedSelectionState;
    using bhrv::ShouldDisplayPed;

    // Backward-compatible default: nearby peds only.
    const PedSelectionSettings defaults{};
    assert(defaults.showNearbyPeds);
    assert(!ShouldDisplayPed(defaults, { true, false, false }));
    assert(ShouldDisplayPed(defaults, { false, true, false }));
    assert(!ShouldDisplayPed(defaults, { false, false, true }));

    // Each selection mode can be enabled independently.
    assert(ShouldDisplayPed({ true, false, false }, { true, false, false }));
    assert(!ShouldDisplayPed({ true, false, false }, { false, true, false }));
    assert(ShouldDisplayPed({ false, false, true }, { false, false, true }));

    // Combined modes include the union of their matches.
    const PedSelectionSettings allModes{ true, true, true };
    assert(ShouldDisplayPed(allModes, { true, false, false }));
    assert(ShouldDisplayPed(allModes, { false, true, false }));
    assert(ShouldDisplayPed(allModes, { false, false, true }));

    // A ped matching multiple modes remains one selected ped (boolean result).
    assert(ShouldDisplayPed(allModes, { true, true, true }));
    assert(!ShouldDisplayPed({ false, false, false }, { true, true, true }));
    return 0;
}
