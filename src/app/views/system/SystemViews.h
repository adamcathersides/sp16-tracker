// The System area's parts in app/views/system/ (registered by app/views/SystemArea.cpp).
#pragma once

namespace app
{
class UiRouter;
struct AppContext;

// UTILITY › CONTROLLERS (Controllers.cpp): the view "utility.controllers", the controllers.* commands.
void registerControllerPages(UiRouter&, AppContext&);
// UTILITY's CONTROLLERS row: connected controllers, −1 = no controller layer.
int controllerCount(const AppContext&);
} // namespace app
