// sp16-tracker's additions to Mbed TLS's default configuration (MBEDTLS_USER_CONFIG_FILE, read after
// include/mbedtls/mbedtls_config.h). Used by the web display's browser audio (WebRTC: libdatachannel's DTLS).
#pragma once

// libdatachannel's Mbed TLS backend needs the DTLS-SRTP extension (it does not build without it).
#define MBEDTLS_SSL_DTLS_SRTP

// The SP-16's kernel (3.0) has no getrandom(): Mbed TLS then falls back to /dev/random, which blocks there for
// seconds (≈ 8 bytes per 0.5 s; a connection took ≈ 44 s). /dev/urandom does not block.
#undef MBEDTLS_PLATFORM_DEV_RANDOM
#define MBEDTLS_PLATFORM_DEV_RANDOM "/dev/urandom"
