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

add_executable(pixel_eater
    src/main.c
    src/game-lib/dots.c
    src/ssd1306-lib/ssd1306.c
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
)

pico_enable_stdio_usb(pixel_eater 0)
pico_enable_stdio_uart(pixel_eater 0)

pico_add_extra_outputs(pixel_eater)