#include "bhrv/textured_poly_submission.hpp"

#include <cassert>

using namespace bhrv;

int main()
{
    const Vec3 center{ 2.0, 3.0, 4.0 };
    const Rgba8 tint{ 90, 120, 180, 255 };
    const RingMesh full = BuildRingFan(center, 1.5, 0.3, 1.0, tint);

    const auto triangles = ExpandTriangleFan(full);
    assert(triangles.size() == RingSegments);
    assert(triangles.front().a.position.x == center.x);
    assert(triangles.front().a.position.y == center.y);
    assert(triangles.front().a.position.z == center.z);
    assert(triangles.front().b.u == full.triangleFan[1].u);
    assert(triangles.front().b.v == full.triangleFan[1].v);
    assert(triangles.front().c.u == full.triangleFan[2].u);
    assert(triangles.front().c.v == full.triangleFan[2].v);
    assert(triangles.front().a.color.r == tint.r);
    assert(triangles.front().b.color.g == tint.g);
    assert(triangles.front().c.color.b == tint.b);

    // Consecutive triangles share the fan centre and preserve perimeter order.
    assert(triangles[1].a.position.x == center.x);
    assert(triangles[1].b.position.x == full.triangleFan[2].position.x);
    assert(triangles[1].c.position.x == full.triangleFan[3].position.x);

    const RingMesh half = BuildRingFan(center, 1.0, 0.0, 0.5, tint);
    assert(ExpandTriangleFan(half).size() == 24);
    assert(ExpandTriangleFan(RingMesh{}).empty());

    PedRingVisuals visuals{};
    visuals.outerHealth.visible = true;
    visuals.outerHealth.radius = 0.7;
    visuals.outerHealth.backgroundSweep = 1.0;
    visuals.outerHealth.foregroundSweep = 0.75;
    visuals.outerHealth.colors.fill = tint;
    visuals.innerArmor.visible = true;
    visuals.innerArmor.radius = 0.4;
    visuals.innerArmor.backgroundSweep = 1.0;
    visuals.innerArmor.foregroundSweep = 0.5;
    visuals.innerArmor.colors.fill = Rgba8{ 1, 2, 3, 255 };

    const auto both = BuildPedRingTriangles(center, 0.0, visuals, false, 0.0);
    assert(both.healthBackground.size() == RingSegments);
    assert(both.healthForeground.size() == 36);
    assert(both.armorBackground.size() == RingSegments);
    assert(both.armorForeground.size() == 24);

    visuals.innerArmor.visible = false;
    const auto healthOnly = BuildPedRingTriangles(center, 0.0, visuals, false, 0.0);
    assert(healthOnly.healthBackground.size() == RingSegments);
    assert(healthOnly.armorBackground.empty());
    assert(healthOnly.armorForeground.empty());

    visuals.innerArmor.visible = true;
    const auto waved = BuildPedRingTriangles(center, 0.0, visuals, true, 1.0);
    assert(waved.healthForeground.size() == RingSegments * 2);
    assert(waved.armorForeground.size() == RingSegments * 2);
    assert(waved.healthBackground.size() == RingSegments);
    assert(waved.armorBackground.size() == RingSegments);

    return 0;
}
