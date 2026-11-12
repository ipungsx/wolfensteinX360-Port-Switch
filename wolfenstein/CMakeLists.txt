# wolfenstein - Condemned: Criminal Origins (Xbox 360) on the Nintendo Switch, as a homebrew NRO.
#
# Modelled on ds2-nx (https://github.com/VasilkovND/ds2-nx). Unlike Dead Space 2, no recompiled tree of this game
# exists anywhere: tools/codegen.sh generates it from YOUR default.xex with ReXGlue v0.10.0 (recomp/).
#
# Configure (Switch; tools/build_linux.sh does all of this):
#   cmake -S wolfenstein -B wolfenstein/out/sw -G Ninja -DCMAKE_BUILD_TYPE=Release \
#     -DCMAKE_TOOLCHAIN_FILE=tools/switch/cmake/switch-devkitA64.cmake \
#     -DREXSDK_DIR=$PWD/sdk -DWOLF_GEN_DIR=$PWD/wolfenstein/recomp/generated/default -DREXGLUE_SWITCH_DEKO3D=ON
#   cmake --build wolfenstein/out/sw

cmake_minimum_required(VERSION 3.25)
project(wolfenstein LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(cmake/wolf_switch.cmake)

set(WOLF_SOURCES
    src/main.cpp
    src/wolf_cpu.cpp
    src/wolf_shader_dump.cpp
    src/wolf_shaders.cpp
    src/wolf_menu.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../shaders/ds_shader_library.cpp
)
if(REXGLUE_SWITCH_DEKO3D)
    list(APPEND WOLF_SOURCES src/wolf_gpu.cpp)
endif()

add_executable(wolfenstein ${WOLF_SOURCES})

if(REXGLUE_SWITCH_DEKO3D)
    wolf_setup_target(wolfenstein)
    rexglue_switch_add_deko3d(wolfenstein)
    target_compile_definitions(wolfenstein PRIVATE WOLF_DEKO3D=1)
else()
    wolf_setup_target(wolfenstein GPU_PLUGINS xenos)
endif()

target_include_directories(wolfenstein PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../shaders
                           ${REXSDK_DIR}/thirdparty/xxHash)

set(WOLF_VERSION "0.2.0")
execute_process(COMMAND git rev-parse --short=10 HEAD WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
                OUTPUT_VARIABLE WOLF_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT WOLF_COMMIT)
    set(WOLF_COMMIT "unknown")
endif()
target_compile_definitions(wolfenstein PRIVATE WOLF_VERSION="${WOLF_VERSION}" WOLF_COMMIT="${WOLF_COMMIT}")

# Debug modes (ZL + ZR shortcuts, telemetria.flag) are ON while the port is being brought up.
option(WOLF_DEPURACION "Debug modes: ZL + ZR shortcuts, telemetria.flag" ON)
target_compile_definitions(wolfenstein PRIVATE WOLF_DEPURACION=$<BOOL:${WOLF_DEPURACION}>)

if(REXGLUE_PLATFORM_SWITCH)
    # Homebrew Menu icon: the game's own title image from YOUR default.xex when tools/make_icon.py has made
    # assets/icon.jpg (never committed); otherwise res/icon.jpg, ours, with nothing from the game.
    option(WOLF_ICON_DEL_DISCO "Homebrew menu icon from your own disc (assets/icon.jpg)" ON)
    set(WOLF_ICON "${CMAKE_CURRENT_SOURCE_DIR}/res/icon.jpg")
    if(WOLF_ICON_DEL_DISCO AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.jpg")
        set(WOLF_ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.jpg")
    endif()
    message(STATUS "wolfenstein: icon ${WOLF_ICON}")
    rexglue_switch_add_nro(wolfenstein
        NAME "Condemned: Criminal Origins"
        AUTHOR "wolfenstein-nx"
        VERSION "${WOLF_VERSION}"
        ICON "${WOLF_ICON}")
endif()
