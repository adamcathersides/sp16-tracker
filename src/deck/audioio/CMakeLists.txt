# deck::audioio: an app's audio devices as one clock domain. The master device paces the app's callback; secondary
# devices (USB interfaces, other cards) join it through bridges (rings, a drift controller, an ASRC) that convert only
# what the app routes. Devices are hal::AudioSystem's; channels are the app's logical channels, routed per device by
# the app's patch. No OS code; the bridges' period work is real-time.
deck_module(audioio
    SOURCES
        Asrc.cpp
        Endpoint.cpp
        DeviceManager.cpp
        MasterRateConverter.cpp
        AudioIo.cpp
        bridge/DriftController.cpp
        bridge/SecondaryBridge.cpp
    DEPS deck::hal deck::base)
