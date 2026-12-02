// The boot menu's standby handoff (see StandbyHandoff.h).
#include "deck/bootmenu/StandbyHandoff.h"

#include "deck/base/Log.h"

#include <filesystem>
#include <fstream>
#include <utility>

namespace deck::bootmenu
{
StandbyHandoff::StandbyHandoff(std::string receipt)
    : receipt_(std::move(receipt)), offered_(! receipt_.empty() && std::filesystem::path(receipt_).is_absolute())
{
}

base::Result<void> StandbyHandoff::prepare(const Persist& persist)
{
    ready_ = false;
    if (! offered_) // nothing would release the stick before the power goes
        return base::Result<void>::failure("Update Boot menu to enable safe power-off",
                                           std::string(kVariable) + " not set by the launcher");
    if (persist)
        if (auto r = persist(); ! r)
            return r;
    {
        std::ofstream out(receipt_, std::ios::binary | std::ios::trunc); // an empty file: its existence is the message
        ready_ = out.is_open() && out.flush();
    }
    if (! ready_)
        return base::Result<void>::failure("Could not send the power-off request to Boot menu", receipt_);
    DECK_LOG_INFO("bootmenu", "standby: everything written and checked; the boot menu switches the unit off (%s)",
                 receipt_.c_str());
    return {};
}
} // namespace deck::bootmenu
