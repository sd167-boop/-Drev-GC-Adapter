# Locates the Raspberry Pi Pico SDK: uses PICO_SDK_PATH (CMake or environment variable),
# otherwise downloads it.

if (DEFINED ENV{PICO_SDK_PATH} AND (NOT PICO_SDK_PATH))
    set(PICO_SDK_PATH $ENV{PICO_SDK_PATH})
endif ()

if (NOT PICO_SDK_PATH)
    include(FetchContent)
    if (POLICY CMP0169)
        cmake_policy(SET CMP0169 OLD)  # allow FetchContent_Populate on newer CMake
    endif ()
    FetchContent_Declare(pico_sdk
        GIT_REPOSITORY https://github.com/raspberrypi/pico-sdk
        GIT_TAG 2.1.1
    )
    FetchContent_GetProperties(pico_sdk)
    if (NOT pico_sdk_POPULATED)
        message("Downloading Raspberry Pi Pico SDK")
        FetchContent_Populate(pico_sdk)
    endif ()
    set(PICO_SDK_PATH ${pico_sdk_SOURCE_DIR})
endif ()

get_filename_component(PICO_SDK_PATH "${PICO_SDK_PATH}" REALPATH BASE_DIR "${CMAKE_BINARY_DIR}")
if (NOT EXISTS ${PICO_SDK_PATH}/pico_sdk_init.cmake)
    message(FATAL_ERROR "Directory '${PICO_SDK_PATH}' does not look like the Raspberry Pi Pico SDK")
endif ()

set(PICO_SDK_PATH ${PICO_SDK_PATH} CACHE PATH "Path to the Raspberry Pi Pico SDK" FORCE)
include(${PICO_SDK_PATH}/pico_sdk_init.cmake)
