# FabGL2 - ESP-IDF component
#
# Requires ESP-IDF v6.1 or newer. Only components shipped with ESP-IDF are used.

idf_component_register(
  SRC_DIRS     src
               src/comdrivers
               src/devdrivers
               src/dispdrivers
               src/emudevs
               src/network
               src/scripting
               src/touch
  INCLUDE_DIRS src
               src/fonts
               src/images
               src/comdrivers
               src/devdrivers
               src/dispdrivers
               src/emudevs
               src/network
               src/scripting
               src/touch
  REQUIRES     esp_driver_gpio
               esp_driver_spi
               esp_driver_i2c
               esp_driver_uart
               esp_driver_sdspi
               esp_driver_sdmmc
               esp_driver_sdm
               esp_driver_i2s
               esp_driver_ledc
               esp_lcd
               esp_driver_dac
               esp_adc
               esp_timer
               esp_wifi
               esp_netif
               esp_event
               esp_http_client
               mbedtls
               lwip
               fatfs
               spiffs
               sdmmc
               vfs
               nvs_flash
               spi_flash
               ulp
               soc
               hal
  PRIV_REQUIRES esp_mm esp_psram esp_hw_support esp_rom efuse bt esp_driver_usb_serial_jtag
)

# -fno-strict-aliasing: the library reinterprets pixel and buffer data through pointers of different types
target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -fno-strict-aliasing)

# CPU emulators: the instruction dispatch is a big switch statement. ESP-IDF builds with -fno-jump-tables (tables
# are read-only data in flash, not usable by code running with the cache disabled): without the table every opcode
# goes through a chain of comparisons
set_source_files_properties(src/emudevs/i8086.cpp src/emudevs/i80286.cpp src/emudevs/i8087.cpp src/emudevs/MOS6502.cpp
                            PROPERTIES COMPILE_OPTIONS "-fjump-tables;-ftree-switch-conversion;-fno-bit-tests")

# defect of the C library of ESP-IDF 6.1.1, corrected in src/stdiofix.cpp: one byte written out of the buffer of a file by
# fprintf() / fputc() after a fwrite() that filled it (-u: the function is found whatever the order of the libraries)
if(CONFIG_LIBC_PICOLIBC)
  target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=__bufio_put" "-u __wrap___bufio_put")
endif()
