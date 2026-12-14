// What LOAD PLUGIN lists (popup instrument.plugin; freesp16 PR #16's SELECT PLUGIN list, plan §10.2): the usable CLAP
// instruments the scan found. The scanner lives below the GUI (app/PluginHost), so the app keeps this view
// ("plugin.select") current; asking for it starts the first scan. Null: no plug-in host (plugins=0, tests).
//
// A choice is the command "trk.insPlugin": a = the pool instrument, b = the index into `plugins`. One undo step.
#pragma once

#include <span>
#include <string_view>

namespace gui::popups
{
struct PluginChoice
{
    std::string_view id, name, vendor;
};

struct PluginSelectView
{
    std::span<const PluginChoice> plugins; // usable instruments, A→Z by name
    bool scanning = false;                 // the scan is still running: the list may grow
    std::string_view folder;               // where to put .clap files ("<shared>/Plugins")
};
} // namespace gui::popups
