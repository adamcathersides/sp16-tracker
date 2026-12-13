# Mbed TLS 3.6.8 LTS (Apache-2.0 OR GPL-2.0-or-later, LICENSE), from the release tarball mbedtls-3.6.8.tar.bz2
# (sha256 bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b): include/ and library/ only (the release
# carries the generated sources). The DTLS of the web display's browser audio (libdatachannel, ../libdatachannel).
# Our settings: sp16/sp16_mbedtls_config.h. Built with our own target, as zlib (its CMake needs the test framework).
file(GLOB APP_MBEDTLS_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/library/*.c)
add_library(app_mbedtls STATIC ${APP_MBEDTLS_SOURCES})
target_include_directories(app_mbedtls SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include ${CMAKE_CURRENT_SOURCE_DIR}/sp16
                           PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/library)
target_compile_definitions(app_mbedtls PUBLIC "MBEDTLS_USER_CONFIG_FILE=\"sp16_mbedtls_config.h\"")
target_compile_options(app_mbedtls PRIVATE -w)
set_target_properties(app_mbedtls PROPERTIES POSITION_INDEPENDENT_CODE ON)
