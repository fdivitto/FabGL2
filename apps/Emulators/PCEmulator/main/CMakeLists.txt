# ESP32: linker.lf puts the 80286 core in IRAM
set(fragments "")
if(IDF_TARGET STREQUAL "esp32")
  set(fragments "linker.lf")
endif()

idf_component_register(SRC_DIRS "."
                       INCLUDE_DIRS "."
                       REQUIRES fabgl esp_psram
                       LDFRAGMENTS ${fragments})

# ESP32 before revision 3: a load that follows a store to the PSRAM may read the old value. The app is built without the
# compiler workaround (CONFIG_SPIRAM_CACHE_WORKAROUND=n, it slows down the CPU cores, which have their own MEMW between
# the instructions), but the host side of the BIOS works directly on the emulated RAM (keyboard buffer, BIOS data area)
if(IDF_TARGET STREQUAL "esp32")
  set_source_files_properties(bios.cpp vgabios.cpp PROPERTIES COMPILE_OPTIONS "-mfix-esp32-psram-cache-issue")
endif()
