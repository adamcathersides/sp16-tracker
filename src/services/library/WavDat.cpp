#include "services/library/WavDat.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <string_view>

namespace services::library
{
namespace
{
using R = ::base::Result<WavDat>;

constexpr std::size_t kMaxDepth = 4;      // nested nodes + nested arrays
constexpr std::size_t kMaxChildren = 256; // children, properties or array elements of one node / array
constexpr std::size_t kMaxString = 4096;  // names and string values

enum Marker : std::uint8_t
{
    kInt = 1,
    kTrue = 2,
    kFalse = 3,
    kDouble = 4,
    kString = 5,
    kInt64 = 6,
    kArray = 7,
    kBinary = 8,
    kUndefined = 9
};

// The few var types the sidecar's values use; everything else is checked and skipped.
struct Value
{
    enum class T : std::uint8_t { Other, Int, Int64, Double } t = T::Other;
    std::int64_t i = 0;
    double d = 0;
    bool isNumber() const noexcept { return t != T::Other; }
    double number() const noexcept { return t == T::Double ? d : static_cast<double>(i); }
};

class Reader
{
public:
    Reader(const std::byte* begin, const std::byte* end) : p_(begin), end_(end) {}

    bool atEnd() const noexcept { return p_ == end_; }
    std::size_t left() const noexcept { return static_cast<std::size_t>(end_ - p_); }

    bool u8(std::uint8_t& v)
    {
        if (p_ == end_)
            return false;
        v = static_cast<std::uint8_t>(*p_++);
        return true;
    }
    bool le(std::uint64_t& v, std::size_t n)
    {
        if (left() < n)
            return false;
        v = 0;
        for (std::size_t k = 0; k < n; ++k)
            v |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(p_[k])) << (8 * k);
        p_ += n;
        return true;
    }
    bool compressed(std::int64_t& v)
    {
        std::uint8_t head = 0;
        if (! u8(head))
            return false;
        const std::size_t n = head & 0x7f;
        std::uint64_t raw = 0;
        if (n > 4 || ! le(raw, n))
            return false;
        v = (head & 0x80) != 0 ? -static_cast<std::int64_t>(raw) : static_cast<std::int64_t>(raw);
        return true;
    }
    bool count(std::size_t& out, std::size_t minBytesEach)
    {
        std::int64_t v = 0;
        if (! compressed(v) || v < 0 || static_cast<std::uint64_t>(v) > kMaxChildren ||
            static_cast<std::uint64_t>(v) * minBytesEach > left())
            return false;
        out = static_cast<std::size_t>(v);
        return true;
    }
    bool cstr(std::string& out)
    {
        const std::size_t n = std::min(left(), kMaxString + 1);
        const auto* nul = std::find(p_, p_ + n, std::byte {0});
        if (nul == p_ + n)
            return false;
        out.assign(reinterpret_cast<const char*>(p_), static_cast<std::size_t>(nul - p_));
        p_ = nul + 1;
        return true;
    }
    bool skip(std::size_t n)
    {
        if (left() < n)
            return false;
        p_ += n;
        return true;
    }

    bool var(Value& v, std::size_t depth)
    {
        v = Value {};
        std::int64_t n = 0;
        if (! compressed(n) || n < 0 || static_cast<std::uint64_t>(n) > left())
            return false;
        if (n == 0)
            return true; // void
        std::uint8_t marker = 0;
        if (! u8(marker))
            return false;
        const auto payload = static_cast<std::size_t>(n - 1);
        std::uint64_t raw = 0;
        switch (marker)
        {
            case kInt:
                if (payload != 4 || ! le(raw, 4))
                    return false;
                v.t = Value::T::Int;
                v.i = static_cast<std::int32_t>(static_cast<std::uint32_t>(raw));
                return true;
            case kInt64:
                if (payload != 8 || ! le(raw, 8))
                    return false;
                v.t = Value::T::Int64;
                v.i = static_cast<std::int64_t>(raw);
                return true;
            case kDouble:
                if (payload != 8 || ! le(raw, 8))
                    return false;
                v.t = Value::T::Double;
                std::memcpy(&v.d, &raw, sizeof v.d);
                return true;
            case kTrue:
            case kFalse:
            case kUndefined: return payload == 0;
            case kString: return payload <= kMaxString + 1 && skip(payload);
            case kBinary: return skip(payload);
            case kArray:
            {
                if (depth + 1 > kMaxDepth)
                    return false;
                Reader sub(p_, p_ + payload);
                std::size_t items = 0;
                if (! sub.count(items, 1))
                    return false;
                Value ignored;
                for (std::size_t k = 0; k < items; ++k)
                    if (! sub.var(ignored, depth + 1))
                        return false;
                return sub.atEnd() && skip(payload);
            }
            default: return false;
        }
    }

    // A node; `props` gets its numeric properties by name when not null (the root), children are checked and skipped.
    bool node(std::string& type, WavDat* props, std::size_t depth)
    {
        if (depth > kMaxDepth || ! cstr(type))
            return false;
        std::size_t n = 0;
        if (! count(n, 2)) // a name (≥ 1 byte) and a var (≥ 1 byte)
            return false;
        std::string name;
        Value v;
        for (std::size_t k = 0; k < n; ++k)
        {
            if (! cstr(name) || ! var(v, depth))
                return false;
            if (props == nullptr || ! v.isNumber())
                continue;
            if (name == "bar")
                props->bar = v.number();
            else if (name == "bpm")
                props->bpm = v.number();
            else if (name == "sampleNum" && v.t != Value::T::Double)
                props->sampleNum = v.i;
        }
        std::size_t children = 0;
        if (! count(children, 3)) // type NUL + two counts
            return false;
        std::string childType;
        for (std::size_t k = 0; k < children; ++k)
            if (! node(childType, nullptr, depth + 1))
                return false;
        return true;
    }

private:
    const std::byte* p_;
    const std::byte* end_;
};

void put(std::vector<std::byte>& out, std::uint8_t b) { out.push_back(static_cast<std::byte>(b)); }
void putLe(std::vector<std::byte>& out, std::uint64_t v, int n)
{
    for (int k = 0; k < n; ++k)
        put(out, static_cast<std::uint8_t>(v >> (8 * k)));
}
void putCompressed(std::vector<std::byte>& out, std::uint32_t v) // non-negative: counts and sizes
{
    int n = 0;
    for (std::uint32_t x = v; x != 0; x >>= 8)
        ++n;
    put(out, static_cast<std::uint8_t>(n));
    putLe(out, v, n);
}
void putName(std::vector<std::byte>& out, std::string_view s)
{
    for (const char c : s)
        put(out, static_cast<std::uint8_t>(c));
    put(out, 0);
}
void putDouble(std::vector<std::byte>& out, std::string_view name, double d)
{
    putName(out, name);
    std::uint64_t raw = 0;
    std::memcpy(&raw, &d, sizeof raw);
    putCompressed(out, 9);
    put(out, kDouble);
    putLe(out, raw, 8);
}
} // namespace

::base::Result<WavDat> parseWavDat(std::span<const std::byte> bytes)
{
    if (bytes.size() > kMaxWavDatBytes)
        return R::failure("sample sidecar larger than 64 KB");
    Reader in(bytes.data(), bytes.data() + bytes.size());
    std::string type;
    WavDat w;
    if (! in.node(type, &w, 0) || ! in.atEnd())
        return R::failure("damaged sample sidecar");
    // A versioned type ("SampleAdjunctData2") is the same node.
    const auto digits = type.find_last_not_of("0123456789");
    if (type.substr(0, digits == std::string::npos ? 0 : digits + 1) != "SampleAdjunctData")
        return R::failure("not a sample sidecar (root " + type + ")");
    return w;
}

std::vector<std::byte> encodeWavDat(const WavDat& w)
{
    std::vector<std::byte> out;
    putName(out, "SampleAdjunctData");
    putCompressed(out, 3);
    putDouble(out, "bar", w.bar);
    putDouble(out, "bpm", w.bpm);
    putName(out, "sampleNum");
    if (w.sampleNum >= INT32_MIN && w.sampleNum <= INT32_MAX)
    {
        putCompressed(out, 5);
        put(out, kInt);
        putLe(out, static_cast<std::uint32_t>(static_cast<std::int32_t>(w.sampleNum)), 4);
    }
    else
    {
        putCompressed(out, 9);
        put(out, kInt64);
        putLe(out, static_cast<std::uint64_t>(w.sampleNum), 8);
    }
    putCompressed(out, 0); // no children
    return out;
}
} // namespace services::library
