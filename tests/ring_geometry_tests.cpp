#include "bhrv/ring_geometry.hpp"

#include <cassert>
#include <cmath>
#include <limits>

using namespace bhrv;

int main()
{
    const Vec3 center{ 10.0, 20.0, 3.0 };
    const Rgba8 tint{ 25, 50, 75, 255 };

    const Vec3 feetMidpoint = Midpoint(
        Vec3{ 1.0, 2.0, 0.0 }, Vec3{ 3.0, 4.0, 0.2 });
    assert(std::abs(feetMidpoint.x - 2.0) < 1e-12);
    assert(std::abs(feetMidpoint.y - 3.0) < 1e-12);
    assert(std::abs(feetMidpoint.z - 0.1) < 1e-12);

    const auto full = BuildRingFan(center, 2.0, 0.0, 1.0, tint);
    assert(full.triangleFan.size() == RingSegments + 2);
    assert(full.triangleFan.front().position.x == center.x);
    assert(full.triangleFan.front().position.y == center.y);
    assert(full.triangleFan.front().position.z == center.z);
    assert(full.triangleFan.front().u == 0.5);
    assert(full.triangleFan.front().v == 0.5);
    assert(full.triangleFan.front().color.r == tint.r);

    for (std::size_t i = 1; i < full.triangleFan.size(); ++i)
    {
        const auto& p = full.triangleFan[i].position;
        assert(std::abs(std::hypot(p.x - center.x, p.y - center.y) - 2.0) < 1e-9);
        assert(std::abs(p.z - center.z) < 1e-9);
    }

    const auto half = BuildRingFan(center, 1.0, 0.0, 0.5, tint);
    assert(half.triangleFan.size() == 26);
    assert(BuildRingFan(center, 1.0, 0.0, 0.0, tint).triangleFan.empty());
    assert(BuildRingFan(center, 1.0, 0.0, 4.0, tint).triangleFan.size() == RingSegments + 2);
    assert(BuildRingFan(center, 0.0, 0.0, 1.0, tint).triangleFan.empty());
    assert(BuildRingFan(center, 1.0, 0.0,
        std::numeric_limits<double>::quiet_NaN(), tint).triangleFan.empty());

    PedRingVisuals visuals{};
    visuals.outerHealth.visible = true;
    visuals.outerHealth.radius = 0.7;
    visuals.outerHealth.backgroundSweep = 1.0;
    visuals.outerHealth.foregroundSweep = 0.75;
    visuals.outerHealth.color = tint;
    visuals.innerArmor.visible = true;
    visuals.innerArmor.radius = 0.4;
    visuals.innerArmor.backgroundSweep = 1.0;
    visuals.innerArmor.foregroundSweep = 0.5;
    visuals.innerArmor.color = Rgba8{ 1, 2, 3, 255 };

    const auto meshes = BuildPedRingMeshes(center, 0.25, visuals, false, 0.0);
    assert(!meshes.healthBackground.triangleFan.empty());
    assert(meshes.healthBackground.triangleFan.size() == RingSegments + 2);
    assert(meshes.healthForeground.triangleFan.size() == 38);
    assert(meshes.armorBackground.triangleFan.size() == RingSegments + 2);
    assert(meshes.armorForeground.triangleFan.size() == 26);
    assert(meshes.healthBackground.triangleFan.front().color.r == 255);
    assert(meshes.healthForeground.triangleFan.front().color.r == tint.r);
    assert(meshes.armorForeground.triangleFan.front().color.r == 1);

    // The ported GTa4StyleRadar wave is a radial 48-step triangle list.
    const auto staticHalf = BuildRingFan(center, 0.7, 0.25, 0.5, tint);
    const auto waveHalf = BuildWaveRingFan(center, 0.7, 0.25, 0.5, tint, 1.0, 0.0);
    assert(staticHalf.triangleFan.size() == RingSegments / 2 + 2);
    assert(waveHalf.triangleFan.empty());
    assert(waveHalf.triangleList.size() == RingSegments * 4 * 6);
    // The innermost vertices are the centre of the texture, not the top edge.
    assert(waveHalf.triangleList[0].u == 0.5);
    assert(waveHalf.triangleList[0].v == 0.5);
    assert(waveHalf.triangleList[1].u == 0.5);
    assert(waveHalf.triangleList[1].v == 0.5);

    const auto laterWave = BuildWaveRingFan(center, 0.7, 0.25, 0.5, tint, 2.0, 0.0);
    bool timeChangesWave = laterWave.triangleList.size() == waveHalf.triangleList.size();
    for (std::size_t i = 0; timeChangesWave && i < waveHalf.triangleList.size(); ++i)
        timeChangesWave =
            std::abs(laterWave.triangleList[i].position.x -
                     waveHalf.triangleList[i].position.x) < 1e-12 &&
            std::abs(laterWave.triangleList[i].position.y -
                     waveHalf.triangleList[i].position.y) < 1e-12;
    assert(!timeChangesWave);

    // Radial strips must sample the corresponding radius of the source
    // disc, not repeatedly sample its outer rim. The first strip spans
    // radius 0 to 1/48 of the full texture radius.
    const auto& firstWaveCenter = waveHalf.triangleList[0];
    const auto& firstWaveOuter = waveHalf.triangleList[2];
    assert(std::abs(firstWaveCenter.u - 0.5) < 1e-12);
    assert(std::abs(firstWaveCenter.v - 0.5) < 1e-12);
    assert(std::abs(std::hypot(firstWaveOuter.u - 0.5,
                               firstWaveOuter.v - 0.5) -
                    (0.5 / static_cast<double>(RingSegments))) < 1e-12);

    // Both visible ends of the filled sector must wave, while the middle
    // remains almost unchanged because each edge's influence is tapered.
    const double baseSweep = 0.5 * 2.0 * RingPi;
    double strongestStartEdgeDelta = 0.0;
    double strongestEndEdgeDelta = 0.0;
    double correspondingMidDelta = 0.0;
    for (std::size_t radialIndex = 1; radialIndex <= RingSegments; ++radialIndex)
    {
        const std::size_t row = (radialIndex - 1) * 4 * 6;
        const auto& startVertex = waveHalf.triangleList[row + 3 * 6 + 5];
        const auto& endVertex = waveHalf.triangleList[row + 3 * 6 + 4];
        const auto& midVertex = waveHalf.triangleList[row + 1 * 6 + 4];
        const double startBase = 0.25;
        const double endBase = 0.25 - baseSweep;
        const double midBase = 0.25 - baseSweep * 0.5;
        const double startAngle = std::atan2(
            startVertex.position.y - center.y,
            startVertex.position.x - center.x);
        const double endAngle = std::atan2(
            endVertex.position.y - center.y,
            endVertex.position.x - center.x);
        const double midAngle = std::atan2(
            midVertex.position.y - center.y,
            midVertex.position.x - center.x);
        const double startDelta = std::abs(std::remainder(
            startAngle - startBase, 2.0 * RingPi));
        const double endDelta = std::abs(std::remainder(
            endAngle - endBase, 2.0 * RingPi));
        const double midDelta = std::abs(std::remainder(
            midAngle - midBase, 2.0 * RingPi));
        strongestStartEdgeDelta = (std::max)(strongestStartEdgeDelta, startDelta);
        if (endDelta > strongestEndEdgeDelta)
        {
            strongestEndEdgeDelta = endDelta;
            correspondingMidDelta = midDelta;
        }
    }
    assert(strongestStartEdgeDelta > 1.0e-5);
    assert(strongestEndEdgeDelta > 1.0e-5);
    assert(correspondingMidDelta <
        (std::max)(strongestStartEdgeDelta, strongestEndEdgeDelta) * 0.14);

    // The travelling wave changes only geometry; both radial and angular
    // source-texture coordinates remain stable at every animation time.
    for (std::size_t i = 0; i < waveHalf.triangleList.size(); ++i)
    {
        assert(std::abs(laterWave.triangleList[i].u -
                        waveHalf.triangleList[i].u) < 1e-12);
        assert(std::abs(laterWave.triangleList[i].v -
                        waveHalf.triangleList[i].v) < 1e-12);
    }

    const auto fullWave = BuildWaveRingFan(center, 0.7, 0.25, 1.0, tint, 1.0, 0.0);
    assert(fullWave.triangleList.empty());
    assert(fullWave.triangleFan.size() == RingSegments + 2);
    assert(BuildWaveRingFan(center, 0.7, 0.25, 0.0, tint, 1.0).triangleList.empty());

    const auto staticMeshes = BuildPedRingMeshes(center, 0.25, visuals, false, 1.0);
    assert(staticMeshes.healthForeground.triangleList.empty());
    assert(!staticMeshes.healthForeground.triangleFan.empty());
    const auto animatedMeshes = BuildPedRingMeshes(center, 0.25, visuals, true, 1.0);
    assert(animatedMeshes.healthForeground.triangleFan.empty());
    assert(animatedMeshes.healthForeground.triangleList.size() == RingSegments * 4 * 6);
    assert(animatedMeshes.armorForeground.triangleList.size() == RingSegments * 4 * 6);

    // Health and armour use the same normalized wave profile. The smaller
    // radius must not damp or otherwise change the wave shape.
    const auto fullWaveHealth = BuildWaveRingFan(
        center, visuals.outerHealth.radius, 0.25, 0.5, tint, 1.0, 0.0);
    const auto fullWaveArmor = BuildWaveRingFan(
        center, visuals.innerArmor.radius, 0.25, 0.5, tint, 1.0, 0.0);
    for (std::size_t i = 0; i < fullWaveHealth.triangleList.size(); ++i)
    {
        const auto& healthVertex = fullWaveHealth.triangleList[i];
        const auto& armorVertex = fullWaveArmor.triangleList[i];
        const double healthRadius = std::hypot(
            healthVertex.position.x - center.x,
            healthVertex.position.y - center.y);
        const double armorRadius = std::hypot(
            armorVertex.position.x - center.x,
            armorVertex.position.y - center.y);
        const double healthAngle = std::atan2(
            healthVertex.position.y - center.y,
            healthVertex.position.x - center.x);
        const double armorAngle = std::atan2(
            armorVertex.position.y - center.y,
            armorVertex.position.x - center.x);
        assert(std::abs(healthRadius / visuals.outerHealth.radius -
                        armorRadius / visuals.innerArmor.radius) < 1e-12);
        assert(std::abs(healthAngle - armorAngle) < 1e-12);
    }

    visuals.innerArmor.visible = false;
    const auto healthOnly = BuildPedRingMeshes(center, 0.25, visuals, false, 0.0);
    assert(healthOnly.armorBackground.triangleFan.empty());
    assert(healthOnly.armorForeground.triangleFan.empty());

    return 0;
}
