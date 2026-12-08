#include "gui/core/Navigator.h"

namespace gui
{
Navigator::Navigator(const ScreenRegistry& screens) : screens_(screens)
{
    setCurrent(resolve(kRoot), 0);
}

void Navigator::setRootAlias(std::string_view id) noexcept
{
    if (id == rootAlias_)
        return;
    rootAlias_ = id;
    if (current_ != nullptr)
        setCurrent(current_, direction_); // the breadcrumb follows
}

const ScreenSpec* Navigator::navResolve(std::string_view id) const noexcept
{
    if (id == kRoot && ! rootAlias_.empty())
        if (const auto* alias = resolve(rootAlias_))
            return alias;
    return resolve(id);
}

const ScreenSpec* Navigator::parentOf(const ScreenSpec& s) const noexcept
{
    if (s.parent.empty() || (! rootAlias_.empty() && s.id == rootAlias_))
        return nullptr;
    if (const auto o = openerOf(s.id); ! o.empty()) // fork: the screen that opened it
        if (const auto* p = navResolve(o); p != nullptr && p != &s)
            return p;
    const auto* p = navResolve(s.parent);
    return p == &s ? nullptr : p;
}

void Navigator::setOpener(std::string_view id, std::string_view opener) noexcept
{
    for (std::size_t i = 0; i < openerCount_; ++i)
        if (openers_[i].id == id)
        {
            openers_[i].opener = opener;
            return;
        }
    if (openerCount_ < openers_.size())
        openers_[openerCount_++] = {id, opener};
}

std::string_view Navigator::openerOf(std::string_view id) const noexcept
{
    for (std::size_t i = 0; i < openerCount_; ++i)
        if (openers_[i].id == id)
            return openers_[i].opener;
    return {};
}

void Navigator::setCurrent(const ScreenSpec* s, int direction)
{
    if (s == nullptr)
        return;
    current_ = s;
    direction_ = direction;
    ++changes_;
    std::array<const ScreenSpec*, kMaxDepth> chain {};
    std::size_t n = 0;
    for (const ScreenSpec* c = s; c != nullptr && n < kMaxDepth; c = parentOf(*c))
        chain[n++] = c;
    depth_ = n;
    for (std::size_t i = 0; i < n; ++i)
    {
        titles_[i] = chain[n - 1 - i]->title;
        ids_[i] = chain[n - 1 - i]->id;
    }
}

bool Navigator::open(std::string_view id)
{
    if (const auto* s = navResolve(id))
    {
        if (s == current_)
            return true;
        int dir = 0;
        for (const ScreenSpec* c = s; c != nullptr; c = parentOf(*c))
            if (c == current_)
            {
                dir = 1;
                break;
            }
        // Fork (P4): a deep page (its parent is not home) opened from outside its chain remembers who opened it.
        const bool top = s->parent.empty() || s->parent == kRoot || (! rootAlias_.empty() && s->parent == rootAlias_);
        if (dir == 0 && current_ != nullptr && ! top)
            setOpener(s->id, current_->id);
        if (presenter_ != nullptr)
            presenter_->dismissAll();
        setCurrent(s, dir);
        return true;
    }
    return presenter_ != nullptr && presenter_->present(id);
}

void Navigator::back()
{
    if (presenter_ != nullptr && presenter_->popupOpen())
    {
        presenter_->dismissTop();
        return;
    }
    const auto* parent = current_ != nullptr ? parentOf(*current_) : nullptr;
    if (parent == nullptr)
        return; // HOME (or the tracker standing in for it) is the base of every screen
    setCurrent(parent, -1);
}

void Navigator::home()
{
    if (presenter_ != nullptr)
        presenter_->dismissAll();
    if (const auto* root = navResolve(kRoot); root != nullptr && root != current_)
        setCurrent(root, 0);
}

const ScreenSpec& Navigator::current() const
{
    static const ScreenSpec empty {.id = {},
                                   .title = {},
                                   .parent = {},
                                   .body = BodyTemplate::Full,
                                   .contextBar = ContextBarKind::Menu,
                                   .rail = {},
                                   .bodyComponent = {},
                                   .strip = {}};
    return current_ != nullptr ? *current_ : empty;
}

int Navigator::focusOf(std::string_view id) const noexcept
{
    for (std::size_t i = 0; i < memoryCount_; ++i)
        if (memory_[i].id == id)
            return memory_[i].focus;
    return -1;
}

void Navigator::rememberFocus(int focus) noexcept
{
    if (current_ == nullptr)
        return;
    for (std::size_t i = 0; i < memoryCount_; ++i)
        if (memory_[i].id == current_->id)
        {
            memory_[i].focus = focus;
            return;
        }
    if (memoryCount_ < memory_.size())
        memory_[memoryCount_++] = {current_->id, focus};
}
} // namespace gui
