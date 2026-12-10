cmake_minimum_required(VERSION 3.13)

# One codebase, two chips:
#   cmake -B build-rp2040 -DPICO_BOARD=pico   && cmake --build build-rp2040
#   cmake -B build-rp2350 -DPICO_BOARD=pico2  && cmake --build build-rp2350
set(PICO_BOARD pico CACHE STRING "pico (RP2040) or pico2 (RP2350)")
include(pico_sdk_import.cmake)

project(sketchy_sdwire C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
pico_sdk_init()

add_executable(sdmux
  src/main.c
  src/mux.c
  src/cli.c
  src/msc_disk.c
  src/usb_descriptors.c
  src/sd_sdio.c
  lib/SDIO_RP2350/sdio_rp2350.cpp
)
pico_generate_pio_header(sdmux ${CMAKE_CURRENT_LIST_DIR}/lib/SDIO_RP2350/sdio_rp2350.pio)

target_include_directories(sdmux PRIVATE src lib/SDIO_RP2350)
target_compile_options(sdmux PRIVATE -Wall -Wextra -Wno-unused-parameter)
# The vendored driver is kept as-is; silence its warnings only.
set_source_files_properties(lib/SDIO_RP2350/sdio_rp2350.cpp PROPERTIES COMPILE_OPTIONS "-w")
target_compile_definitions(sdmux PRIVATE PICO_STDIO_UART=1)

target_link_libraries(sdmux PRIVATE
  pico_stdlib pico_unique_id
  hardware_pio hardware_dma hardware_adc hardware_clocks hardware_vreg hardware_uart
  tinyusb_device)
pico_enable_stdio_usb(sdmux 0)
pico_enable_stdio_uart(sdmux 1)
pico_add_extra_outputs(sdmux)
