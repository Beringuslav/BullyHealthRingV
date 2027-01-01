#pragma once

namespace bhrv
{
    // Selection switches are independent. The runtime supplies the three
    // membership results after applying its ped validity and distance filters.
    struct PedSelectionSettings
    {
        bool showTargetedPed{ false };
        bool showNearbyPeds{ true };
        bool showAttackingPeds{ false };
    };

    struct PedSelectionState
    {
        bool isTargeted{ false };
        bool isNearby{ false };
        bool isAttackingPlayer{ false };
    };

    // A ped matching more than one enabled mode is still selected only once.
    // The renderer should therefore create at most one ring per ped handle.
    inline bool ShouldDisplayPed(
        const PedSelectionSettings& settings,
        const PedSelectionState& state) noexcept
    {
        return (settings.showTargetedPed && state.isTargeted) ||
               (settings.showNearbyPeds && state.isNearby) ||
               (settings.showAttackingPeds && state.isAttackingPlayer);
    }
}
