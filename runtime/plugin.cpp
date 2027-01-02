#include <Windows.h>

#include "bhrv/camera_projection.hpp"
#include "bhrv/config.hpp"
#include "bhrv/d3d11_ring_renderer.hpp"
#include "bhrv/textured_poly_submission.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    using ScriptEntry = void(*)();
    using ScriptRegisterFn = void(__cdecl*)(HMODULE, ScriptEntry);
    using ScriptUnregisterFn = void(__cdecl*)(HMODULE);
    using ScriptWaitFn = void(__cdecl*)(DWORD);
    using NativeInitFn = void(__cdecl*)(UINT64);
    using NativePush64Fn = void(__cdecl*)(UINT64);
    using NativeCallFn = UINT64* (__cdecl*)();
    using PresentCallback = void(*)(void*);
    using PresentCallbackRegisterFn = void(__cdecl*)(PresentCallback);
    using PresentCallbackUnregisterFn = void(__cdecl*)(PresentCallback);
    using WorldGetAllPedsFn = int(__cdecl*)(int*, int);

    struct ScriptHookApi
    {
        ScriptRegisterFn scriptRegister{};
        ScriptUnregisterFn scriptUnregister{};
        ScriptWaitFn scriptWait{};
        NativeInitFn nativeInit{};
        NativePush64Fn nativePush64{};
        NativeCallFn nativeCall{};
        PresentCallbackRegisterFn presentCallbackRegister{};
        PresentCallbackUnregisterFn presentCallbackUnregister{};
        WorldGetAllPedsFn worldGetAllPeds{};
        bool ready{ false };
    } g_api;

    struct NativeVector3
    {
        float x{};
        float y{};
        float z{};
    };

    bhrv::D3D11RingRenderer g_renderer;
    HMODULE g_module{};
    std::filesystem::path g_gameRoot;
    std::filesystem::path g_iniPath;
    std::filesystem::path g_logPath;
    bhrv::ModConfig g_config{};
    ULONGLONG g_lastConfigReload{};
    ULONGLONG g_lastStatsLog{};
    std::uint32_t g_frameCount{};
    std::uint32_t g_emptyPedFrames{};
    std::uint32_t g_emptySelectionFrames{};
    std::string g_lastConfigContents;
    bool g_loggedMissingPlayerPed{};

    constexpr UINT64 HASH_PLAYER_ID = 0x4F8644AF03D0E0D6ULL;
    constexpr UINT64 HASH_GET_PLAYER_PED = 0x43A66C31C68491C0ULL;
    constexpr UINT64 HASH_GET_ENTITY_COORDS = 0x3FEF770D40960D5AULL;
    constexpr UINT64 HASH_GET_PED_BONE_COORDS = 0x17C07FC640E86B4EULL;
    constexpr int BONE_SKEL_L_FOOT = 0x3779;
    constexpr int BONE_SKEL_R_FOOT = 0xCC4D;
    constexpr UINT64 HASH_GET_ENTITY_HEALTH = 0xEEF059FAD016D209ULL;
    constexpr UINT64 HASH_GET_ENTITY_MAX_HEALTH = 0x15D757606D170C3CULL;
    constexpr UINT64 HASH_GET_PED_ARMOUR = 0x9483AF821605B1D8ULL;
    constexpr UINT64 HASH_IS_PED_IN_ANY_VEHICLE = 0x997ABD671D25CA0BULL;
    constexpr UINT64 HASH_IS_ENTITY_VISIBLE = 0x47D6F43D77935C75ULL;
    constexpr UINT64 HASH_IS_PED_A_PLAYER = 0x12534C348C6CB68BULL;
    constexpr UINT64 HASH_IS_PED_HUMAN = 0xB980061DA992779DULL;
    constexpr UINT64 HASH_IS_PED_IN_COMBAT = 0x4859F1FC66A6278EULL;
    constexpr UINT64 HASH_GET_ENTITY_PLAYER_IS_FREE_AIMING_AT = 0x2975C866E6713290ULL;
    constexpr UINT64 HASH_GET_PED_NEARBY_PEDS = 0x23F8F5FC7E8C4A6BULL;
    constexpr UINT64 HASH_GET_FINAL_RENDERED_CAM_COORD = 0xA200EB1EE790F448ULL;
    constexpr UINT64 HASH_GET_FINAL_RENDERED_CAM_ROT = 0x5B4E4C817FCC2DFBULL;
    constexpr UINT64 HASH_GET_FINAL_RENDERED_CAM_FOV = 0x80EC114669DAEFF4ULL;
    constexpr UINT64 HASH_GET_FINAL_RENDERED_CAM_NEAR_CLIP = 0xD0082607100D7193ULL;
    constexpr UINT64 HASH_GET_FINAL_RENDERED_CAM_FAR_CLIP = 0xDFC8CBC606FDB0FCULL;
    constexpr UINT64 HASH_GET_ASPECT_RATIO = 0xF1307EF624A80D87ULL;
    constexpr UINT64 HASH_GET_GAME_TIMER = 0x9CD27B0045628463ULL;
    constexpr UINT64 HASH_GET_GROUND_Z_FOR_3D_COORD = 0xC906A7DAB05C8D2BULL;
    constexpr UINT64 HASH_IS_PAUSE_MENU_ACTIVE = 0xB0034A223497FFCBULL;

    template <typename T>
    UINT64 PackNativeArgument(T value) noexcept
    {
        if constexpr (std::is_pointer_v<T>)
        {
            return static_cast<UINT64>(reinterpret_cast<std::uintptr_t>(value));
        }
        else if constexpr (std::is_same_v<T, bool>)
        {
            return value ? 1ULL : 0ULL;
        }
        else if constexpr (std::is_floating_point_v<T>)
        {
            static_assert(sizeof(T) == sizeof(std::uint32_t));
            std::uint32_t bits{};
            std::memcpy(&bits, &value, sizeof(bits));
            return bits;
        }
        else
        {
            return static_cast<UINT64>(value);
        }
    }

    template <typename T>
    T UnpackNativeResult(const UINT64* result) noexcept
    {
        if constexpr (std::is_same_v<T, NativeVector3>)
        {
            NativeVector3 value{};
            if (result)
            {
                // ScriptHookV stores each Vector3 component in its own
                // 64-bit native-result slot. The low 32 bits of slots 0, 1
                // and 2 contain X, Y and Z respectively; copying 12 adjacent
                // bytes would read slot padding as Y and corrupt every
                // camera/entity position used by world-to-screen projection.
                const std::uint32_t xBits = static_cast<std::uint32_t>(result[0]);
                const std::uint32_t yBits = static_cast<std::uint32_t>(result[1]);
                const std::uint32_t zBits = static_cast<std::uint32_t>(result[2]);
                std::memcpy(&value.x, &xBits, sizeof(value.x));
                std::memcpy(&value.y, &yBits, sizeof(value.y));
                std::memcpy(&value.z, &zBits, sizeof(value.z));
            }
            return value;
        }
        else if constexpr (std::is_same_v<T, float>)
        {
            float value{};
            if (result)
            {
                const std::uint32_t bits = static_cast<std::uint32_t>(result[0]);
                std::memcpy(&value, &bits, sizeof(value));
            }
            return value;
        }
        else if constexpr (std::is_same_v<T, bool>)
        {
            return result && result[0] != 0;
        }
        else
        {
            return result ? static_cast<T>(result[0]) : T{};
        }
    }

    template <typename T, typename... Args>
    T CallNative(UINT64 hash, Args... args)
    {
        g_api.nativeInit(hash);
        (g_api.nativePush64(PackNativeArgument(args)), ...);
        return UnpackNativeResult<T>(g_api.nativeCall());
    }

    bhrv::Vec3 ToVec3(const NativeVector3& value) noexcept
    {
        return { value.x, value.y, value.z };
    }

    void Log(const std::string& message)
    {
        if (g_logPath.empty())
        {
            OutputDebugStringA((message + "\n").c_str());
            return;
        }

        std::ofstream file(g_logPath, std::ios::app);
        if (file)
            file << message << '\n';
    }

    constexpr const char* DefaultIni = R"ini([BullyHealthRingV]
; NPC selection modes. These options are independent and can be combined.
ShowTargetedPed=0
ShowNearbyPeds=1
ShowAttackingPeds=0

TintByHealth=1
EnableWaveEffect=1
SkipPedsInVehicles=1
RingRadius=0.7
MaxDistance=25.0
MaxHeightDiff=6.0
FootOffset=0.95
GroundLift=0.04

ShowArmorRing=1
; The inner armour ring is always hidden when armour reaches zero.
; This behaviour is mandatory and cannot be disabled.
ArmorRingRadiusScale=0.70
)ini";

    void InitialisePaths()
    {
        wchar_t executable[MAX_PATH]{};
        const DWORD length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
        if (length == 0 || length >= MAX_PATH)
            return;

        g_gameRoot = std::filesystem::path(executable).parent_path();
        g_iniPath = g_gameRoot / L"BullyHealthRingV.ini";
        g_logPath = g_gameRoot / L"BullyHealthRingV.log";

        const auto background = g_gameRoot / L"radardisc" / L"hpbg.png";
        const auto foreground = g_gameRoot / L"radardisc" / L"hpfg.png";
        g_renderer.SetLogPath(g_logPath.wstring());
        g_renderer.SetTexturePaths(background.wstring(), foreground.wstring());

        Log("=== BullyHealthRingV diagnostic session started ===");
        Log("Background texture exists: " +
            std::string(std::filesystem::exists(background) ? "yes" : "no"));
        Log("Foreground texture exists: " +
            std::string(std::filesystem::exists(foreground) ? "yes" : "no"));

        if (!std::filesystem::exists(g_iniPath))
        {
            std::ofstream file(g_iniPath);
            if (file)
                file << DefaultIni;
        }

        if (!std::filesystem::exists(background))
            Log("Missing texture: " + background.string());
        if (!std::filesystem::exists(foreground))
            Log("Missing texture: " + foreground.string());
    }

    void ReloadConfig()
    {
        std::ifstream file(g_iniPath, std::ios::binary);
        if (!file)
        {
            Log("Unable to read BullyHealthRingV.ini; keeping defaults.");
            g_config = bhrv::ModConfig{};
            return;
        }

        const std::string contents(
            std::istreambuf_iterator<char>(file),
            std::istreambuf_iterator<char>{});
        g_config = bhrv::ParseConfig(contents);
        if (contents != g_lastConfigContents)
        {
            g_lastConfigContents = contents;
            Log("Configuration loaded: targeted=" +
                std::to_string(g_config.pedSelection.showTargetedPed) +
                ", nearby=" + std::to_string(g_config.pedSelection.showNearbyPeds) +
                ", attacking=" + std::to_string(g_config.pedSelection.showAttackingPeds) +
                ", wave=" + std::to_string(g_config.enableWaveEffect) +
                ", skipVehicles=" + std::to_string(g_config.skipPedsInVehicles) +
                ", maxDistance=" + std::to_string(g_config.maxDistance) +
                ", radius=" + std::to_string(g_config.ringRadius));
        }
    }

    std::vector<int> GetPedHandles(int playerPed)
    {
        if (g_api.worldGetAllPeds)
        {
            std::array<int, 2048> handles{};
            const int count = std::clamp(
                g_api.worldGetAllPeds(handles.data(), static_cast<int>(handles.size())),
                0, static_cast<int>(handles.size()));
            return { handles.begin(), handles.begin() + count };
        }

        // Standard Script Hook V builds do not all expose worldGetAllPeds.
        // GET_PED_NEARBY_PEDS is the compatible native fallback. Its output
        // buffer stores handles in every second slot, starting at index 2.
        constexpr int maximumPeds = 512;
        std::array<int, maximumPeds * 2 + 2> buffer{};
        buffer[0] = maximumPeds;
        const int found = CallNative<int>(
            HASH_GET_PED_NEARBY_PEDS, playerPed, buffer.data(), -1);
        const int count = std::clamp(found, 0, maximumPeds);

        std::vector<int> handles;
        handles.reserve(static_cast<std::size_t>(count));
        for (int i = 0; i < count; ++i)
        {
            const int handle = buffer[2 + i * 2];
            if (handle != 0)
                handles.push_back(handle);
        }
        return handles;
    }

    double Distance(const bhrv::Vec3& a, const bhrv::Vec3& b) noexcept
    {
        const double x = a.x - b.x;
        const double y = a.y - b.y;
        const double z = a.z - b.z;
        return std::sqrt(x * x + y * y + z * z);
    }

    bool ProjectVertex(
        const bhrv::RingVertex& source,
        const bhrv::CameraProjection& camera,
        bhrv::D3D11RingVertex& output)
    {
        bhrv::ProjectedPoint projected{};
        if (!bhrv::ProjectWorldPoint(camera, source.position, projected))
            return false;

        output = {
            static_cast<float>(projected.x * projected.viewDepth),
            static_cast<float>(projected.y * projected.viewDepth),
            static_cast<float>(projected.depth * projected.viewDepth),
            static_cast<float>(projected.viewDepth),
            static_cast<float>(source.u),
            static_cast<float>(source.v),
            source.color.r / 255.0f,
            source.color.g / 255.0f,
            source.color.b / 255.0f,
            source.color.a / 255.0f
        };
        return true;
    }

    void AppendTriangles(
        std::vector<bhrv::D3D11RingDrawCommand>& commands,
        const std::vector<bhrv::TexturedTriangle>& triangles,
        bool foreground,
        const bhrv::CameraProjection& camera,
        std::size_t& geometryTriangleCount,
        std::size_t& projectedVertexCount,
        std::size_t& rejectedVertexCount)
    {
        geometryTriangleCount += triangles.size();
        bhrv::D3D11RingDrawCommand command{};
        command.foreground = foreground;
        command.vertices.reserve(triangles.size() * 3);

        for (const auto& triangle : triangles)
        {
            bhrv::D3D11RingVertex a{}, b{}, c{};
            const bool validA = ProjectVertex(triangle.a, camera, a);
            const bool validB = ProjectVertex(triangle.b, camera, b);
            const bool validC = ProjectVertex(triangle.c, camera, c);
            projectedVertexCount += static_cast<std::size_t>(validA) +
                                    static_cast<std::size_t>(validB) +
                                    static_cast<std::size_t>(validC);
            rejectedVertexCount += static_cast<std::size_t>(!validA) +
                                   static_cast<std::size_t>(!validB) +
                                   static_cast<std::size_t>(!validC);
            if (!validA || !validB || !validC)
                continue;

            command.vertices.push_back(a);
            command.vertices.push_back(b);
            command.vertices.push_back(c);
        }

        if (!command.vertices.empty())
            commands.push_back(std::move(command));
    }

    void BuildFrame()
    {
        // Present callbacks also run while the pause map/front-end is open.
        // Publish an empty frame so no world-space rings remain over the UI.
        const bool pauseMenuActive =
            CallNative<bool>(HASH_IS_PAUSE_MENU_ACTIVE);
        if (!bhrv::ShouldRenderWorldMeters(pauseMenuActive))
        {
            g_renderer.PublishFrame({});
            return;
        }

        const int playerId = CallNative<int>(HASH_PLAYER_ID);
        const int playerPed = CallNative<int>(HASH_GET_PLAYER_PED, playerId);
        if (playerPed == 0)
        {
            if (!g_loggedMissingPlayerPed)
            {
                Log("WARNING: PLAYER_PED_ID returned 0; ped scanning cannot start yet.");
                g_loggedMissingPlayerPed = true;
            }
            g_renderer.PublishFrame({});
            return;
        }

        const bhrv::Vec3 playerPosition =
            ToVec3(CallNative<NativeVector3>(HASH_GET_ENTITY_COORDS, playerPed, false));

        const NativeVector3 cameraPosition =
            CallNative<NativeVector3>(HASH_GET_FINAL_RENDERED_CAM_COORD);
        const NativeVector3 cameraRotation =
            CallNative<NativeVector3>(HASH_GET_FINAL_RENDERED_CAM_ROT, 2);
        double fov = CallNative<float>(HASH_GET_FINAL_RENDERED_CAM_FOV);
        double nearClip = CallNative<float>(HASH_GET_FINAL_RENDERED_CAM_NEAR_CLIP);
        double farClip = CallNative<float>(HASH_GET_FINAL_RENDERED_CAM_FAR_CLIP);
        double aspect = CallNative<float>(HASH_GET_ASPECT_RATIO, false);

        if (!std::isfinite(fov) || fov <= 1.0 || fov >= 179.0)
            fov = 55.0;
        if (!std::isfinite(nearClip) || nearClip <= 0.0)
            nearClip = 0.1;
        if (!std::isfinite(farClip) || farClip <= nearClip)
            farClip = 4000.0;
        if (!std::isfinite(aspect) || aspect <= 0.1)
            aspect = 16.0 / 9.0;

        bhrv::CameraProjection camera{};
        camera.position = ToVec3(cameraPosition);
        camera.basis = bhrv::BuildGtaCameraBasis(ToVec3(cameraRotation));
        camera.verticalFovRadians = bhrv::DegreesToRadians(fov);
        camera.aspectRatio = aspect;
        camera.nearClip = nearClip;
        camera.farClip = farClip;
        camera.reversedDepth = g_renderer.UsesReversedDepth();

        const bool aiming = g_config.pedSelection.showTargetedPed;
        int targetPed = 0;
        if (aiming)
            CallNative<bool>(
                HASH_GET_ENTITY_PLAYER_IS_FREE_AIMING_AT, playerId, &targetPed);

        const double elapsedSeconds =
            static_cast<double>(CallNative<int>(HASH_GET_GAME_TIMER)) / 1000.0;
        const double cameraAngle = bhrv::DegreesToRadians(cameraRotation.z);

        std::vector<bhrv::D3D11RingDrawCommand> commands;
        const auto pedHandles = GetPedHandles(playerPed);
        commands.reserve(pedHandles.size() * 4);
        if (pedHandles.empty())
            ++g_emptyPedFrames;
        else
            g_emptyPedFrames = 0;

        std::size_t selectedCount = 0;
        std::size_t geometryTriangleCount = 0;
        std::size_t projectedVertexCount = 0;
        std::size_t rejectedVertexCount = 0;
        for (const int ped : pedHandles)
        {
            if (ped == 0 || ped == playerPed)
                continue;
            if (CallNative<bool>(HASH_IS_PED_A_PLAYER, ped) ||
                !CallNative<bool>(HASH_IS_PED_HUMAN, ped) ||
                !CallNative<bool>(HASH_IS_ENTITY_VISIBLE, ped))
                continue;
            if (g_config.skipPedsInVehicles &&
                CallNative<bool>(HASH_IS_PED_IN_ANY_VEHICLE, ped, false))
                continue;

            const int health = CallNative<int>(HASH_GET_ENTITY_HEALTH, ped);
            if (health <= 0)
                continue;

            const bhrv::Vec3 pedPosition =
                ToVec3(CallNative<NativeVector3>(HASH_GET_ENTITY_COORDS, ped, false));
            const double distance = Distance(pedPosition, playerPosition);
            if (distance > g_config.maxDistance ||
                std::abs(pedPosition.z - playerPosition.z) > g_config.maxHeightDiff)
                continue;

            bhrv::PedSelectionState selection{};
            selection.isTargeted = ped == targetPed;
            selection.isNearby = distance <= g_config.maxDistance;
            if (g_config.pedSelection.showAttackingPeds)
                selection.isAttackingPlayer =
                    CallNative<bool>(HASH_IS_PED_IN_COMBAT, ped, playerPed);

            if (!bhrv::ShouldDisplayPed(g_config.pedSelection, selection))
                continue;

            const int maximumHealth = CallNative<int>(HASH_GET_ENTITY_MAX_HEALTH, ped);
            const int armor = CallNative<int>(HASH_GET_PED_ARMOUR, ped);

            bhrv::PedMeterValues values{};
            values.health = health;
            values.maximumHealth = maximumHealth > 0 ? maximumHealth : 100;
            values.armor = std::max(0, armor);
            values.maximumArmor = 100.0;

            bhrv::PedRingSettings ringSettings = g_config.rings;
            ringSettings.outerHealthRadius = g_config.ringRadius;
            bhrv::PedRingVisuals visuals =
                bhrv::BuildPedRingVisuals(ringSettings, values);
            if (!g_config.tintByHealth)
                visuals.outerHealth.color = { 255, 255, 255, 255 };

            // Anchor the ring below the midpoint between the ped's feet,
            // rather than at the entity origin (which can drift with animation
            // and ragdoll motion). Bone positions are accepted only when both
            // are finite and plausibly close to the ped's world position.
            const bhrv::Vec3 leftFoot = ToVec3(CallNative<NativeVector3>(
                HASH_GET_PED_BONE_COORDS, ped, BONE_SKEL_L_FOOT,
                0.0f, 0.0f, 0.0f));
            const bhrv::Vec3 rightFoot = ToVec3(CallNative<NativeVector3>(
                HASH_GET_PED_BONE_COORDS, ped, BONE_SKEL_R_FOOT,
                0.0f, 0.0f, 0.0f));
            const auto usableFoot = [&](const bhrv::Vec3& foot) noexcept
            {
                return std::isfinite(foot.x) && std::isfinite(foot.y) &&
                    std::isfinite(foot.z) && Distance(foot, pedPosition) <= 2.5;
            };
            const bool hasFootPair =
                usableFoot(leftFoot) && usableFoot(rightFoot);
            const bhrv::Vec3 footMidpoint = hasFootPair
                ? bhrv::Midpoint(leftFoot, rightFoot)
                : pedPosition;

            // Resolve the ground directly beneath the midpoint between feet.
            // If the ground query fails, use the lower foot as a stable fallback.
            float groundZ{};
            const bool hasGroundZ = CallNative<bool>(
                HASH_GET_GROUND_Z_FOR_3D_COORD,
                static_cast<float>(footMidpoint.x),
                static_cast<float>(footMidpoint.y),
                static_cast<float>(footMidpoint.z + 1.5),
                &groundZ, false, false);

            bhrv::Vec3 ringCenter = footMidpoint;
            if (hasGroundZ && std::isfinite(groundZ))
                ringCenter.z = static_cast<double>(groundZ) + g_config.groundLift;
            else if (hasFootPair)
                ringCenter.z = (std::min)(leftFoot.z, rightFoot.z) + g_config.groundLift;
            else
                ringCenter.z -= g_config.footOffset - g_config.groundLift;

            const bhrv::PedRingTriangles triangles =
                bhrv::BuildPedRingTriangles(ringCenter, cameraAngle, visuals,
                    g_config.enableWaveEffect, elapsedSeconds);

            // Preserve the original hpbg base -> hpfg value-arc draw order.
            // Outer health is drawn before the optional inner armour meter.
            AppendTriangles(commands, triangles.healthBackground, false, camera, geometryTriangleCount, projectedVertexCount, rejectedVertexCount);
            AppendTriangles(commands, triangles.healthForeground, true, camera, geometryTriangleCount, projectedVertexCount, rejectedVertexCount);
            AppendTriangles(commands, triangles.armorBackground, false, camera, geometryTriangleCount, projectedVertexCount, rejectedVertexCount);
            AppendTriangles(commands, triangles.armorForeground, true, camera, geometryTriangleCount, projectedVertexCount, rejectedVertexCount);
            ++selectedCount;
        }

        const std::size_t drawCommandCount = commands.size();
        g_renderer.PublishFrame(std::move(commands));

        if (selectedCount == 0)
            ++g_emptySelectionFrames;
        else
            g_emptySelectionFrames = 0;

        if (++g_frameCount % 300 == 0)
        {
            Log("Runtime stats: frame=" + std::to_string(g_frameCount) +
                ", pedsEnumerated=" + std::to_string(pedHandles.size()) +
                ", selected=" + std::to_string(selectedCount) +
                ", drawCommands=" + std::to_string(drawCommandCount) +
                ", geometryTriangles=" + std::to_string(geometryTriangleCount) +
                ", projectedVertices=" + std::to_string(projectedVertexCount) +
                ", rejectedVertices=" + std::to_string(rejectedVertexCount) +
                ", consecutiveEmptyPedFrames=" + std::to_string(g_emptyPedFrames) +
                ", consecutiveEmptySelectionFrames=" + std::to_string(g_emptySelectionFrames));
        }
    }

    void ScriptMain()
    {
        InitialisePaths();
        ReloadConfig();
        g_lastConfigReload = GetTickCount64();
        Log("BullyHealthRingV runtime initialised.");

        for (;;)
        {
            const ULONGLONG now = GetTickCount64();
            if (now - g_lastConfigReload >= 2000)
            {
                ReloadConfig();
                g_lastConfigReload = now;
            }

            try
            {
                BuildFrame();
            }
            catch (const std::exception& error)
            {
                Log(std::string("ERROR in BuildFrame: ") + error.what());
            }
            catch (...)
            {
                Log("ERROR in BuildFrame: unknown C++ exception.");
            }
            g_api.scriptWait(0);
        }
    }

    void OnPresent(void* swapChain)
    {
        g_renderer.OnPresent(swapChain);
    }

    template <typename T>
    bool ResolveExport(
        HMODULE module, const char* decoratedName, const char* plainName, T& output)
    {
        FARPROC address = GetProcAddress(module, decoratedName);
        if (!address && plainName)
            address = GetProcAddress(module, plainName);
        output = reinterpret_cast<T>(address);
        return output != nullptr;
    }

    bool ResolveScriptHook()
    {
        HMODULE module = GetModuleHandleA("ScriptHookV.dll");
        if (!module)
        {
            OutputDebugStringA("BullyHealthRingV: ScriptHookV.dll is not loaded.\n");
            return false;
        }

        const bool required =
            ResolveExport(module, "?scriptRegister@@YAXPEAUHINSTANCE__@@P6AXXZ@Z",
                "scriptRegister", g_api.scriptRegister) &&
            ResolveExport(module, "?scriptUnregister@@YAXPEAUHINSTANCE__@@@Z",
                "scriptUnregister", g_api.scriptUnregister) &&
            ResolveExport(module, "?scriptWait@@YAXK@Z",
                "scriptWait", g_api.scriptWait) &&
            ResolveExport(module, "?nativeInit@@YAX_K@Z",
                "nativeInit", g_api.nativeInit) &&
            ResolveExport(module, "?nativePush64@@YAX_K@Z",
                "nativePush64", g_api.nativePush64) &&
            ResolveExport(module, "?nativeCall@@YAPEA_KXZ",
                "nativeCall", g_api.nativeCall) &&
            ResolveExport(module, "?presentCallbackRegister@@YAXP6AXPEAX@Z@Z",
                "presentCallbackRegister", g_api.presentCallbackRegister) &&
            ResolveExport(module, "?presentCallbackUnregister@@YAXP6AXPEAX@Z@Z",
                "presentCallbackUnregister", g_api.presentCallbackUnregister);

        ResolveExport(module, "?worldGetAllPeds@@YAHPEAHH@Z",
            "worldGetAllPeds", g_api.worldGetAllPeds);
        if (!required)
        {
            OutputDebugStringA("BullyHealthRingV: required Script Hook V exports are missing.\n");
            return false;
        }

        g_api.ready = true;
        return true;
    }

    DWORD WINAPI BootstrapThread(void*)
    {
        InitialisePaths();
        Log("ASI bootstrap thread started.");

        bool resolved = false;
        for (int attempt = 1; attempt <= 80; ++attempt)
        {
            if (ResolveScriptHook())
            {
                resolved = true;
                break;
            }
            Sleep(250);
        }

        if (!resolved)
        {
            Log("FATAL: Script Hook V API could not be resolved after 20 seconds. Script and render callbacks were not registered.");
            return 0;
        }

        Log("Registering Direct3D Present callback.");
        g_api.presentCallbackRegister(&OnPresent);
        Log("Registering Script Hook V script callback.");
        g_api.scriptRegister(g_module, &ScriptMain);
        Log("Script and Present callbacks registered.");
        return 0;
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        g_module = module;
        DisableThreadLibraryCalls(module);
        HANDLE thread = CreateThread(nullptr, 0, &BootstrapThread, nullptr, 0, nullptr);
        if (thread)
            CloseHandle(thread);
        else
            OutputDebugStringA("BullyHealthRingV: failed to create bootstrap thread.\\n");
    }
    else if (reason == DLL_PROCESS_DETACH)
    {
        if (g_api.ready)
        {
            g_api.presentCallbackUnregister(&OnPresent);
            g_api.scriptUnregister(g_module);
            g_renderer.Shutdown();
        }
    }
    return TRUE;
}
