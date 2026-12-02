// DIN MIDI on a UART (a MIDI HAT or an opto-coupler on GPIO 14/15): the serial line at 31,250 baud, 8N1, raw, as a
// hal::MidiPort. The Pi 5's PL011 UART takes the rate as a custom speed (termios2 BOTHER). id "uart:<device>".
//
//   midi_uart=/dev/ttyAMA0[,/dev/ttyAMA1 …]   the UARTs to offer (enable them with dtoverlay=uart0 … in config.txt
//                                             and keep the serial console off them)
#pragma once

#include "deck/base/Result.h"
#include "deck/hal/Midi.h"

#include <memory>
#include <string>

namespace deck::platform::pi5
{
inline constexpr int kDinBaud = 31250;

hal::MidiPortInfo uartMidiInfo(const std::string& device);

// Opens `device` at 31,250 baud. Fails when the device is missing or refuses the rate.
base::Result<std::unique_ptr<hal::MidiPort>> openUartMidi(const std::string& device, int baud = kDinBaud);
} // namespace deck::platform::pi5
