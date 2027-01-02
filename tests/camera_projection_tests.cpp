#include "bhrv/camera_projection.hpp"

#include <cassert>
#include <cmath>

using namespace bhrv;

static bool Near(double a, double b, double epsilon = 1.0e-6)
{
    return std::abs(a - b) <= epsilon;
}

int main()
{
    const CameraBasis basis = BuildGtaCameraBasis({ 0.0, 0.0, 0.0 });
    assert(Near(basis.forward.x, 0.0));
    assert(Near(basis.forward.y, 1.0));
    assert(Near(basis.forward.z, 0.0));
    assert(Near(basis.right.x, 1.0));
    assert(Near(basis.right.y, 0.0));
    assert(Near(basis.up.z, 1.0));

    CameraProjection camera{};
    camera.position = { 0.0, 0.0, 0.0 };
    camera.basis = basis;
    camera.verticalFovRadians = DegreesToRadians(90.0);
    camera.aspectRatio = 2.0;
    camera.nearClip = 0.1;
    camera.farClip = 1000.0;

    ProjectedPoint point{};
    assert(ProjectWorldPoint(camera, { 0.0, 10.0, 0.0 }, point));
    assert(Near(point.x, 0.0));
    assert(Near(point.y, 0.0));
    assert(Near(point.viewDepth, 10.0));
    assert(Near(point.depth, 0.9900990099));

    assert(ProjectWorldPoint(camera, { 10.0, 10.0, 0.0 }, point));
    assert(Near(point.x, 0.5));
    assert(Near(point.y, 0.0));

    assert(ProjectWorldPoint(camera, { 0.0, 10.0, 10.0 }, point));
    assert(Near(point.x, 0.0));
    assert(Near(point.y, 1.0));

    camera.reversedDepth = true;
    assert(ProjectWorldPoint(camera, { 0.0, 10.0, 0.0 }, point));
    assert(Near(point.depth, 1.0 - 0.9900990099));

    assert(!ProjectWorldPoint(camera, { 0.0, -1.0, 0.0 }, point));
    assert(!ProjectWorldPoint(camera, { 0.0, 0.05, 0.0 }, point));
    assert(!ProjectWorldPoint(camera, { 0.0, 1001.0, 0.0 }, point));

    camera.aspectRatio = 0.0;
    assert(!ProjectWorldPoint(camera, { 0.0, 10.0, 0.0 }, point));

    // Projection is resolution-independent: the same camera-space point
    // maps correctly across common 4:3, 16:9 and ultrawide display ratios.
    const double testAspects[] = { 4.0 / 3.0, 16.0 / 9.0, 21.0 / 9.0 };
    for (const double aspect : testAspects)
    {
        camera.reversedDepth = false;
        camera.aspectRatio = aspect;
        assert(ProjectWorldPoint(camera, { 0.0, 10.0, 0.0 }, point));
        assert(Near(point.x, 0.0));
        assert(ProjectWorldPoint(camera, { 10.0, 10.0, 0.0 }, point));
        assert(Near(point.x, 1.0 / aspect));
        assert(ProjectWorldPoint(camera, { 0.0, 10.0, 10.0 }, point));
        assert(Near(point.y, 1.0));
    }

    const CameraBasis turned = BuildGtaCameraBasis({ 0.0, 0.0, 90.0 });
    assert(Near(turned.forward.x, -1.0));
    assert(Near(turned.forward.y, 0.0));
    assert(Near(turned.right.x, 0.0));
    assert(Near(turned.right.y, 1.0));
    return 0;
}
