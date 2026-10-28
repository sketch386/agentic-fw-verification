cmake_minimum_required(VERSION 3.22)

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)


# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME custom-motor-controller-fw)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

# Enable CMake support for ASM and C languages
enable_language(C ASM)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user sources here
    Core/Src/can_dispatch.c
    Core/Src/current_sense.c
    Core/Src/motor_hal.c
    Core/Src/as5600.c
    Core/Src/bus_voltage.c
    Core/Src/mode_state_machine.c
    Core/Src/config_store.c
    Core/Src/foc_math.c
    Core/Src/current_controller.c
    Core/Src/position_controller.c
    Core/Src/foc_controller.c
)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined include paths
)

# Add project symbols (macros)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined symbols
)

# CAN burst host build (D-FW-2026-10-10-07, HW-011/HW-012): OFF in the shipped image. Flash only to the second
# controller with the motor disconnected. See the CAN_BURST_HOST block in Core/Src/main.c for the variables.
option(CAN_BURST_HOST "Send PDO_4 test-frame bursts to another controller" OFF)
option(CAN_BURST_LOOPBACK "FDCAN external loopback so a burst host exercises its own receive counters" OFF)
set(CAN_BURST_TARGET_ID 1 CACHE STRING "Device ID the burst is addressed to")
set(CAN_BURST_COUNT 2000 CACHE STRING "Frames per burst (max 5000)")
set(CAN_BURST_GAP_US 0 CACHE STRING "Gap between frames in us (0 = back to back)")
set(CAN_BURST_PERIOD_MS 3000 CACHE STRING "Time between bursts")
set(CAN_BURST_FLASH_FIRST 0 CACHE STRING "1 = flash-store request before each burst")
set(CAN_BURST_MAX_BURSTS 0 CACHE STRING "Stop after this many bursts (0 = unlimited)")
set(CAN_BURST_START_MS 3000 CACHE STRING "First burst this many ms after boot")
set(CAN_BURST_TERMINATE 0 CACHE STRING "1 = switch this board's CAN termination on at boot (RAM only)")
if(CAN_BURST_HOST)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE CAN_BURST_HOST
        CAN_BURST_TARGET_ID=${CAN_BURST_TARGET_ID}U CAN_BURST_COUNT=${CAN_BURST_COUNT}U
        CAN_BURST_GAP_US=${CAN_BURST_GAP_US}U CAN_BURST_PERIOD_MS=${CAN_BURST_PERIOD_MS}U
        CAN_BURST_FLASH_FIRST=${CAN_BURST_FLASH_FIRST}U CAN_BURST_MAX_BURSTS=${CAN_BURST_MAX_BURSTS}U
        CAN_BURST_TERMINATE=${CAN_BURST_TERMINATE}U CAN_BURST_START_MS=${CAN_BURST_START_MS}U)
endif()
option(CAN_RACE_HOST "With CAN_BURST_HOST: send flash-store + mode-request trials (HW-012 race) instead of bursts" OFF)
set(CAN_RACE_TRIALS_PER_GAP 15 CACHE STRING "Race trials per gap value")
set(CAN_RACE_MODE_FIRST 0 CACHE STRING "1 = send the mode request first, then the store")
set(CAN_RACE_MODE_BYTE 18 CACHE STRING "NMT mode byte the race host requests, decimal (18 = 0x12 velocity, 19 position, 17 torque, 16 current)")
option(CAN_RACE_SWEEP "With CAN_RACE_HOST: run position and torque, each store first then mode first, in one image (4 blocks)" OFF)
if(CAN_BURST_HOST AND CAN_RACE_HOST)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE CAN_RACE_HOST
        CAN_RACE_TRIALS_PER_GAP=${CAN_RACE_TRIALS_PER_GAP}U CAN_RACE_MODE_FIRST=${CAN_RACE_MODE_FIRST}U
        CAN_RACE_MODE_BYTE=${CAN_RACE_MODE_BYTE}U)
    if(CAN_RACE_SWEEP)
        target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE CAN_RACE_SWEEP)
    endif()
endif()
option(CAN_SDO_HOST "With CAN_BURST_HOST: send SDO read requests and record the replies (D-FW-2026-10-24-05/-06) instead of bursts" OFF)
set(CAN_SDO_POLL 1 CACHE STRING "1 = poll the SDO list automatically, 0 = only on command")
set(CAN_SDO_ROUNDS 10 CACHE STRING "SDO list rounds to run (0 = unlimited)")
set(CAN_SDO_GAP_MS 100 CACHE STRING "Time between SDO requests")
set(CAN_SDO_HB_MS 0 CACHE STRING "SDO host: also send a FUNC_HEARTBEAT to the target every this many ms (0 = off)")
if(CAN_BURST_HOST AND CAN_SDO_HOST)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE CAN_SDO_HOST
        CAN_SDO_POLL=${CAN_SDO_POLL}U CAN_SDO_ROUNDS=${CAN_SDO_ROUNDS}U CAN_SDO_GAP_MS=${CAN_SDO_GAP_MS}U
        CAN_SDO_HB_MS=${CAN_SDO_HB_MS}U)
endif()
option(CAN_SDO_HEAVY "With CAN_SDO_HOST: run the heavy-frame cycle (SDO writes, NMT, FUNC_FLASH, PDO_2) against the target (D-FW-2026-10-28-03)" OFF)
set(CAN_SDO_HEAVY_FLASH_EVERY 8 CACHE STRING "Heavy cycle: a FUNC_FLASH store every this many cycles")
set(CAN_SDO_HEAVY_MODE 0 CACHE STRING "Heavy cycle: 0 = full (SDO writes, FUNC_FLASH, NMT toggling, PDO_2), 1 = steady-energized (term writes and PDO_2 only, no NMT, no flash)")
set(CAN_SDO_HEAVY_DELAY_MS 0 CACHE STRING "Heavy cycle: start this many ms after CAN_BURST_START_MS (heartbeats alone before that)")
if(CAN_BURST_HOST AND CAN_SDO_HOST AND CAN_SDO_HEAVY)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE CAN_SDO_HEAVY CAN_SDO_HEAVY_FLASH_EVERY=${CAN_SDO_HEAVY_FLASH_EVERY}U CAN_SDO_HEAVY_MODE=${CAN_SDO_HEAVY_MODE} CAN_SDO_HEAVY_DELAY_MS=${CAN_SDO_HEAVY_DELAY_MS}U)
endif()
if(CAN_BURST_LOOPBACK)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE CAN_BURST_LOOPBACK)
endif()

# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx

    # Add user defined libraries
)
