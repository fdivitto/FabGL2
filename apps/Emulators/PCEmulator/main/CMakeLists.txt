# ESP32: linker.lf puts the 80286 core in IRAM
set(fragments "")
if(IDF_TARGET STREQUAL "esp32")
  set(fragments "linker.lf")
endif()

idf_component_register(SRC_DIRS "."
                       INCLUDE_DIRS "."
                       REQUIRES fabgl esp_psram
                       LDFRAGMENTS ${fragments})
