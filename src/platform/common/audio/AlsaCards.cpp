#include "platform/common/audio/AlsaCards.h"

#include <cstdlib>
#include <fstream>
#include <iterator>

namespace platform::common
{
namespace
{
std::string_view trim(std::string_view s)
{
    while (! s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r'))
        s.remove_prefix(1);
    while (! s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r'))
        s.remove_suffix(1);
    return s;
}
} // namespace

std::vector<AlsaCard> parseAlsaCards(std::string_view text)
{
    std::vector<AlsaCard> cards;
    while (! text.empty())
    {
        const auto eol = text.find('\n');
        const std::string_view line = text.substr(0, eol);
        text = eol == std::string_view::npos ? std::string_view() : text.substr(eol + 1);
        // "<index> [<id>]: <driver> - <name>"; the second line of a card starts with its long name, not a digit.
        const auto open = line.find('['), close = line.find(']');
        if (open == std::string_view::npos || close == std::string_view::npos || close < open)
            continue;
        const auto head = trim(line.substr(0, open));
        if (head.empty() || head.find_first_not_of("0123456789") != std::string_view::npos)
            continue;
        const auto colon = line.find(':', close);
        if (colon == std::string_view::npos)
            continue;
        AlsaCard card;
        card.index = std::atoi(std::string(head).c_str());
        card.id = std::string(trim(line.substr(open + 1, close - open - 1)));
        const auto rest = trim(line.substr(colon + 1));
        const auto dash = rest.find(" - ");
        card.driver = std::string(trim(dash == std::string_view::npos ? rest : rest.substr(0, dash)));
        card.name = std::string(dash == std::string_view::npos ? std::string_view() : trim(rest.substr(dash + 3)));
        if (! card.id.empty())
            cards.push_back(std::move(card));
    }
    return cards;
}

std::string findUsbAudioDevice(std::string_view text, std::string* cardName)
{
    for (const auto& card : parseAlsaCards(text))
        if (card.usbAudio())
        {
            if (cardName != nullptr)
                *cardName = card.name;
            return "hw:" + card.id + ",0";
        }
    return {};
}

std::string findUsbAudioDevice(std::string* cardName)
{
    std::ifstream in("/proc/asound/cards");
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return findUsbAudioDevice(text, cardName);
}
} // namespace platform::common
