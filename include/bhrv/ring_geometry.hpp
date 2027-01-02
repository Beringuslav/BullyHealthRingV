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
        // Static meshes use a center-based triangle fan. Animated wave meshes
        // use an explicit triangle list because the fill edge varies by radius.
        std::vector<RingVertex> triangleFan;
        std::vector<RingVertex> triangleList;
    };

    inline RingVertex MakeRingVertexWithTextureAngle(
        const Vec3& center, double radius, double positionAngle,
        double textureAngle, double cameraAngle, const Rgba8& tint,
        double textureRadiusFraction = 1.0)
    {
        // Geometry may move to form the animated fill edge, but texture UVs
        // stay attached to the undeformed circular disc. The radial UV must
        // also follow the mesh radius: without this scale every radial strip
        // samples the outer rim of hpfg and produces broken-looking fills.
        const double textureT = (RingPi * 0.5) + textureAngle - cameraAngle;
        const double textureRadius = radius <= 1.0e-12 ? 0.0
            : std::clamp(textureRadiusFraction, 0.0, 1.0);
        const double u = 0.5 + 0.5 * textureRadius * std::cos(textureT);
        const double v = 0.5 - 0.5 * textureRadius * std::sin(textureT);
        return {
            { center.x + radius * std::cos(positionAngle),
              center.y + radius * std::sin(positionAngle), center.z },
            u, v, tint
        };
    }

    inline RingVertex MakeRingVertex(
        const Vec3& center, double radius, double angle,
        double cameraAngle, const Rgba8& tint)
    {
        return MakeRingVertexWithTextureAngle(
            center, radius, angle, angle, cameraAngle, tint);
    }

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

    // Adapt the GTa4StyleRadar two-sine travelling wave to a full circular
    // meter: the angular end of the fill moves across the radius. The source
    // frequencies, speeds, secondary amplitude, 48-step profile and amplitude
    // limits are retained; only the source's planar edge coordinate is mapped
    // to the ring's radial coordinate. Full/empty meters remain static.
    inline RingMesh BuildWaveRingFan(
        const Vec3& center,
        double radius,
        double cameraAngle,
        double fraction,
        const Rgba8& tint,
        double elapsedSeconds,
        double phaseOffset = 0.0,
        double waveAmplitudeScale = 1.0)
    {
        RingMesh mesh{};
        if (!std::isfinite(radius) || radius <= 0.0 ||
            !std::isfinite(cameraAngle) || !std::isfinite(fraction) ||
            !std::isfinite(elapsedSeconds) || !std::isfinite(phaseOffset) ||
            !std::isfinite(waveAmplitudeScale) || fraction <= 0.0)
            return mesh;

        fraction = std::clamp(fraction, 0.0, 1.0);
        if (fraction >= 1.0)
            return BuildRingFan(center, radius, cameraAngle, 1.0, tint);

        constexpr double twoPi = 2.0 * RingPi;
        constexpr double primaryFrequency = 2.2;
        constexpr double secondaryFrequency = 3.7;
        constexpr double primarySpeed = 2.4;
        constexpr double secondarySpeed = 1.65;
        constexpr double secondaryAmplitude = 0.28;

        // Use the same normalized wave amplitude for health and armour.
        // Since the amplitude scales with radius, both rings share an
        // identical wave profile at their respective sizes.
        const double amplitude = std::min(
            radius * 2.0 * 0.012,
            radius * 2.0 * fraction * 0.18) *
            std::clamp(waveAmplitudeScale, 0.0, 1.0);
        const double baseSweep = fraction * twoPi;

        const auto endAngleAt = [&](double radialFraction) noexcept
        {
            const double primaryPhase =
                radialFraction * twoPi * primaryFrequency -
                elapsedSeconds * primarySpeed + phaseOffset;
            const double secondaryPhase =
                radialFraction * twoPi * secondaryFrequency +
                elapsedSeconds * secondarySpeed + phaseOffset * 0.7;
            const double wave =
                std::sin(primaryPhase) +
                std::sin(secondaryPhase) * secondaryAmplitude;
            return cameraAngle - baseSweep + (wave * amplitude / radius);
        };

        mesh.triangleList.reserve(RingSegments * 6);
        for (std::size_t index = 0; index < RingSegments; ++index)
        {
            const double r0 = radius * static_cast<double>(index) /
                static_cast<double>(RingSegments);
            const double r1 = radius * static_cast<double>(index + 1) /
                static_cast<double>(RingSegments);
            const double end0 = endAngleAt(static_cast<double>(index) /
                static_cast<double>(RingSegments));
            const double end1 = endAngleAt(static_cast<double>(index + 1) /
                static_cast<double>(RingSegments));

            const double radialFraction0 =
                static_cast<double>(index) / static_cast<double>(RingSegments);
            const double radialFraction1 =
                static_cast<double>(index + 1) / static_cast<double>(RingSegments);
            const RingVertex innerStart =
                MakeRingVertexWithTextureAngle(
                    center, r0, cameraAngle, cameraAngle, cameraAngle, tint,
                    radialFraction0);
            const double baseEndAngle =
                cameraAngle - baseSweep;
            const RingVertex innerEnd =
                MakeRingVertexWithTextureAngle(
                    center, r0, end0, baseEndAngle, cameraAngle, tint,
                    radialFraction0);
            const RingVertex outerEnd =
                MakeRingVertexWithTextureAngle(
                    center, r1, end1, baseEndAngle, cameraAngle, tint,
                    radialFraction1);
            const RingVertex outerStart =
                MakeRingVertexWithTextureAngle(
                    center, r1, cameraAngle, cameraAngle, cameraAngle, tint,
                    radialFraction1);

            mesh.triangleList.push_back(innerStart);
            mesh.triangleList.push_back(innerEnd);
            mesh.triangleList.push_back(outerEnd);
            mesh.triangleList.push_back(innerStart);
            mesh.triangleList.push_back(outerEnd);
            mesh.triangleList.push_back(outerStart);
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
        const PedRingVisuals& visuals,
        bool enableWaveEffect = true,
        double elapsedSeconds = 0.0)
    {
        PedRingMeshes result{};
        result.healthBackground = BuildRingFan(
            center, visuals.outerHealth.radius, cameraAngle,
            visuals.outerHealth.backgroundSweep, OpaqueWhiteTint);
        result.healthForeground = enableWaveEffect
            ? BuildWaveRingFan(center, visuals.outerHealth.radius, cameraAngle,
                visuals.outerHealth.foregroundSweep, visuals.outerHealth.color,
                elapsedSeconds, 0.0)
            : BuildRingFan(center, visuals.outerHealth.radius, cameraAngle,
                visuals.outerHealth.foregroundSweep, visuals.outerHealth.color);

        if (visuals.innerArmor.visible)
        {
            result.armorBackground = BuildRingFan(
                center, visuals.innerArmor.radius, cameraAngle,
                visuals.innerArmor.backgroundSweep, OpaqueWhiteTint);
            result.armorForeground = enableWaveEffect
                ? BuildWaveRingFan(center, visuals.innerArmor.radius, cameraAngle,
                    visuals.innerArmor.foregroundSweep, visuals.innerArmor.color,
                    elapsedSeconds, 0.0, 1.0)
                : BuildRingFan(center, visuals.innerArmor.radius, cameraAngle,
                    visuals.innerArmor.foregroundSweep, visuals.innerArmor.color);
        }
        return result;
    }
}
