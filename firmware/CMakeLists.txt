cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD waveshare_rp2040_zero CACHE STRING "Board type")

include(pico_sdk_import.cmake)

project(gc_adapter C CXX ASM)
set(CMAKE_C_STANDARD 11)

pico_sdk_init()

add_executable(gc_adapter
    src/main.c
    src/gc_controller.c
    src/stick.c
    src/usb_descriptors.c
)

pico_generate_pio_header(gc_adapter ${CMAKE_CURRENT_LIST_DIR}/src/joybus.pio)

target_include_directories(gc_adapter PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src)

target_link_libraries(gc_adapter
    pico_stdlib
    hardware_pio
    hardware_flash
    hardware_watchdog
    tinyusb_device
)

pico_enable_stdio_usb(gc_adapter 0)
pico_enable_stdio_uart(gc_adapter 0)

pico_add_extra_outputs(gc_adapter)   # produces gc_adapter.uf2
