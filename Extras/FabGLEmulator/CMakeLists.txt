# FabGL Emulator - runs FabGL and its apps on macOS.
#
#   cmake -S Extras/FabGLEmulator -B build_emulator -G Ninja -DCMAKE_BUILD_TYPE=Release
#   cmake --build build_emulator
#   open build_emulator/FabGLEmulator.app
#
# The library (components/fabgl/src) and the apps (apps/<Category>/<Name>/main) are compiled from their
# original sources. Each app becomes an executable (the emulated board) placed inside the app bundle; the app is
# the monitor, the speaker, the PS/2 keyboard and mouse and the serial console.

cmake_minimum_required(VERSION 3.24)
project(FabGLEmulator LANGUAGES C CXX OBJC OBJCXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
set(CMAKE_C_STANDARD 17)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
  set(CMAKE_OSX_DEPLOYMENT_TARGET 13.0)
endif()

get_filename_component(FABGL_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(FABGL_SRC "${FABGL_ROOT}/components/fabgl/src")
set(EMU_DIR   "${CMAKE_CURRENT_SOURCE_DIR}")

find_package(CURL REQUIRED)
find_package(ZLIB REQUIRED)

# warnings of the ESP32 code that are noise on the host (pointer/int sizes, register-like casts)
set(EMU_QUIET_WARNINGS
  -Wno-deprecated-declarations -Wno-unused-variable -Wno-unused-but-set-variable -Wno-unused-function
  -Wno-unused-private-field -Wno-missing-field-initializers -Wno-sign-compare -Wno-c99-designator
  -Wno-reorder-init-list -Wno-deprecated-volatile -Wno-deprecated-enum-enum-conversion
  -Wno-int-to-void-pointer-cast -Wno-pointer-to-int-cast -Wno-shorten-64-to-32 -Wno-format
  -Wno-writable-strings -Wno-register -Wno-invalid-offsetof -Wno-vla-cxx-extension
  -Wno-deprecated-anon-enum-enum-conversion -Wno-nan-infinity-disabled -Wno-dangling-else)

set(EMU_INCLUDES
  "${EMU_DIR}/hal/include"
  "${EMU_DIR}/common"
  "${FABGL_SRC}"
  "${FABGL_SRC}/fonts"
  "${FABGL_SRC}/images"
  "${FABGL_SRC}/comdrivers"
  "${FABGL_SRC}/devdrivers"
  "${FABGL_SRC}/dispdrivers"
  "${FABGL_SRC}/emudevs"
  "${FABGL_SRC}/network"
  "${FABGL_SRC}/scripting"
  "${FABGL_SRC}/touch")

# common settings of the emulated code (library, HAL, apps)
add_library(emu_settings INTERFACE)
target_include_directories(emu_settings INTERFACE ${EMU_INCLUDES})
target_compile_definitions(emu_settings INTERFACE FABGL_EMULATED=1)
target_compile_options(emu_settings INTERFACE
  "$<$<COMPILE_LANGUAGE:C,CXX>:-include>" "$<$<COMPILE_LANGUAGE:C,CXX>:${EMU_DIR}/hal/include/emu_compat.h>"
  -fno-strict-aliasing -funsigned-char ${EMU_QUIET_WARNINGS})


# FabGL library (unchanged sources). Replaced by the HAL: PS/2 controller (ULP), SerialPort (UART registers),
# ULP macros.
file(GLOB FABGL_SOURCES CONFIGURE_DEPENDS
  "${FABGL_SRC}/*.cpp"
  "${FABGL_SRC}/comdrivers/*.cpp"
  "${FABGL_SRC}/devdrivers/*.cpp"
  "${FABGL_SRC}/dispdrivers/*.cpp"
  "${FABGL_SRC}/emudevs/*.cpp"
  "${FABGL_SRC}/network/*.cpp"
  "${FABGL_SRC}/scripting/*.cpp"
  "${FABGL_SRC}/touch/*.cpp")
list(REMOVE_ITEM FABGL_SOURCES
  "${FABGL_SRC}/ulp_macro_ex.cpp"
  "${FABGL_SRC}/comdrivers/ps2controller.cpp"
  "${FABGL_SRC}/comdrivers/serialport.cpp")
add_library(fabgl STATIC ${FABGL_SOURCES})
target_link_libraries(fabgl PUBLIC emu_settings)
target_compile_options(fabgl PRIVATE -O2)


# emulated board (object library: its definitions of fopen(), stat()... must win over the system ones)
add_library(fabgl_hal OBJECT
  hal/src/board.cpp
  hal/src/freertos.cpp
  hal/src/i2s.cpp
  hal/src/idf_misc.cpp
  hal/src/mic.cpp
  hal/src/net.cpp
  hal/src/nvs.cpp
  hal/src/ps2.cpp
  hal/src/serial.cpp
  hal/src/vfs.cpp)
target_link_libraries(fabgl_hal PUBLIC emu_settings CURL::libcurl ZLIB::ZLIB
  "-framework AudioToolbox" "-framework CoreFoundation")
target_include_directories(fabgl_hal PRIVATE hal/src)


# apps: every folder under apps/ with an sdkconfig.defaults and a main/ (apps/<Category>/<Name>, also deeper,
# e.g. apps/Emulators/VIC20/PS2VGA). Composite video apps need a composite monitor: not emulated.
# The apps driven from the serial console (EMU_CONSOLE_APP_NAMES) open the console window when they start.
set(EMU_CONSOLE_APP_NAMES KeyboardScanCodes KeyboardVirtualKeys MouseStudio BTKeyboardScanCodes BTMouseStudio)
set(EMU_APPS "")
set(EMU_CONSOLE_APPS "")
file(GLOB_RECURSE app_defaults CONFIGURE_DEPENDS "${FABGL_ROOT}/apps/*/sdkconfig.defaults")
list(SORT app_defaults)
foreach(defaults ${app_defaults})
  get_filename_component(dir "${defaults}" DIRECTORY)
  file(RELATIVE_PATH rel "${FABGL_ROOT}/apps" "${dir}")
  if(rel MATCHES "/build/" OR NOT IS_DIRECTORY "${dir}/main")
    continue()
  endif()
  get_filename_component(name "${dir}" NAME)
  file(GLOB app_sources CONFIGURE_DEPENDS "${dir}/main/*.cpp" "${dir}/main/*.c" "${dir}/main/src/*.cpp" "${dir}/main/src/*.c")
  # skipped: composite apps, and TFT apps without a VGA display (TFT panels are not emulated)
  set(uses_composite FALSE)
  set(uses_tft FALSE)
  set(uses_vga FALSE)
  foreach(src ${app_sources})
    file(STRINGS "${src}" cvbs_lines REGEX "CVBS[A-Za-z0-9]*Controller")
    if(cvbs_lines)
      set(uses_composite TRUE)
    endif()
    file(STRINGS "${src}" tft_lines REGEX "TFT[A-Za-z0-9]*Controller")
    if(tft_lines)
      set(uses_tft TRUE)
    endif()
    file(STRINGS "${src}" vga_lines REGEX "VGA[A-Za-z0-9]*Controller")
    if(vga_lines)
      set(uses_vga TRUE)
    endif()
  endforeach()
  if(uses_composite OR (uses_tft AND NOT uses_vga))
    continue()
  endif()
  set(target "app_${name}")
  add_executable(${target} ${app_sources} $<TARGET_OBJECTS:fabgl_hal>)
  target_include_directories(${target} PRIVATE "${dir}/main")
  # main/src: third party C code of the app (e.g. the PrBoom engine of Freedoom), built with its own options
  if(IS_DIRECTORY "${dir}/main/src")
    target_include_directories(${target} PRIVATE "${dir}/main/src")
    file(GLOB app_c_sources "${dir}/main/*.c" "${dir}/main/src/*.c")
    set_source_files_properties(${app_c_sources} PROPERTIES COMPILE_OPTIONS "-DHAVE_CONFIG_H;-std=gnu17;-w")
  endif()
  target_link_libraries(${target} PRIVATE fabgl fabgl_hal)
  target_link_options(${target} PRIVATE -Wl,-stack_size,0x1000000)
  set_target_properties(${target} PROPERTIES
    OUTPUT_NAME "${name}"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/boards")
  list(APPEND EMU_APPS "${rel}")
  if(name IN_LIST EMU_CONSOLE_APP_NAMES)
    list(APPEND EMU_CONSOLE_APPS "${rel}")
  endif()
endforeach()


# the app (launcher, monitor, speaker, keyboard, mouse, console)
if(EXISTS "${EMU_DIR}/app/main.mm")
  add_subdirectory(app)
endif()
