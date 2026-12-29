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
set(CMAKE_PROJECT_NAME ProjetMSC)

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
    ${CMAKE_CURRENT_SOURCE_DIR}/App/app_main.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/bsp/bsp_safety.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/bsp/bsp_mpu.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/bsp/bsp_tim7.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/bsp/bsp_dma_buffers.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/bsp/bsp_i2c.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/bsp/bsp_tmc_uart.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/bsp/bsp_stepper.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/bsp/bsp_rtc.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/bsp/bsp_flash_cfg.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/bsp/bsp_uart_dma.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/cli/cli_line_editor.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/drivers/tmc2209.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/drivers/bno055.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/drivers/mcp23008.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/drivers/gnss_nmea.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/motion/kinematics.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/motion/motion_pid.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/motion/motion_axis.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/tasks/app_state.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/tasks/task_motion.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/tasks/task_imu.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/tasks/task_gnss.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/tasks/task_com_esp32.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/tasks/task_supervisor.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/tasks/task_diag_log.c
)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/App
)

# Add project symbols (macros)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined symbols
)

# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx

    # Add user defined libraries
)
