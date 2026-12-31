cmake_minimum_required(VERSION 3.20)
project(ow2_aimassist LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "This project targets x64 Windows only.")
endif()

option(OW2_ENABLE_ARDUINO "Build the optional serial/Arduino HID input backend" OFF)
option(OW2_ENABLE_OVERLAY "Build the GDI overlay window" ON)

add_executable(ow2_aimassist
  src/main.cpp
  src/aim_loop.cpp
  src/frame.cpp
  src/offset_tool.cpp
  src/verifier.cpp
  src/gui.cpp
  src/process.cpp
  src/pattern_scan.cpp
  src/aim_math.cpp
  src/humanizer.cpp
  src/input.cpp
  src/config.cpp
  src/profiles.cpp
  src/heroes.cpp
  src/watchdog.cpp
  src/logger.cpp
  src/overlay.cpp
)

# offsets verifier/updater tool - CLI only (no GUI)
add_executable(ow2_offsets
  src/offsets_cli_main.cpp
  src/frame.cpp
  src/offset_tool.cpp
  src/verifier.cpp
  src/verifier_gui.cpp
  src/process.cpp
  src/aim_math.cpp
  src/heroes.cpp
)
target_include_directories(ow2_offsets PRIVATE src)
target_compile_options(ow2_offsets PRIVATE /W4 /permissive- /utf-8)
target_compile_definitions(ow2_offsets PRIVATE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(ow2_offsets PRIVATE gdi32 user32 comctl32)

target_include_directories(ow2_aimassist PRIVATE src)

target_compile_options(ow2_aimassist PRIVATE /W4 /permissive- /utf-8)
target_compile_definitions(ow2_aimassist PRIVATE _CRT_SECURE_NO_WARNINGS)

# gdiplus: UI drawing (anti-aliased rounded shapes) - dwmapi: rounded window corners (Win11)
target_link_libraries(ow2_aimassist PRIVATE gdi32 user32 winmm comctl32 dbghelp gdiplus dwmapi)

# helper tool: ow2_peek - dumps memory around an address (no debugger)
add_executable(ow2_peek
  src/peek.cpp
  src/process.cpp
)
target_include_directories(ow2_peek PRIVATE src)
target_compile_options(ow2_peek PRIVATE /W4 /permissive- /utf-8)
target_compile_definitions(ow2_peek PRIVATE _CRT_SECURE_NO_WARNINGS)

if(OW2_ENABLE_ARDUINO)
  target_compile_definitions(ow2_aimassist PRIVATE OW2_ENABLE_ARDUINO=1)
endif()

if(NOT OW2_ENABLE_OVERLAY)
  target_compile_definitions(ow2_aimassist PRIVATE OW2_DISABLE_OVERLAY=1)
endif()
