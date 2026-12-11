# deck::base: types, real-time primitives, threads, time, SIMD, log, WAV writing — and the OS boundary (headers in
# src/deck/os, sources in src/deck/os/<os>), also reachable as deck::os. The two are one library: the OS boundary uses
# base's Result and Compiler.h, base's threads and log use the OS boundary.
set(DECK_OS_SOURCES)
if(DECK_OS STREQUAL "linux")
    file(GLOB DECK_OS_SOURCES CONFIGURE_DEPENDS ${deck_SOURCE_DIR}/src/deck/os/posix/*.cpp
                                                ${deck_SOURCE_DIR}/src/deck/os/linux/*.cpp)
endif()

deck_module(base
    SOURCES
        Log.cpp
        Sha256.cpp
        audio/WavWriter.cpp
        rt/RealtimeContract.cpp
        threads/Role.cpp
        threads/ThreadMap.cpp
        threads/Spawn.cpp
        ${DECK_OS_SOURCES}
    LIBS Threads::Threads ${CMAKE_DL_LIBS})
if(DECK_OS STREQUAL "linux")
    # glibc < 2.17 (the unit's 2.13): clock_gettime and clock_nanosleep live in librt. Newer glibc keeps an empty
    # librt for compatibility, and --as-needed drops it there.
    target_link_libraries(deck_base PUBLIC rt)
endif()
add_library(deck::os ALIAS deck_base)
