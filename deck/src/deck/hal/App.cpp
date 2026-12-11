#include "deck/hal/App.h"

#include <utility>

namespace deck::hal
{
namespace
{
AppIdentity& current()
{
    static AppIdentity app {"app", "App"};
    return app;
}
} // namespace

void setAppIdentity(AppIdentity app)
{
    current() = std::move(app);
}

const AppIdentity& appIdentity() noexcept
{
    return current();
}
} // namespace deck::hal
