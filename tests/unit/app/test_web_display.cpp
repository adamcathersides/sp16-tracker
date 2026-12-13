// WEB DISPLAY (docs/tracker/WEB-DISPLAY.md, first step): the WebSocket handshake pieces (RFC 6455's own example), the
// frame encoding, and the server end to end on loopback — the page, the upgrade, a published frame arriving.
#include "app/web/WebProtocol.h"
#include "app/web/WebServer.h"
#include "deck/boards/sp16/Controls.h"

#include <catch_amalgamated.hpp>

#include <arpa/inet.h>
#include <chrono>
#include <cstring>
#include <functional>
#include <mutex>
#include <netinet/in.h>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace w = app::web;

namespace
{
std::string hex(const std::array<std::uint8_t, 20>& d)
{
    static constexpr char k[] = "0123456789abcdef";
    std::string s;
    for (auto b : d)
    {
        s += k[b >> 4];
        s += k[b & 15];
    }
    return s;
}

// A blocking TCP client on 127.0.0.1:port.
struct Peer
{
    int fd = -1;
    explicit Peer(std::uint16_t port)
    {
        fd = ::socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in a {};
        a.sin_family = AF_INET;
        a.sin_port = htons(port);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        REQUIRE(::connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0);
    }
    ~Peer() { ::close(fd); }
    void send(std::string_view s) { REQUIRE(::send(fd, s.data(), s.size(), 0) == static_cast<ssize_t>(s.size())); }
    // Reads until `enough` says so or ~3 s passed.
    std::string read(const std::function<bool(const std::string&)>& enough)
    {
        std::string got;
        for (int i = 0; i < 300 && ! enough(got); ++i)
        {
            pollfd p {fd, POLLIN, 0};
            if (::poll(&p, 1, 10) > 0)
            {
                char buf[65536];
                const auto n = ::recv(fd, buf, sizeof buf, 0);
                if (n <= 0)
                    break;
                got.append(buf, static_cast<std::size_t>(n));
            }
        }
        return got;
    }
};
} // namespace

TEST_CASE("web display: SHA-1, base64 and the WebSocket accept key")
{
    CHECK(hex(w::sha1("abc")) == "a9993e364706816aba3e25717850c26c9cd0d89d");
    CHECK(hex(w::sha1("")) == "da39a3ee5e6b4b0d3255bfef95601890afd80709");
    CHECK(hex(w::sha1(std::string(1000, 'a'))) == "291e9a6c66994949b57ba5e650361e98fc36b1ba");
    const std::uint8_t d[] = {'f', 'o', 'o', 'b', 'a'};
    CHECK(w::base64(d, 5) == "Zm9vYmE=");
    CHECK(w::base64(d, 4) == "Zm9vYg==");
    CHECK(w::base64(d, 3) == "Zm9v");
    CHECK(w::acceptKey("dGhlIHNhbXBsZSBub25jZQ==") == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo="); // RFC 6455 1.3
}

TEST_CASE("web display: requests, frame headers and a client's masked frame")
{
    const auto r = w::parseRequest("GET /ws HTTP/1.1\r\nHost: x\r\nUpgrade: WebSocket\r\n"
                                   "Sec-WebSocket-Key:  abc== \r\n\r\n");
    REQUIRE(r);
    CHECK(r->method == "GET");
    CHECK(r->path == "/ws");
    CHECK(r->upgrade == "websocket");
    CHECK(r->websocketKey == "abc==");
    CHECK_FALSE(w::parseRequest("nonsense"));
    const auto q = w::parseRequest("GET /?listen=1 HTTP/1.1\r\nHost: x\r\n\r\n"); // 0.7.0: a query is not the path
    REQUIRE(q);
    CHECK(q->path == "/");

    CHECK(w::frameHeader(2, 5) == std::vector<std::uint8_t> {0x82, 5});
    CHECK(w::frameHeader(2, 300) == std::vector<std::uint8_t> {0x82, 126, 1, 44});
    CHECK(w::frameHeader(2, 70000).size() == 10);

    // "Hello", masked (RFC 6455 5.7).
    const std::uint8_t masked[] = {0x81, 0x85, 0x37, 0xfa, 0x21, 0x3d, 0x7f, 0x9f, 0x4d, 0x51, 0x58};
    std::uint8_t op = 0;
    std::vector<std::uint8_t> payload;
    CHECK(w::readClientFrame(masked, 5, op, payload) == 0); // incomplete
    CHECK(w::readClientFrame(masked, sizeof masked, op, payload) == static_cast<long>(sizeof masked));
    CHECK(op == 1);
    CHECK(std::string(payload.begin(), payload.end()) == "Hello");
    const std::uint8_t unmasked[] = {0x81, 0x05, 'H', 'e', 'l', 'l', 'o'};
    CHECK(w::readClientFrame(unmasked, sizeof unmasked, op, payload) == -1);
}

TEST_CASE("web display: a DrawList encodes as the page reads it")
{
    deck::render::DrawList dl;
    dl.fill({10, 20, 30, 40}, 0xFF112233u, 4);
    dl.text(100, 50, deck::render::Align::Centre, deck::render::TextStyleId::Title, 0xFFFFFFFFu, "TRACKER");
    std::vector<std::uint8_t> out;
    w::encodeFrame(dl, 1280, 768, out, 0x123456789LL); // lint-ok: the canvas
    REQUIRE(out.size() == 18 + 34 + 34 + 7);
    CHECK(out[0] == 'F');
    CHECK(out[1] == 2);
    CHECK((out[2] | out[3] << 8) == 1280);
    CHECK((out[6] | out[7] << 8) == 2); // two commands
    std::int64_t heard = 0;
    std::memcpy(&heard, &out[10], 8);
    CHECK(heard == 0x123456789LL); // the engine frame the picture shows (browser audio sync)
    float x = 0;
    std::memcpy(&x, &out[18 + 4], 4);
    CHECK(x == 10.0f);
    CHECK(out[18 + 34] == 2);     // Text
    CHECK(out[18 + 34 + 1] == 1); // Centre
    w::encodeFrame(dl, 1280, 768, out); // lint-ok: the canvas
    std::memcpy(&heard, &out[10], 8);
    CHECK(heard == -1); // unknown
    CHECK(std::string(out.end() - 7, out.end()) == "TRACKER");
}

TEST_CASE("web display: the server serves the page, upgrades /ws and sends published frames")
{
    w::WebServer server;
    w::WebServer::Options o;
    o.port = 0; // any free port
    o.maxFps = 100;
    REQUIRE(server.start(o));
    REQUIRE(server.port() != 0);

    {
        Peer page(server.port());
        page.send("GET / HTTP/1.1\r\nHost: unit\r\n\r\n");
        const auto reply = page.read([](const std::string& s) { return s.find("</html>") != std::string::npos; });
        CHECK(reply.rfind("HTTP/1.1 200 OK", 0) == 0);
        CHECK(reply.find("<canvas") != std::string::npos);
        CHECK(reply.find("/favicon.svg") != std::string::npos);
    }
    for (const char* path : {"/favicon.svg", "/logo.svg"}) // 0.3.0: the logo
    {
        Peer logo(server.port());
        logo.send(std::string("GET ") + path + " HTTP/1.1\r\nHost: unit\r\n\r\n");
        const auto reply = logo.read([](const std::string& s) { return s.find("</svg>") != std::string::npos; });
        CHECK(reply.rfind("HTTP/1.1 200 OK", 0) == 0);
        CHECK(reply.find("image/svg+xml") != std::string::npos);
    }
    {
        Peer missing(server.port());
        missing.send("GET /nothing HTTP/1.1\r\n\r\n");
        CHECK(missing.read([](const std::string& s) { return s.find("\r\n\r\n") != std::string::npos; })
                  .rfind("HTTP/1.1 404", 0) == 0);
    }

    Peer ws(server.port());
    ws.send("GET /ws HTTP/1.1\r\nHost: unit\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
            "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n");
    const auto head = ws.read([](const std::string& s) { return s.find("\r\n\r\n") != std::string::npos; });
    CHECK(head.rfind("HTTP/1.1 101", 0) == 0);
    CHECK(head.find("Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=") != std::string::npos);
    for (int i = 0; i < 100 && server.clients() == 0; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    CHECK(server.clients() == 1);
    CHECK(server.takeFrameRequest());  // the GUI is asked for a frame at once
    CHECK_FALSE(server.takeFrameRequest());

    deck::render::DrawList dl;
    dl.fill({0, 0, 1280, 768}, 0xFF000000u); // lint-ok: the canvas
    dl.text(640, 384, deck::render::Align::Centre, deck::render::TextStyleId::Display, 0xFFFFFFFFu, "HELLO");
    server.publish(dl);
    const auto msg = ws.read([](const std::string& s) { return s.size() >= 2 + 18 + 34 * 2 + 5; });
    REQUIRE(msg.size() >= 2 + 18 + 34 * 2 + 5);
    CHECK(static_cast<std::uint8_t>(msg[0]) == 0x82); // FIN + binary
    CHECK(static_cast<std::uint8_t>(msg[1]) == 18 + 34 * 2 + 5); // the 0.7.0 header (heard frame)
    CHECK(msg[2] == 'F');
    CHECK(msg.substr(msg.size() - 5) == "HELLO");

    // FRAME RATE: clamped, live.
    server.setMaxFps(30);
    CHECK(server.maxFps() == 30);
    server.setMaxFps(500);
    CHECK(server.maxFps() == 60);
    server.setMaxFps(0);
    CHECK(server.maxFps() == 1);

    server.stop();
    CHECK_FALSE(server.running());
}

TEST_CASE("web display: input lines — controls by name, turns, touches; bad lines are ignored (0.2.0)")
{
    w::WebInput in;
    REQUIRE(w::parseInput("p pad.5 100", in));
    CHECK(in.kind == w::WebInput::Kind::Control);
    CHECK(in.control.control == sp16::pad(5));
    CHECK(in.control.kind == hal::ControlEvent::Kind::Press);
    CHECK(in.control.value == 100);
    REQUIRE(w::parseInput("r shift", in));
    CHECK(in.control.control == sp16::Control::Shift);
    CHECK(in.control.kind == hal::ControlEvent::Kind::Release);
    REQUIRE(w::parseInput("t enc.3 -2", in));
    CHECK(in.control.control == sp16::knob(3));
    CHECK(in.control.kind == hal::ControlEvent::Kind::Turn);
    CHECK(in.control.value == -2);
    REQUIRE(w::parseInput("p sel.push", in));
    CHECK(in.control.control == sp16::Control::SelectorPush);
    CHECK(in.control.value == 0);
    REQUIRE(w::parseInput("d 640 384", in));
    CHECK(in.kind == w::WebInput::Kind::Touch);
    CHECK(in.touch == 'd');
    CHECK(in.x == 640);
    CHECK(in.y == 384);
    REQUIRE(w::parseInput("p pad.1 900\n", in));
    CHECK(in.control.value == 127); // clamped
    CHECK_FALSE(w::parseInput("p nothing.here 1", in));
    CHECK_FALSE(w::parseInput("t enc.1 0", in)); // no turn
    CHECK_FALSE(w::parseInput("t enc.1", in));
    CHECK_FALSE(w::parseInput("x pad.1", in));
    CHECK_FALSE(w::parseInput("d 1", in));
    CHECK_FALSE(w::parseInput("", in));
}

TEST_CASE("web display: a browser's text message becomes input for the GUI; lamps go out as a text message (0.2.0)")
{
    w::WebServer server;
    w::WebServer::Options o;
    o.port = 0;
    REQUIRE(server.start(o));
    Peer ws(server.port());
    ws.send("GET /ws HTTP/1.1\r\nHost: unit\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
            "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n");
    ws.read([](const std::string& s) { return s.find("\r\n\r\n") != std::string::npos; });
    for (int i = 0; i < 100 && server.clients() == 0; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    REQUIRE(server.clients() == 1);
    // A masked text frame (clients always mask): two lines.
    const std::string text = "p step.3\nt enc.1 1";
    const std::uint8_t mask[4] = {1, 2, 3, 4};
    std::string frame;
    frame += static_cast<char>(0x81);
    frame += static_cast<char>(0x80 | text.size());
    frame.append(reinterpret_cast<const char*>(mask), 4);
    for (std::size_t i = 0; i < text.size(); ++i)
        frame += static_cast<char>(text[i] ^ mask[i % 4]);
    ws.send(frame);
    std::vector<w::WebInput> got;
    for (int i = 0; i < 200 && got.size() < 2; ++i)
    {
        auto more = server.takeInput();
        got.insert(got.end(), more.begin(), more.end());
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    REQUIRE(got.size() == 2);
    CHECK(got[0].control.control == sp16::step(3));
    CHECK(got[1].control.control == sp16::knob(1));
    CHECK(got[1].control.value == 1);

    server.publishLamps("L pad.1:ff0000");
    const auto msg = ws.read([](const std::string& s) { return s.find("ff0000") != std::string::npos; });
    REQUIRE(msg.size() >= 2);
    CHECK(static_cast<std::uint8_t>(msg[0]) == 0x81); // FIN + text
    CHECK(msg.find("L pad.1:ff0000") != std::string::npos);
    server.stop();
}

TEST_CASE("web display: key lines carry a computer key for the app's key map; x lets go of all (0.2.2)")
{
    w::WebInput in;
    REQUIRE(w::parseInput("k 122 2 1 0", in)); // Ctrl + Z down
    CHECK(in.kind == w::WebInput::Kind::Key);
    CHECK(in.code == 'z');
    CHECK(in.mods == 2u);
    CHECK(in.down);
    CHECK_FALSE(in.repeat);
    REQUIRE(w::parseInput("k 0 1 1 0", in)); // Shift alone
    CHECK(in.code == 0);
    CHECK(in.mods == 1u);
    REQUIRE(w::parseInput("x", in));
    CHECK(in.kind == w::WebInput::Kind::ReleaseKeys);
    CHECK_FALSE(w::parseInput("k 122 2", in));
}

TEST_CASE("web display: \"rtc\" messages go to the signal sink, not the input; text back to one browser (0.7.0)")
{
    struct Sink : w::WebServer::SignalSink
    {
        std::mutex m;
        std::vector<std::pair<std::uint64_t, std::string>> got;
        std::vector<std::uint64_t> gone;
        void onSignal(std::uint64_t client, std::string_view message) override
        {
            std::lock_guard<std::mutex> lock(m);
            got.emplace_back(client, std::string(message));
        }
        void onClientGone(std::uint64_t client) override
        {
            std::lock_guard<std::mutex> lock(m);
            gone.push_back(client);
        }
    } sink;
    w::WebServer server;
    server.setSignalSink(&sink);
    w::WebServer::Options o;
    o.port = 0;
    REQUIRE(server.start(o));
    std::uint64_t id = 0;
    {
        Peer ws(server.port());
        ws.send("GET /ws HTTP/1.1\r\nHost: unit\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n");
        ws.read([](const std::string& s) { return s.find("\r\n\r\n") != std::string::npos; });
        const std::string text = "rtc listen";
        const std::uint8_t mask[4] = {9, 8, 7, 6};
        std::string frame;
        frame += static_cast<char>(0x81);
        frame += static_cast<char>(0x80 | text.size());
        frame.append(reinterpret_cast<const char*>(mask), 4);
        for (std::size_t i = 0; i < text.size(); ++i)
            frame += static_cast<char>(text[i] ^ mask[i % 4]);
        ws.send(frame);
        for (int i = 0; i < 200; ++i)
        {
            {
                std::lock_guard<std::mutex> lock(sink.m);
                if (! sink.got.empty())
                    break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        {
            std::lock_guard<std::mutex> lock(sink.m);
            REQUIRE(sink.got.size() == 1);
            CHECK(sink.got[0].second == "rtc listen");
            id = sink.got[0].first;
        }
        CHECK(server.takeInput().empty()); // not an input line
        server.sendText(id, "rtc offer\nv=0");
        server.sendText(id + 100, "rtc offer\nnobody"); // another (absent) browser: dropped
        const auto msg = ws.read([](const std::string& s) { return s.find("v=0") != std::string::npos; });
        CHECK(msg.find("rtc offer\nv=0") != std::string::npos);
        CHECK(msg.find("nobody") == std::string::npos);
    }
    for (int i = 0; i < 200; ++i) // the browser went: reported
    {
        {
            std::lock_guard<std::mutex> lock(sink.m);
            if (! sink.gone.empty())
                break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    {
        std::lock_guard<std::mutex> lock(sink.m);
        REQUIRE(sink.gone.size() == 1);
        CHECK(sink.gone[0] == id);
    }
    server.stop();
}
