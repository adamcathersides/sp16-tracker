// What the CLAP test fixture (EffectFixture.cpp) saw its host do. A test opens the fixture library itself, which keeps
// the library and these counts loaded for the whole test, and reads them through `clap_fixture_probe()`. The counts
// only grow; the live ones (instances, processing, heldKeys) return to their earlier value once the host is done.
#pragma once

#include <thread>

struct ClapFixtureProbe
{
    int inits = 0;
    int deinits = 0;
    int refusedInits = 0;             // init again before deinit: refused, as a library built before CLAP 1.2 may
    int deinitsWithLiveInstances = 0; // deinit while plug-ins of the library still exist
    int strayDeinits = 0;             // deinit with no init before it
    int instances = 0;                // created and not yet destroyed
    int processing = 0;               // instances between start_processing and stop_processing
    int starts = 0;
    int stops = 0;
    int outOfTurn = 0;         // start/stop_processing or process() called in a state CLAP forbids it in
    bool refuseStarts = false; // set by a test: start_processing fails (a plug-in that cannot process now)
    std::thread::id startThread{};
    std::thread::id stopThread{};
    int processCalls = 0;
    // The last process() call's transport as a plug-in that follows its flags reads it (0 when not declared).
    double tempo = 0.0;
    int tsigNum = 0;
    int tsigDenom = 0;
    bool playing = false;
    int activeFlushes = 0; // params.flush on an active instance (CLAP: only the audio thread's call)
    std::thread::id activeFlushThread{};
    int heldKeys = 0;           // instrument keys a NOTE_ON holds until their NOTE_OFF or a choke
    int noteOns = 0;            // NOTE_ON events an instrument received
    int chokes = 0;             // NOTE_CHOKE events an instrument received
    const void* host = nullptr; // the newest instance's clap_host_t, for `clap_fixture_request_flush()`
};
