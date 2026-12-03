# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.3.1)
set(toolchainVersion 15_2_Rel1)
set(picotoolVersion 2.3.1)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
set(PICO_BOARD pico CACHE STRING "Board type")

cmake_minimum_required(VERSION 3.13)

# Compatibility fix for CMake 3.31+ with Pico SDK ExternalProjects (pioasm)
set(ENV{CMAKE_POLICY_VERSION_MINIMUM} "3.5")

include(pico_sdk_import.cmake)

project(pixel_eater C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

pico_sdk_init()

# Power management build variant:
#   0 = B0 (Reference: CPU awake, OLED on)
#   1 = B1 (Display gating: OLED off at 10 s, CPU awake)
#   2 = B2 (CPU sleep: light sleep at 10 s, dormant at 60 s, OLED on)
#   3 = B3 (Combined: display gating + CPU light sleep + dormant)
set(POWER_BUILD 3 CACHE STRING "Power build variant (0=B0, 1=B1, 2=B2, 3=B3)")
set(POWER_DIAG_LOG 0 CACHE STRING "Enable USB stdio RAM telemetry dump (0=off, 1=on)")
set(POWER_REPLAY_MODE 0 CACHE STRING "Enable Experiment B deterministic 10-minute input replay (0=off, 1=on)")
set(REPLAY_ACTIVE_DURATION_MS 120000 CACHE STRING "Active replay window duration in ms per phase (default 120000)")
set(POWER_LATENCY_PROBE 0 CACHE STRING "Enable Experiment C GP14 latency marker output (0=off, 1=on)")

add_executable(pixel_eater
    src/main.c
    src/game-lib/dots.c
    src/game-lib/game.c
    src/power_mgr/power_mgr.c
    src/replay/replay.c
    src/ssd1306-lib/ssd1306.c
)

target_compile_definitions(pixel_eater PRIVATE
    POWER_BUILD=${POWER_BUILD}
    POWER_DIAG_LOG=${POWER_DIAG_LOG}
    POWER_REPLAY_MODE=${POWER_REPLAY_MODE}
    REPLAY_ACTIVE_DURATION_MS=${REPLAY_ACTIVE_DURATION_MS}
    POWER_LATENCY_PROBE=${POWER_LATENCY_PROBE}
)

target_include_directories(pixel_eater PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/src
)

target_link_libraries(pixel_eater
    pico_stdlib
    pico_low_power
    hardware_i2c
    hardware_adc
    hardware_gpio
    hardware_sync
    hardware_timer
)

if(POWER_DIAG_LOG)
    pico_enable_stdio_usb(pixel_eater 1)
else()
    pico_enable_stdio_usb(pixel_eater 0)
endif()
pico_enable_stdio_uart(pixel_eater 0)

pico_add_extra_outputs(pixel_eater)