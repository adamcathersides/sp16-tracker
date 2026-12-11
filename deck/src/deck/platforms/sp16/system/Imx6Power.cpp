// The unit's power (see Imx6Power.h).
#include "deck/platforms/sp16/system/Imx6Power.h"

#include "deck/platforms/sp16/display/Imx6Display.h"
#include "deck/platforms/sp16/io/PanelLink.h"

namespace deck::platform::imx6
{
void Imx6Power::muteOutputs(bool on) noexcept
{
    if (panel_ != nullptr)
        panel_->hardMute(on);
}

void Imx6Power::setScreenDimmed(bool on)
{
    if (display_ != nullptr)
        display_->setDimmed(on);
}
} // namespace deck::platform::imx6
