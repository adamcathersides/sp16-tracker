#include "platform/common/audio/AlsaCards.h"

#include <algorithm>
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

std::string_view nextLine(std::string_view& text)
{
    const auto eol = text.find('\n');
    const std::string_view line = text.substr(0, eol);
    text = eol == std::string_view::npos ? std::string_view() : text.substr(eol + 1);
    return line;
}

unsigned toUnsigned(std::string_view s)
{
    s = trim(s);
    unsigned v = 0;
    for (const char c : s)
    {
        if (c < '0' || c > '9')
            break;
        v = v * 10 + static_cast<unsigned>(c - '0');
    }
    return v;
}

std::string readText(const std::string& path)
{
    std::ifstream in(path);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
} // namespace

std::string AlsaCard::usbPath() const
{
    // "<vendor> <product> at usb-fsl-ehci.0-1.1, high speed"
    const auto at = longName.rfind(" at ");
    if (at == std::string::npos)
        return {};
    auto rest = std::string_view(longName).substr(at + 4);
    return std::string(trim(rest.substr(0, rest.find(','))));
}

std::vector<AlsaCard> parseAlsaCards(std::string_view text)
{
    std::vector<AlsaCard> cards;
    while (! text.empty())
    {
        const std::string_view line = nextLine(text);
        // "<index> [<id>]: <driver> - <name>"; the second line of a card starts with its long name, not a digit.
        const auto open = line.find('['), close = line.find(']');
        if (open == std::string_view::npos || close == std::string_view::npos || close < open)
        {
            if (! cards.empty() && cards.back().longName.empty() && ! trim(line).empty())
                cards.back().longName = std::string(trim(line));
            continue;
        }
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

bool UsbStreamInfo::has(unsigned rate) const noexcept
{
    if (continuous && rate >= minRate && rate <= maxRate)
        return true;
    return std::find(rates.begin(), rates.end(), rate) != rates.end();
}

UsbStream parseUsbStream(std::string_view text)
{
    UsbStream s;
    UsbStreamInfo* cur = nullptr;
    while (! text.empty())
    {
        const auto line = trim(nextLine(text));
        if (line == "Playback:")
            cur = &s.playback;
        else if (line == "Capture:")
            cur = &s.capture;
        else if (cur == nullptr)
            continue;
        else if (line.substr(0, 9) == "Channels:")
            cur->channels = std::max(cur->channels, toUnsigned(line.substr(9)));
        else if (line.substr(0, 7) == "Format:")
        {
            const std::string f(trim(line.substr(7)));
            if (std::find(cur->formats.begin(), cur->formats.end(), f) == cur->formats.end())
                cur->formats.push_back(f);
        }
        else if (line.substr(0, 6) == "Rates:")
        {
            auto rest = trim(line.substr(6));
            if (const auto dash = rest.find(" - "); dash != std::string_view::npos) // "8000 - 96000 (continuous)"
            {
                const unsigned lo = toUnsigned(rest.substr(0, dash)), hi = toUnsigned(rest.substr(dash + 3));
                cur->minRate = cur->continuous ? std::min(cur->minRate, lo) : lo;
                cur->maxRate = std::max(cur->maxRate, hi);
                cur->continuous = true;
                continue;
            }
            while (! rest.empty())
            {
                const auto comma = rest.find(',');
                if (const unsigned r = toUnsigned(rest.substr(0, comma)); r > 0
                    && std::find(cur->rates.begin(), cur->rates.end(), r) == cur->rates.end())
                    cur->rates.push_back(r);
                rest = comma == std::string_view::npos ? std::string_view() : trim(rest.substr(comma + 1));
            }
        }
    }
    return s;
}

std::vector<UsbAudioInterface> listUsbAudioInterfaces()
{
    return listUsbAudioInterfaces(readText("/proc/asound/cards"), readText);
}

int matchUsbAudioInterface(const std::vector<UsbAudioInterface>& list, std::string_view key, std::string_view path)
{
    int found = -1, matches = 0;
    for (std::size_t i = 0; i < list.size(); ++i)
        if (list[i].key() == key)
        {
            if (++matches == 1)
                found = static_cast<int>(i);
            if (! path.empty() && list[i].path == path)
                return static_cast<int>(i); // the tie-breaker: the same port as last time
        }
    return found;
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
    return findUsbAudioDevice(readText("/proc/asound/cards"), cardName);
}
} // namespace platform::common
