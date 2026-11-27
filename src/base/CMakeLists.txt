# base: types, limits, real-time primitives, threads, time, SIMD, log — and base/os, the only OS boundary.
set(BASE_OS_SOURCES)
if(APP_OS STREQUAL "linux")
    file(GLOB BASE_OS_SOURCES CONFIGURE_DEPENDS os/posix/*.cpp os/linux/*.cpp)
endif()

app_module(base
    SOURCES
        Log.cpp
        rt/RealtimeContract.cpp
        threads/ThreadMap.cpp
        threads/Spawn.cpp
        ${BASE_OS_SOURCES}
    LIBS Threads::Threads ${CMAKE_DL_LIBS})
if(APP_PLATFORM STREQUAL "imx6")
    target_link_libraries(app_base PUBLIC rt) # glibc 2.13: clock_gettime lives in librt
endif()
