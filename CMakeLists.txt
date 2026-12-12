cmake_minimum_required(VERSION 3.13)

include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(pico_keyboard C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

pico_sdk_init()

add_executable(pico_keyboard
  src/main.cpp
  src/keyboard_control.cpp
  src/usb_descriptors.c
)

target_compile_options(pico_keyboard PRIVATE
  $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-rtti>
)

target_include_directories(pico_keyboard PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/src
)

target_link_libraries(pico_keyboard
  pico_stdlib
  tinyusb_device
  tinyusb_board
)

pico_enable_stdio_usb(pico_keyboard 0)
pico_enable_stdio_uart(pico_keyboard 0)
pico_add_extra_outputs(pico_keyboard)
