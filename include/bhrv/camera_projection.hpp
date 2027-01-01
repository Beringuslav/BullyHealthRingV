#pragma once

#include "bhrv/ring_geometry.hpp"

#include <algorithm>
#include <cmath>

namespace bhrv
{
    struct CameraBasis
    {
        Vec3 right{};
        Vec3 up{};
        Vec3 forward{};
    };

    struct CameraProjection
    {
        Vec3 position{};
        CameraBasis basis{};
        double verticalFovRadians{};
        double aspectRatio{};
        double nearClip{ 0.1 };
        double farClip{ 4000.0 };
        bool reversedDepth{ false };
    };

    struct ProjectedPoint
    {
        double x{};
        double y{};
        double depth{};
        double viewDepth{};
    };

    inline constexpr double DegreesToRadians(double degrees) noexcept
    {
        return degrees * (RingPi / 180.0);
    }

    inline Vec3 Cross(const Vec3& a, const Vec3& b) noexcept
    {
        return {
            a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x
        };
    }

    inline double Dot(const Vec3& a, const Vec3& b) noexcept
    {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    inline Vec3 NormalizeVector(const Vec3& value) noexcept
    {
        const double length = std::sqrt(Dot(value, value));
        if (!std::isfinite(length) || length <= 1.0e-12)
            return {};
        return { value.x / length, value.y / length, value.z / length };
    }

    // GTA V camera Euler rotation: X=pitch, Y=roll, Z=heading.
    // Heading zero looks along +Y; positive pitch looks upward.
    inline CameraBasis BuildGtaCameraBasis(const Vec3& rotationDegrees) noexcept
    {
        const double pitch = DegreesToRadians(rotationDegrees.x);
        const double roll = DegreesToRadians(rotationDegrees.y);
        const double heading = DegreesToRadians(rotationDegrees.z);

        const double cp = std::cos(pitch);
        const double sp = std::sin(pitch);
        const double ch = std::cos(heading);
        const double sh = std::sin(heading);

        const Vec3 forward = NormalizeVector({ -sh * cp, ch * cp, sp });
        const Vec3 unrolledRight = NormalizeVector({ ch, sh, 0.0 });
        const Vec3 unrolledUp = NormalizeVector(Cross(unrolledRight, forward));

        const double cr = std::cos(roll);
        const double sr = std::sin(roll);
        return {
            NormalizeVector({
                unrolledRight.x * cr + unrolledUp.x * sr,
                unrolledRight.y * cr + unrolledUp.y * sr,
                unrolledRight.z * cr + unrolledUp.z * sr
            }),
            NormalizeVector({
                unrolledUp.x * cr - unrolledRight.x * sr,
                unrolledUp.y * cr - unrolledRight.y * sr,
                unrolledUp.z * cr - unrolledRight.z * sr
            }),
            forward
        };
    }

    // Produces D3D-style normalized device coordinates and depth [0,1].
    // The returned x/y may be outside [-1,1]; the GPU clips triangles.
    inline bool ProjectWorldPoint(
        const CameraProjection& camera,
        const Vec3& world,
        ProjectedPoint& result) noexcept
    {
        if (!std::isfinite(camera.verticalFovRadians) ||
            !std::isfinite(camera.aspectRatio) ||
            !std::isfinite(camera.nearClip) ||
            !std::isfinite(camera.farClip) ||
            camera.verticalFovRadians <= 0.0 ||
            camera.verticalFovRadians >= RingPi ||
            camera.aspectRatio <= 0.0 ||
            camera.nearClip <= 0.0 ||
            camera.farClip <= camera.nearClip)
            return false;

        const Vec3 delta{
            world.x - camera.position.x,
            world.y - camera.position.y,
            world.z - camera.position.z
        };

        const double viewX = Dot(delta, camera.basis.right);
        const double viewY = Dot(delta, camera.basis.up);
        const double viewZ = Dot(delta, camera.basis.forward);
        if (!std::isfinite(viewZ) ||
            viewZ < camera.nearClip || viewZ > camera.farClip)
            return false;

        const double tanHalfFov = std::tan(camera.verticalFovRadians * 0.5);
        if (!std::isfinite(tanHalfFov) || tanHalfFov <= 0.0)
            return false;

        const double x = viewX / (viewZ * tanHalfFov * camera.aspectRatio);
        const double y = viewY / (viewZ * tanHalfFov);
        const double standardDepth =
            camera.farClip / (camera.farClip - camera.nearClip) -
            (camera.farClip * camera.nearClip) /
                ((camera.farClip - camera.nearClip) * viewZ);

        const double depth = camera.reversedDepth
            ? 1.0 - standardDepth : standardDepth;
        if (!std::isfinite(x) || !std::isfinite(y) ||
            !std::isfinite(depth))
            return false;

        result = { x, y, std::clamp(depth, 0.0, 1.0), viewZ };
        return true;
    }
}
