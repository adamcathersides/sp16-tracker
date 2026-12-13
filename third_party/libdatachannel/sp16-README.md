# libdatachannel (vendored)

libdatachannel v0.24.9 (MPL-2.0, LICENSE) from https://github.com/paullouisageneau/libdatachannel, with the
dependencies data channels need: deps/libjuice (ICE, MPL-2.0), deps/usrsctp (SCTP, BSD-3-Clause, LICENSE.md),
deps/plog (logging, MIT). Removed: examples, tests, docs, media (libsrtp), the JSON library, the build files of other
build systems. Unchanged otherwise. TLS: ../mbedtls (Mbed TLS 3.6.8).

Used by the web display's browser audio (src/app/web/WebRtcAudio.*; docs/tracker/WEBRTC.md). Built through its own
CMake from the top-level CMakeLists.txt (APP_WEBRTC), data channels only, without its WebSocket server.
