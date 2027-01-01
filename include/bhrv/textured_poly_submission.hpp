#pragma once

#include "bhrv/ring_geometry.hpp"

#include <vector>

namespace bhrv
{
    // One world-space triangle ready to be submitted through GTA V's
    // DRAW_TEXTURED_POLY_WITH_THREE_COLOURS native.
    struct TexturedTriangle
    {
        RingVertex a{};
        RingVertex b{};
        RingVertex c{};
    };

    // GTA's textured-polygon native consumes one triangle at a time, whereas
    // the ring generator intentionally emits a triangle fan. Expand the fan
    // without changing positions, UVs, per-vertex tint, or winding.
    inline std::vector<TexturedTriangle> ExpandTriangleFan(const RingMesh& mesh)
    {
        std::vector<TexturedTriangle> triangles;
        if (!mesh.triangleList.empty())
        {
            if (mesh.triangleList.size() % 3 != 0)
                return triangles;
            triangles.reserve(mesh.triangleList.size() / 3);
            for (std::size_t i = 0; i < mesh.triangleList.size(); i += 3)
                triangles.push_back({
                    mesh.triangleList[i],
                    mesh.triangleList[i + 1],
                    mesh.triangleList[i + 2]
                });
            return triangles;
        }

        if (mesh.triangleFan.size() < 3)
            return triangles;

        triangles.reserve(mesh.triangleFan.size() - 2);
        const RingVertex& center = mesh.triangleFan.front();

        for (std::size_t i = 1; i + 1 < mesh.triangleFan.size(); ++i)
            triangles.push_back({ center, mesh.triangleFan[i], mesh.triangleFan[i + 1] });
        return triangles;
    }

    struct PedRingTriangles
    {
        std::vector<TexturedTriangle> healthBackground;
        std::vector<TexturedTriangle> healthForeground;
        std::vector<TexturedTriangle> armorBackground;
        std::vector<TexturedTriangle> armorForeground;
    };

    inline PedRingTriangles BuildPedRingTriangles(
        const Vec3& center,
        double cameraAngle,
        const PedRingVisuals& visuals,
        bool enableWaveEffect = true,
        double elapsedSeconds = 0.0)
    {
        const PedRingMeshes meshes =
            BuildPedRingMeshes(center, cameraAngle, visuals,
                enableWaveEffect, elapsedSeconds);

        return {
            ExpandTriangleFan(meshes.healthBackground),
            ExpandTriangleFan(meshes.healthForeground),
            ExpandTriangleFan(meshes.armorBackground),
            ExpandTriangleFan(meshes.armorForeground)
        };
    }
}
