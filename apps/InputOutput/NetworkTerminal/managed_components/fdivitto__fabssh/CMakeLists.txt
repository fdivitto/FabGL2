# FabSSH - ESP-IDF component
#
# Requires ESP-IDF v6.1 or newer. Only components shipped with ESP-IDF are used.

idf_component_register(
  SRCS          src/ed25519.cpp
                src/sshchannel.cpp
                src/sshcrypto.cpp
                src/sshkeys.cpp
                src/sshknownhosts.cpp
                src/sshsession.cpp
                src/sshtransport.cpp
  INCLUDE_DIRS  src
  REQUIRES      mbedtls
  PRIV_REQUIRES lwip
                esp_netif
                nvs_flash
)

target_compile_options(${COMPONENT_LIB} PRIVATE -O2)
