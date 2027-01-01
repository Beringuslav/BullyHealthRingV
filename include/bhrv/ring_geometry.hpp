#pragma once

#include "bhrv/health_meter_color.hpp"
#include "bhrv/ped_ring_visuals.hpp"
#include "bhrv/texture_compositing.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace bhrv
{
    inline constexpr std::size_t RingSegments = 48;
    inline constexpr double RingPi = 3.14159265358979323846;

    struct Vec3
    {
        double x{};
        double y{};
        double z{};
    };

    struct RingVertex
    {
        Vec3 position{};
        double u{};
        double v{};
        Rgba8 color{};
    };

    struct RingMesh
    {
        std::vector<RingVertex> triangleFan;
    };

    // Camera-oriented world-space fan, matching the original 48-segment
    // ring. UVs continue to sample the circular texture as the arc changes.
    inline RingMesh BuildRingFan(
        const Vec3& center,
        double radius,
        double cameraAngle,
        double fraction,
        const Rgba8& tint)
    {
        RingMesh mesh{};
        if (!std::isfinite(radius) || radius <= 0.0 ||
            !std::isfinite(cameraAngle) ||
            !std::isfinite(fraction) || fraction <= 0.0)
            return mesh;

        fraction = std::clamp(fraction, 0.0, 1.0);
        const std::size_t segments = fraction >= 0.999
            ? RingSegments
            : std::max<std::size_t>(
                1, static_cast<std::size_t>(std::ceil(RingSegments * fraction)));

        mesh.triangleFan.reserve(segments + 2);
        mesh.triangleFan.push_back({ center, 0.5, 0.5, tint });

        for (std::size_t k = 0; k <= segments; ++k)
        {
            const double progress = static_cast<double>(k) /
                                    static_cast<double>(segments);
            const double t = (RingPi * 0.5) -
                fraction * 2.0 * RingPi * progress;
            const double angle = cameraAngle + (t - RingPi * 0.5);

            mesh.triangleFan.push_back({
                { center.x + radius * std::cos(angle),
                  center.y + radius * std::sin(angle), center.z },
                0.5 + 0.5 * std::cos(t),
                0.5 - 0.5 * std::sin(t),
                tint
            });
        }
        return mesh;
    }

    struct PedRingMeshes
    {
        RingMesh healthBackground;
        RingMesh healthForeground;
        RingMesh armorBackground;
        RingMesh armorForeground;
    };

    // The member order is the intended draw order: full hpbg base followed
    // by hpfg value arc, first for outer health and then inner armour.
    inline PedRingMeshes BuildPedRingMeshes(
        const Vec3& center,
        double cameraAngle,
        const PedRingVisuals& visuals)
    {
        PedRingMeshes result{};
        result.healthBackground = BuildRingFan(
            center, visuals.outerHealth.radius, cameraAngle,
            visuals.outerHealth.backgroundSweep, OpaqueWhiteTint);
        result.healthForeground = BuildRingFan(
            center, visuals.outerHealth.radius, cameraAngle,
            visuals.outerHealth.foregroundSweep, visuals.outerHealth.colors.fill);

        if (visuals.innerArmor.visible)
        {
            result.armorBackground = BuildRingFan(
                center, visuals.innerArmor.radius, cameraAngle,
                visuals.innerArmor.backgroundSweep, OpaqueWhiteTint);
            result.armorForeground = BuildRingFan(
                center, visuals.innerArmor.radius, cameraAngle,
                visuals.innerArmor.foregroundSweep, visuals.innerArmor.colors.fill);
        }
        return result;
    }
}
