cmake_minimum_required(VERSION 3.28)
project(AetheriaStudio LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Verified vcpkg dependencies
find_package(OpenGL REQUIRED)
find_package(glfw3 CONFIG REQUIRED)
find_package(glad CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(doctest CONFIG REQUIRED)

# Defensive lookup for imguizmo across vcpkg baselines
find_package(unofficial-imguizmo CONFIG QUIET)
if(TARGET unofficial::imguizmo::imguizmo)
    set(PRIMORDIA_IMGUIZMO_TARGET unofficial::imguizmo::imguizmo)
else()
    find_package(imguizmo CONFIG REQUIRED)
    set(PRIMORDIA_IMGUIZMO_TARGET imguizmo::imguizmo)
endif()

find_path(STB_INCLUDE_DIRS "stb_image_write.h" REQUIRED)
find_path(MINIAUDIO_INCLUDE_DIRS "miniaudio.h" REQUIRED)

# Common compile definitions enforced by GEMINI.md
set(PRIMORDIA_COMMON_DEFS
    GLFW_INCLUDE_NONE
    GLM_FORCE_RADIANS
    GLM_FORCE_DEPTH_ZERO_TO_ONE
    GLM_ENABLE_EXPERIMENTAL
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
)

# Shared pure-C++ core/math/sim/harness logic library (linkable by both app and headless tests)
set(PRIMORDIA_CORE_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/core/Camera.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/core/Camera.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/core/Config.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/core/Log.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/core/Rng.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/core/TimeStep.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/rhi/Bindings.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/rhi/GpuTypes.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/sim/IslandGenerator.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/sim/IslandGenerator.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/sim/IslandAI.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/sim/IslandAI.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/harness/CommandLine.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/harness/CommandLine.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/harness/ReplayRecorder.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/harness/ReplayRecorder.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/harness/ScriptRunner.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/harness/ScriptRunner.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/game/BreathController.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/game/BreathController.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/game/GameDirector.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/game/GameDirector.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/game/LevelLoader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/game/LevelLoader.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/game/Objectives.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/game/Objectives.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/game/VillagerSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/game/VillagerSystem.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/helioclast/OpticalSolver.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/helioclast/OpticalSolver.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/helioclast/HelioAI.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/helioclast/HelioAI.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/helioclast/HelioclastSim.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/helioclast/HelioclastSim.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/story/StorySystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/story/StorySystem.hpp"
)

add_library(AetheriaStudio_lib STATIC ${PRIMORDIA_CORE_SOURCES})
target_include_directories(AetheriaStudio_lib PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${STB_INCLUDE_DIRS}"
    "${MINIAUDIO_INCLUDE_DIRS}"
)
target_compile_definitions(AetheriaStudio_lib PUBLIC ${PRIMORDIA_COMMON_DEFS})
target_link_libraries(AetheriaStudio_lib PUBLIC glm::glm nlohmann_json::nlohmann_json)
if(MSVC)
    target_compile_options(AetheriaStudio_lib PRIVATE /W4 /wd4324 /permissive- /MP /Zc:__cplusplus)
endif()

# Main OpenGL 4.6 executable
file(GLOB_RECURSE PRIMORDIA_ALL_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.hpp"
)
# Exclude files already compiled into AetheriaStudio_lib to avoid duplicate symbols
list(REMOVE_ITEM PRIMORDIA_ALL_SOURCES ${PRIMORDIA_CORE_SOURCES})

add_executable(AetheriaStudio ${PRIMORDIA_ALL_SOURCES})
target_include_directories(AetheriaStudio PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${STB_INCLUDE_DIRS}"
    "${MINIAUDIO_INCLUDE_DIRS}"
)
target_compile_definitions(AetheriaStudio PRIVATE ${PRIMORDIA_COMMON_DEFS})
target_link_libraries(AetheriaStudio PRIVATE
    AetheriaStudio_lib
    OpenGL::GL
    glfw
    glad::glad
    imgui::imgui
    ${PRIMORDIA_IMGUIZMO_TARGET}
)
if(MSVC)
    target_compile_options(AetheriaStudio PRIVATE /W4 /wd4324 /permissive- /MP /Zc:__cplusplus)
endif()
set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT AetheriaStudio)

# Multi-config safe sync of shaders/ and data/ next to Debug/Release executable
add_custom_command(TARGET AetheriaStudio POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/shaders"
        "$<TARGET_FILE_DIR:AetheriaStudio>/shaders"
    COMMENT "Syncing GLSL 460 shaders to output directory"
)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/data")
    add_custom_command(TARGET AetheriaStudio POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/data"
            "$<TARGET_FILE_DIR:AetheriaStudio>/data"
        COMMENT "Syncing game data to output directory"
    )
endif()

# Headless C++ unit test executable
file(GLOB_RECURSE PRIMORDIA_TEST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.hpp"
)
if(PRIMORDIA_TEST_SOURCES)
    add_executable(AetheriaStudio_tests ${PRIMORDIA_TEST_SOURCES})
    target_link_libraries(AetheriaStudio_tests PRIVATE AetheriaStudio_lib doctest::doctest)
    if(MSVC)
        target_compile_options(AetheriaStudio_tests PRIVATE /W4 /permissive- /MP /Zc:__cplusplus)
    endif()
endif()
