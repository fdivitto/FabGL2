# ESP32: linker.lf puts the VGA scanline function of the Apple II screen in IRAM (no VGA on ESP32-S3)
set(fragments "")
if(IDF_TARGET STREQUAL "esp32")
  set(fragments "linker.lf")
endif()

idf_component_register(SRC_DIRS "."
                       INCLUDE_DIRS "."
                       REQUIRES fabgl
                       LDFRAGMENTS ${fragments})
