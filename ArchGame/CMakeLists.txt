cmake_minimum_required(VERSION 3.16)
project(ArchGame LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

if(MSVC)
  add_compile_options(/W3 /permissive- /MP /utf-8)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
else()
  add_compile_options(-Wall -Wextra)
endif()

# --- third party -------------------------------------------------------------
# Jolt Physics: SSE2 baseline only so the game runs on old CPUs without SSE4/AVX.
foreach(opt TARGET_UNIT_TESTS TARGET_HELLO_WORLD TARGET_PERFORMANCE_TEST TARGET_SAMPLES TARGET_VIEWER
            USE_SSE4_1 USE_SSE4_2 USE_AVX USE_AVX2 USE_AVX512 USE_LZCNT USE_TZCNT USE_F16C USE_FMADD
            ENABLE_ALL_WARNINGS INTERPROCEDURAL_OPTIMIZATION GENERATE_DEBUG_SYMBOLS
            DEBUG_RENDERER_IN_DEBUG_AND_RELEASE PROFILER_IN_DEBUG_AND_RELEASE USE_STATIC_MSVC_RUNTIME_LIBRARY
            ENABLE_OBJECT_STREAM USE_ASSERTS)
  set(${opt} OFF CACHE BOOL "" FORCE)
endforeach()
add_subdirectory(third_party/JoltPhysics/Build ${CMAKE_BINARY_DIR}/jolt EXCLUDE_FROM_ALL)
if(MINGW)
  # third-party: Jolt casts GetProcAddress results (valid on Windows, flagged by GCC)
  target_compile_options(Jolt PRIVATE -Wno-cast-function-type)
endif()

add_library(miniz STATIC third_party/miniz/miniz.c)
target_include_directories(miniz PUBLIC third_party/miniz)
if(NOT MSVC)
  target_compile_options(miniz PRIVATE -w)
endif()

# --- world data (loader for the generated city) ------------------------------
add_library(worlddata STATIC src/world/WorldData.cpp src/world/MapCatalog.cpp)
target_include_directories(worlddata PUBLIC src)
target_link_libraries(worlddata PUBLIC miniz)
find_package(Threads REQUIRED)
target_link_libraries(worlddata PUBLIC Threads::Threads)

# --- tools ---------------------------------------------------------------------
add_executable(worldcheck tools/worldcheck/worldcheck.cpp)
target_link_libraries(worldcheck PRIVATE worlddata)

# --- vox3D fracture core (src/destruction/vox3d) and karhu shallow-water solver (src/water/karhu_fluid)
add_library(vox3d STATIC src/destruction/vox3d/src/fracture.c src/destruction/vox3d/shim/vox3d_shim.cpp)
target_include_directories(vox3d PUBLIC src/destruction/vox3d/shim src/destruction/vox3d/include src/destruction/vox3d/include/box3d)
if(NOT MSVC)
  target_compile_options(vox3d PRIVATE -w)
endif()
add_library(karhu_fluid STATIC src/water/karhu_fluid/Simulation/FluidSimulation.cpp src/water/karhu_fluid/Math/PerlinNoise.cpp)
target_include_directories(karhu_fluid SYSTEM PUBLIC src/water/karhu_fluid src/water/karhu_fluid/shim)
if(NOT MSVC)
  target_compile_options(karhu_fluid PRIVATE -w)
endif()

# --- engine (platform independent: voxels, physics, destruction, game, UI) ----
file(GLOB ENGINE_SOURCES CONFIGURE_DEPENDS
  src/core/*.cpp src/voxel/*.cpp src/physics/*.cpp src/destruction/*.cpp src/water/*.cpp
  src/fx/*.cpp src/audio/*.cpp src/assets/*.cpp src/game/*.cpp src/ui/*.cpp src/flight/*.cpp)
add_library(engine STATIC ${ENGINE_SOURCES})
target_include_directories(engine PUBLIC src third_party)
target_link_libraries(engine PUBLIC worlddata Jolt vox3d karhu_fluid)
if(WIN32)
  target_link_libraries(engine PUBLIC winmm)
endif()

add_executable(destructiontest tools/destructiontest/main.cpp)
target_link_libraries(destructiontest PRIVATE engine)

add_executable(flighttest tools/flighttest/main.cpp)
target_link_libraries(flighttest PRIVATE engine)
add_executable(arcadeflighttest tools/arcadeflighttest/main.cpp)
target_link_libraries(arcadeflighttest PRIVATE engine)

add_executable(sandtest tools/sandtest/main.cpp)
target_link_libraries(sandtest PRIVATE engine)

add_executable(gametest tools/gametest/main.cpp)
target_link_libraries(gametest PRIVATE engine)

add_executable(phase6test tools/phase6test/main.cpp)
target_link_libraries(phase6test PRIVATE engine)

foreach(t structtest phase8test phase9test watertest weathertest uipreview keybindtest hydrotest collapsetest tutorialtest texturetest)
  add_executable(${t} tools/${t}/main.cpp)
  target_link_libraries(${t} PRIVATE engine)
endforeach()

# --- the game (Windows: Direct3D 11) ------------------------------------------
if(WIN32)
  add_executable(archgame WIN32 src/platform/Win32Main.cpp src/platform/Launcher.cpp src/platform/sink.rc src/render/Renderer.cpp src/render/Renderer4.cpp src/render/Renderer5.cpp src/render/Renderer6.cpp src/render/Renderer7.cpp)
  target_link_libraries(archgame PRIVATE engine d3d11 dxgi winmm)
  if(MINGW)
    target_link_options(archgame PRIVATE -static -s -Wl,--subsystem,windows)
  endif()
endif()
