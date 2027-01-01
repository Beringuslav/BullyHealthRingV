cmake_minimum_required(VERSION 3.24)

project(BullyHealthRingV VERSION 0.1.0 LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "BullyHealthRingV targets Windows only.")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "BullyHealthRingV must be built for 64-bit Windows (x64).")
endif()

include(CTest)

if(MSVC)
    # Avoid a dependency on the debug or dynamic Visual C++ runtime in the ASI.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_library(BullyHealthRingVRender STATIC EXCLUDE_FROM_ALL
    runtime/d3d11_ring_renderer.cpp
)
target_include_directories(BullyHealthRingVRender PUBLIC include)
target_compile_features(BullyHealthRingVRender PUBLIC cxx_std_17)
target_compile_definitions(BullyHealthRingVRender PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(BullyHealthRingVRender PUBLIC d3d11 dxgi d3dcompiler windowscodecs ole32)

add_library(BullyHealthRingVRuntime SHARED EXCLUDE_FROM_ALL
    runtime/plugin.cpp
)
target_include_directories(BullyHealthRingVRuntime PRIVATE include)
target_compile_features(BullyHealthRingVRuntime PRIVATE cxx_std_17)
target_compile_definitions(BullyHealthRingVRuntime PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(BullyHealthRingVRuntime PRIVATE BullyHealthRingVRender)
set_target_properties(BullyHealthRingVRuntime PROPERTIES
    PREFIX ""
    OUTPUT_NAME "BullyHealthRingV"
    SUFFIX ".asi"
)

if(BUILD_TESTING)
    add_executable(BullyHealthRingVHealthMeterTests
        tests/health_meter_color_tests.cpp
    )
    target_include_directories(BullyHealthRingVHealthMeterTests PRIVATE include)
    target_compile_features(BullyHealthRingVHealthMeterTests PRIVATE cxx_std_17)
    add_test(NAME BullyHealthRingV.HealthMeterColors COMMAND BullyHealthRingVHealthMeterTests)

    add_executable(BullyHealthRingVPedSelectionTests
        tests/ped_selection_tests.cpp
    )
    target_include_directories(BullyHealthRingVPedSelectionTests PRIVATE include)
    target_compile_features(BullyHealthRingVPedSelectionTests PRIVATE cxx_std_17)
    add_test(NAME BullyHealthRingV.PedSelection COMMAND BullyHealthRingVPedSelectionTests)

    add_executable(BullyHealthRingVPedRingVisualsTests
        tests/ped_ring_visuals_tests.cpp
    )
    target_include_directories(BullyHealthRingVPedRingVisualsTests PRIVATE include)
    target_compile_features(BullyHealthRingVPedRingVisualsTests PRIVATE cxx_std_17)
    add_test(NAME BullyHealthRingV.PedRingVisuals COMMAND BullyHealthRingVPedRingVisualsTests)

    add_executable(BullyHealthRingVTextureCompositingTests
        tests/texture_compositing_tests.cpp
    )
    target_include_directories(BullyHealthRingVTextureCompositingTests PRIVATE include)
    target_compile_features(BullyHealthRingVTextureCompositingTests PRIVATE cxx_std_17)
    add_test(NAME BullyHealthRingV.TextureCompositing COMMAND BullyHealthRingVTextureCompositingTests)

    add_executable(BullyHealthRingVRingGeometryTests
        tests/ring_geometry_tests.cpp
    )
    target_include_directories(BullyHealthRingVRingGeometryTests PRIVATE include)
    target_compile_features(BullyHealthRingVRingGeometryTests PRIVATE cxx_std_17)
    add_test(NAME BullyHealthRingV.RingGeometry COMMAND BullyHealthRingVRingGeometryTests)

    add_executable(BullyHealthRingVConfigTests
        tests/config_tests.cpp
    )
    target_include_directories(BullyHealthRingVConfigTests PRIVATE include)
    target_compile_features(BullyHealthRingVConfigTests PRIVATE cxx_std_17)
    add_test(NAME BullyHealthRingV.Configuration COMMAND BullyHealthRingVConfigTests)

    add_executable(BullyHealthRingVTexturedPolySubmissionTests
        tests/textured_poly_submission_tests.cpp
    )
    target_include_directories(BullyHealthRingVTexturedPolySubmissionTests PRIVATE include)
    target_compile_features(BullyHealthRingVTexturedPolySubmissionTests PRIVATE cxx_std_17)
    add_test(NAME BullyHealthRingV.TexturedPolySubmission COMMAND BullyHealthRingVTexturedPolySubmissionTests)

    add_executable(BullyHealthRingVCameraProjectionTests
        tests/camera_projection_tests.cpp
    )
    target_include_directories(BullyHealthRingVCameraProjectionTests PRIVATE include)
    target_compile_features(BullyHealthRingVCameraProjectionTests PRIVATE cxx_std_17)
    add_test(NAME BullyHealthRingV.CameraProjection COMMAND BullyHealthRingVCameraProjectionTests)
endif()
