#include "hal/App.h"

#include <utility>

namespace hal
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
} // namespace hal
