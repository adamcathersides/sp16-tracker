// freesp16's --help text (the settings themselves are deck::runtime's).
#include "app/Settings.h"

namespace app
{
const char* usage() noexcept
{
    return "usage: freesp16 [--config=<file>] [--<key>=<value>] ...\n"
           "  or FREESP16_<KEY>=<value> in the environment (the command line wins, then the environment, then the\n"
           "  config file)\n"
           "\n"
           "  audio_device=<id>     null | offline | file:<out.wav> | jack | a device id from --list_audio\n"
           "  audio_rate=<hz>       44100 (default)\n"
           "  audio_period=<frames> 256 (default)\n"
           "  audio_inputs=<n>      input channels to open (-1 = all; default: all on the unit, 0 on a desktop)\n"
           "  test_tone=<hz>        play a sine on MAIN instead of the engine (diagnostics)\n"
           "  run_seconds=<s>       quit after s seconds (smoke tests)\n"
           "  list_audio=1          print the audio devices and quit\n"
           "  list_midi=1           print the MIDI ports and quit\n"
           "  midi=0                no MIDI ports and no PRO DJ LINK\n"
           "  web_port=<port>       WEB DISPLAY: the screen in a browser at http://<address>:<port>/ (web_fps=15)\n"
           "  stream_port=<port>    NETWORK AUDIO: MAIN's RTP port (tracks on +2, +4, +6, +8; default 5004)\n"
           "  stream_frames=<n>     NETWORK AUDIO: frames per packet (default 48); stream_sap=0: no announcements\n"
           "  stream_to=<address>   NETWORK AUDIO on, to that computer (stream_tracks=1: MAIN + TRACKS)\n"
           "  plugins=0             no CLAP plug-ins (PLUGIN tracks stay silent)\n"
           "  console=1             developer console on standard input (type help)\n"
           "  render=soft|gles2     the renderer (default soft)\n"
           "  gui=0                 no GUI (a plain frame; the engine and the document still run)\n"
           "  splash=0              no logo at start-up (splash_ms=<ms>: how long it shows, default 1200)\n"
           "  screenshot=<file>     write the last GUI frame (PPM) at quit\n"
           "  resources=<dir>       where atlas/ is (default: next to or above the program)\n"
           "  realtime=off          no real-time scheduling\n"
           "  thread_map=<spec>     override thread placement (role:cores@prio,...)\n"
           "  dsp_threads=0|1       the engine's helper thread for half the busy tracks (default 1 on the unit)\n"
           "  log_level=debug|info|warn|error\n"
           "  resume=0              start with a new project instead of the last one\n"
           "  autosave=0            no autosave copies (System/autosave)\n"
           "  autosave_interval=<s> autosave after s seconds of unsaved changes (default 60)\n"
           "  document=0            no project at all (no files written)\n"
           "  sp16: dither=0, cpu_governor=<name>|keep, temp_dir=<dir>, backlight=/dev/backlight|<sysfs dir>|none\n"
           "  linux: jack=off, jack_library=<path>, jack_client=<name>, jack_connect=0, jack_midi=0\n"
           "  linux: display=none|x11|wayland (default wayland when WAYLAND_DISPLAY is set), window_scale=1|1.6\n"
           "  linux: network_interface=<name> (PRO DJ LINK), realtime=off, rtkit=0, logind=0, dbus_library=off\n"
           "  headless: display=offscreen, clock=virtual, data_root=<dir>\n";
}
} // namespace app
