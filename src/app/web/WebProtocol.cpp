#include "app/web/WebProtocol.h"

#include "deck/boards/sp16/Controls.h"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace app::web
{
namespace
{
std::uint32_t rotl(std::uint32_t v, int n) noexcept { return (v << n) | (v >> (32 - n)); }

void put8(std::vector<std::uint8_t>& o, std::uint8_t v) { o.push_back(v); }
void put16(std::vector<std::uint8_t>& o, std::uint16_t v)
{
    o.push_back(static_cast<std::uint8_t>(v));
    o.push_back(static_cast<std::uint8_t>(v >> 8));
}
void put32(std::vector<std::uint8_t>& o, std::uint32_t v)
{
    for (int i = 0; i < 4; ++i)
        o.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
void putF(std::vector<std::uint8_t>& o, float f)
{
    std::uint32_t v = 0;
    std::memcpy(&v, &f, sizeof v);
    put32(o, v);
}

std::string lower(std::string_view s)
{
    std::string r(s);
    std::transform(r.begin(), r.end(), r.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return r;
}

std::string_view trim(std::string_view s)
{
    while (! s.empty() && (s.front() == ' ' || s.front() == '\t'))
        s.remove_prefix(1);
    while (! s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r'))
        s.remove_suffix(1);
    return s;
}
} // namespace

std::array<std::uint8_t, 20> sha1(std::string_view data)
{
    std::uint32_t h[5] = {0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u};
    std::vector<std::uint8_t> m(data.begin(), data.end());
    const std::uint64_t bits = static_cast<std::uint64_t>(data.size()) * 8;
    m.push_back(0x80);
    while (m.size() % 64 != 56)
        m.push_back(0);
    for (int i = 7; i >= 0; --i)
        m.push_back(static_cast<std::uint8_t>(bits >> (8 * i)));
    for (std::size_t block = 0; block < m.size(); block += 64)
    {
        std::uint32_t w[80];
        for (int i = 0; i < 16; ++i) // lint-ok: SHA-1 message schedule (16 words)
            w[i] = (std::uint32_t {m[block + 4 * i]} << 24) | (std::uint32_t {m[block + 4 * i + 1]} << 16) |
                   (std::uint32_t {m[block + 4 * i + 2]} << 8) | std::uint32_t {m[block + 4 * i + 3]};
        for (int i = 16; i < 80; ++i)
            w[i] = rotl(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; ++i)
        {
            std::uint32_t f = 0, k = 0;
            if (i < 20)
                f = (b & c) | (~b & d), k = 0x5A827999u;
            else if (i < 40)
                f = b ^ c ^ d, k = 0x6ED9EBA1u;
            else if (i < 60)
                f = (b & c) | (b & d) | (c & d), k = 0x8F1BBCDCu;
            else
                f = b ^ c ^ d, k = 0xCA62C1D6u;
            const std::uint32_t t = rotl(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = rotl(b, 30);
            b = a;
            a = t;
        }
        h[0] += a;
        h[1] += b;
        h[2] += c;
        h[3] += d;
        h[4] += e;
    }
    std::array<std::uint8_t, 20> out {};
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 4; ++j)
            out[static_cast<std::size_t>(4 * i + j)] = static_cast<std::uint8_t>(h[i] >> (24 - 8 * j));
    return out;
}

std::string base64(const std::uint8_t* d, std::size_t n)
{
    static constexpr char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (std::size_t i = 0; i < n; i += 3)
    {
        const std::uint32_t v = (std::uint32_t {d[i]} << 16) | (i + 1 < n ? std::uint32_t {d[i + 1]} << 8 : 0u) |
                                (i + 2 < n ? std::uint32_t {d[i + 2]} : 0u);
        out += kAlphabet[(v >> 18) & 63];
        out += kAlphabet[(v >> 12) & 63];
        out += i + 1 < n ? kAlphabet[(v >> 6) & 63] : '=';
        out += i + 2 < n ? kAlphabet[v & 63] : '=';
    }
    return out;
}

std::string acceptKey(std::string_view clientKey)
{
    const auto digest = sha1(std::string(clientKey) + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
    return base64(digest.data(), digest.size());
}

std::optional<Request> parseRequest(std::string_view head)
{
    const auto lineEnd = head.find("\r\n");
    if (lineEnd == std::string_view::npos)
        return std::nullopt;
    const std::string_view first = head.substr(0, lineEnd);
    const auto sp1 = first.find(' ');
    const auto sp2 = sp1 == std::string_view::npos ? sp1 : first.find(' ', sp1 + 1);
    if (sp2 == std::string_view::npos)
        return std::nullopt;
    Request r;
    r.method = std::string(first.substr(0, sp1));
    r.path = std::string(first.substr(sp1 + 1, sp2 - sp1 - 1));
    if (const auto q = r.path.find('?'); q != std::string::npos) // the page's options (?listen=1): not the path
        r.path.resize(q);
    std::size_t at = lineEnd + 2;
    while (at < head.size())
    {
        const auto end = head.find("\r\n", at);
        if (end == std::string_view::npos || end == at)
            break;
        const std::string_view line = head.substr(at, end - at);
        at = end + 2;
        const auto colon = line.find(':');
        if (colon == std::string_view::npos)
            continue;
        const std::string name = lower(trim(line.substr(0, colon)));
        const std::string_view value = trim(line.substr(colon + 1));
        if (name == "upgrade")
            r.upgrade = lower(value);
        else if (name == "sec-websocket-key")
            r.websocketKey = std::string(value);
    }
    return r;
}

std::string httpResponse(int status, std::string_view reason, std::string_view contentType, std::string_view body)
{
    std::string r = "HTTP/1.1 " + std::to_string(status) + " " + std::string(reason) + "\r\n";
    r += "Content-Type: " + std::string(contentType) + "\r\n";
    r += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    r += "Cache-Control: no-store\r\nConnection: close\r\n\r\n";
    r += body;
    return r;
}

std::string upgradeResponse(std::string_view clientKey)
{
    return "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " +
           acceptKey(clientKey) + "\r\n\r\n";
}

std::vector<std::uint8_t> frameHeader(std::uint8_t opcode, std::size_t n)
{
    std::vector<std::uint8_t> h;
    h.push_back(static_cast<std::uint8_t>(0x80 | (opcode & 0x0F))); // lint-ok: the WebSocket opcode nibble
    if (n < 126)
        h.push_back(static_cast<std::uint8_t>(n));
    else if (n <= 0xFFFF)
    {
        h.push_back(126);
        h.push_back(static_cast<std::uint8_t>(n >> 8));
        h.push_back(static_cast<std::uint8_t>(n));
    }
    else
    {
        h.push_back(127);
        for (int i = 7; i >= 0; --i)
            h.push_back(static_cast<std::uint8_t>(static_cast<std::uint64_t>(n) >> (8 * i)));
    }
    return h;
}

long readClientFrame(const std::uint8_t* in, std::size_t size, std::uint8_t& opcode, std::vector<std::uint8_t>& payload)
{
    if (size < 2)
        return 0;
    const bool masked = (in[1] & 0x80) != 0;
    if (! masked)
        return -1; // RFC 6455 5.1: a client's frames are always masked
    std::uint64_t n = in[1] & 0x7F;
    std::size_t at = 2;
    if (n == 126)
    {
        if (size < 4)
            return 0;
        n = (std::uint64_t {in[2]} << 8) | in[3];
        at = 4;
    }
    else if (n == 127)
    {
        if (size < 10)
            return 0;
        n = 0;
        for (int i = 0; i < 8; ++i)
            n = (n << 8) | in[2 + i];
        at = 10;
    }
    if (n > (1u << 20))
        return -1; // nothing a client sends here is that big
    if (size < at + 4 + n)
        return 0;
    const std::uint8_t* mask = in + at;
    at += 4;
    payload.resize(static_cast<std::size_t>(n));
    for (std::size_t i = 0; i < n; ++i)
        payload[i] = static_cast<std::uint8_t>(in[at + i] ^ mask[i % 4]);
    opcode = in[0] & 0x0F; // lint-ok: the WebSocket opcode nibble
    return static_cast<long>(at + n);
}

void encodeFrame(const deck::render::DrawList& list, int canvasW, int canvasH, std::vector<std::uint8_t>& out,
                 std::int64_t heardFrame)
{
    using Op = deck::render::DrawCmd::Op;
    out.clear();
    const auto cmds = list.commands();
    out.reserve(kFrameHeaderBytes + cmds.size() * 40);
    put8(out, 'F');
    put8(out, 2);
    put16(out, static_cast<std::uint16_t>(canvasW));
    put16(out, static_cast<std::uint16_t>(canvasH));
    put32(out, static_cast<std::uint32_t>(cmds.size()));
    put32(out, static_cast<std::uint32_t>(static_cast<std::uint64_t>(heardFrame) & 0xFFFFFFFFu));
    put32(out, static_cast<std::uint32_t>(static_cast<std::uint64_t>(heardFrame) >> 32));
    for (const auto& c : cmds)
    {
        const bool image = c.op == Op::Image;
        put8(out, image ? static_cast<std::uint8_t>(Op::Fill) : static_cast<std::uint8_t>(c.op));
        put8(out, static_cast<std::uint8_t>(c.align));
        put8(out, static_cast<std::uint8_t>(c.style));
        put8(out, 0);
        putF(out, c.rect.x);
        putF(out, c.rect.y);
        putF(out, c.rect.w);
        putF(out, c.rect.h);
        putF(out, c.radius);
        putF(out, c.strokeWidth);
        put32(out, image ? 0xFF3A3A3Au : c.argb);
        const std::string_view text = c.op == Op::Text ? list.textOf(c) : std::string_view();
        const auto n = static_cast<std::uint16_t>(std::min<std::size_t>(text.size(), 0xFFFF));
        put16(out, n);
        out.insert(out.end(), text.begin(), text.begin() + n);
    }
}
namespace
{
bool number(std::string_view& rest, int& out)
{
    while (! rest.empty() && rest.front() == ' ')
        rest.remove_prefix(1);
    if (rest.empty())
        return false;
    bool neg = false;
    if (rest.front() == '-' || rest.front() == '+')
    {
        neg = rest.front() == '-';
        rest.remove_prefix(1);
    }
    long v = 0;
    std::size_t i = 0;
    for (; i < rest.size() && rest[i] >= '0' && rest[i] <= '9' && i < 7; ++i)
        v = v * 10 + (rest[i] - '0');
    if (i == 0)
        return false;
    rest.remove_prefix(i);
    out = static_cast<int>(neg ? -v : v);
    return true;
}
std::string_view word(std::string_view& rest)
{
    while (! rest.empty() && rest.front() == ' ')
        rest.remove_prefix(1);
    const auto end = rest.find(' ');
    const auto w = rest.substr(0, end);
    rest.remove_prefix(end == std::string_view::npos ? rest.size() : end);
    return w;
}
} // namespace

bool parseInput(std::string_view line, WebInput& out)
{
    while (! line.empty() && (line.back() == '\n' || line.back() == '\r' || line.back() == ' '))
        line.remove_suffix(1);
    if (line == "x")
    {
        out = {};
        out.kind = WebInput::Kind::ReleaseKeys;
        return true;
    }
    if (line.size() < 3 || line[1] != ' ')
        return false;
    const char op = line[0];
    if (op == 'k')
    {
        std::string_view r = line.substr(2);
        int code = 0, mods = 0, down = 0, repeat = 0;
        if (! number(r, code) || ! number(r, mods) || ! number(r, down) || ! number(r, repeat) || code < 0 || code > 0x1FFFFF)
            return false;
        out = {};
        out.kind = WebInput::Kind::Key;
        out.code = code;
        out.mods = static_cast<unsigned>(std::clamp(mods, 0, 15)); // Shift 1, Ctrl 2, Alt 4, Cmd 8
        out.down = down != 0;
        out.repeat = repeat != 0;
        return true;
    }
    std::string_view rest = line.substr(2);
    out = {};
    if (op == 'd' || op == 'm' || op == 'u')
    {
        int x = 0, y = 0;
        if (! number(rest, x) || ! number(rest, y))
            return false;
        out.kind = WebInput::Kind::Touch;
        out.touch = op;
        out.x = std::clamp(x, 0, 4095);
        out.y = std::clamp(y, 0, 4095);
        return true;
    }
    const auto name = word(rest);
    const auto c = deck::sp16::controlFromName(name);
    if (! c || name.empty())
        return false;
    int value = 0;
    using K = hal::ControlEvent::Kind;
    out.kind = WebInput::Kind::Control;
    out.control.control = *c;
    out.control.source = hal::kSourceVirtual;
    switch (op)
    {
    case 'p':
        out.control.kind = K::Press;
        if (number(rest, value))
            out.control.value = static_cast<std::int16_t>(std::clamp(value, 0, 127));
        return true;
    case 'r': out.control.kind = K::Release; return true;
    case 't':
        if (! number(rest, value))
            return false;
        out.control.kind = K::Turn;
        out.control.value = static_cast<std::int16_t>(std::clamp(value, -64, 64));
        return value != 0;
    case 'v':
        if (! number(rest, value))
            return false;
        out.control.kind = K::Value;
        out.control.value = static_cast<std::int16_t>(std::clamp(value, 0, 1023));
        return true;
    default: return false;
    }
}
void encodeAudio(std::uint32_t sequence, std::int64_t engineFrame, const float* left, const float* right, int frames,
                 std::vector<std::uint8_t>& out)
{
    out.clear();
    out.reserve(kAudioHeaderBytes + static_cast<std::size_t>(frames) * 4);
    put8(out, 'A');
    put8(out, 1);
    put16(out, static_cast<std::uint16_t>(frames));
    put32(out, sequence);
    put32(out, static_cast<std::uint32_t>(static_cast<std::uint64_t>(engineFrame) & 0xFFFFFFFFu));
    put32(out, static_cast<std::uint32_t>(static_cast<std::uint64_t>(engineFrame) >> 32));
    const auto s16 = [](float x) noexcept {
        x = x > 1.0f ? 1.0f : x < -1.0f ? -1.0f : x;
        const float v = x * 32767.0f;
        return static_cast<std::uint16_t>(static_cast<std::int16_t>(v < 0.0f ? v - 0.5f : v + 0.5f));
    };
    for (int i = 0; i < frames; ++i)
    {
        put16(out, s16(left[i]));
        put16(out, s16(right[i]));
    }
}

bool decodeAudio(const std::uint8_t* d, std::size_t size, AudioMessage& out) noexcept
{
    if (size < kAudioHeaderBytes || d[0] != 'A' || d[1] != 1)
        return false;
    const auto u32 = [d](std::size_t at) noexcept {
        return static_cast<std::uint32_t>(d[at]) | static_cast<std::uint32_t>(d[at + 1]) << 8 |
               static_cast<std::uint32_t>(d[at + 2]) << 16 | static_cast<std::uint32_t>(d[at + 3]) << 24;
    };
    out.frames = d[2] | d[3] << 8;
    if (size != kAudioHeaderBytes + static_cast<std::size_t>(out.frames) * 4)
        return false;
    out.sequence = u32(4);
    out.engineFrame = static_cast<std::int64_t>(static_cast<std::uint64_t>(u32(8)) | static_cast<std::uint64_t>(u32(12)) << 32);
    out.pcm = d + kAudioHeaderBytes;
    return true;
}
} // namespace app::web
