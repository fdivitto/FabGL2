# main/src = PrBoom engine (prboom-go of Retro-Go, GPL v2 or later); only change: z_zone.c lets the app choose the
# allocator of the zone blocks (Z_SYSMALLOC / Z_SYSFREE)
idf_component_register(SRC_DIRS "." "src"
                       INCLUDE_DIRS "." "src"
                       REQUIRES fabgl esp_psram esp_timer
                       LDFRAGMENTS "linker.lf")

# ESP32-S3 (TFT display): 65536 colors. PrBoom draws 16 bit pixels at the resolution of the display and the light is
# computed on the real colors, not on the 256 of the palette
if(IDF_TARGET STREQUAL "esp32s3")
  target_compile_definitions(${COMPONENT_LIB} PRIVATE FG_TRUECOLOR=1)
endif()

# PrBoom is old C code: build it as prboom-go does
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/i_fabgl.c PROPERTIES COMPILE_OPTIONS "-DHAVE_CONFIG_H;-std=gnu17")
file(GLOB prboom_sources "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c")
set_source_files_properties(${prboom_sources} PROPERTIES COMPILE_OPTIONS
  "-DHAVE_CONFIG_H;-std=gnu17;-O2;-w;-Wno-error;-Wno-address;-Wno-misleading-indentation;-Wno-format-overflow;-Wno-char-subscripts;-Wno-missing-field-initializers;-Wno-unused-variable;-Wno-unused-but-set-variable;-Wno-unused-function;-Wno-format-truncation;-Wno-stringop-truncation")

# zone blocks (Doom lump cache and level data) only in PSRAM: when it is full Doom frees its cache instead of filling
# the internal RAM (needed by the SD card driver)
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/src/z_zone.c PROPERTIES COMPILE_OPTIONS
  "-DHAVE_CONFIG_H;-std=gnu17;-O2;-w;-DZ_SYSMALLOC=fg_zoneMalloc;-DZ_SYSFREE=fg_zoneFree;-include;${CMAKE_CURRENT_SOURCE_DIR}/doomfabgl.h")
