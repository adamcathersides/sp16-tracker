// The UTILITY list (SettingsList.cpp): what tests reach of it. The list remembers the focused row of every page per
// host (UID-879: BACK from a sub-page lands on the row that opened it), process-wide as v1 did.
#pragma once

namespace gui::screens::utility
{
// Forgets the remembered rows of every page (a test starts from row 1; a new shell may reuse an old one's address).
void forgetUtilityFocus() noexcept;
} // namespace gui::screens::utility
