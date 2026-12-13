#include "app/web/WebServer.h"

#include "app/web/WebLogo.h"
#include "app/web/WebPage.h"
#include "app/web/WebProtocol.h"
#include "deck/base/Log.h"
#include "deck/os/Time.h"

#include <arpa/inet.h>   // lint-ok: TCP sockets (deck's os layer has UDP only)
#include <cerrno>
#include <cstring>
#include <fcntl.h>       // lint-ok: TCP sockets
#include <netinet/in.h>  // lint-ok: TCP sockets
#include <netinet/tcp.h> // lint-ok: TCP sockets
#include <poll.h>        // lint-ok: TCP sockets
#include <sys/socket.h>  // lint-ok: TCP sockets
#include <unistd.h>      // lint-ok: TCP sockets

namespace app::web
{
namespace
{
constexpr std::size_t kMaxHead = 8192;

void setNonBlocking(int fd)
{
    const int flags = ::fcntl(fd, F_GETFL, 0);
    ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    ::fcntl(fd, F_SETFD, FD_CLOEXEC);
}

struct Client
{
    int fd = -1;
    std::uint64_t id = 0; // for the browser audio's signalling
    bool websocket = false;
    bool closing = false; // close once `out` is sent
    std::vector<std::uint8_t> in;
    std::vector<std::uint8_t> out;
    std::size_t sent = 0;
    std::uint64_t frameSeq = 0, lampSeq = 0;
    std::int64_t lastFrameNs = 0;

    bool pending() const noexcept { return sent < out.size(); }
    void queue(const void* data, std::size_t n)
    {
        if (! pending())
        {
            out.clear();
            sent = 0;
        }
        const auto* p = static_cast<const std::uint8_t*>(data);
        out.insert(out.end(), p, p + n);
    }
};
} // namespace

WebServer::WebServer() = default;
WebServer::~WebServer() { stop(); }

base::Result<void> WebServer::start(const Options& o)
{
    stop();
    options_ = o;
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return base::Result<void>::failure("WEB DISPLAY: no socket", std::strerror(errno));
    const int one = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a {};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(o.port);
    if (::bind(fd, reinterpret_cast<const sockaddr*>(&a), sizeof a) != 0 || ::listen(fd, 8) != 0)
    {
        const std::string why = std::strerror(errno);
        ::close(fd);
        return base::Result<void>::failure("WEB DISPLAY: cannot listen on TCP " + std::to_string(o.port), why);
    }
    socklen_t len = sizeof a;
    ::getsockname(fd, reinterpret_cast<sockaddr*>(&a), &len);
    port_ = ntohs(a.sin_port);
    setNonBlocking(fd);
    if (::pipe(wake_) != 0)
    {
        ::close(fd);
        return base::Result<void>::failure("WEB DISPLAY: no pipe", std::strerror(errno));
    }
    setNonBlocking(wake_[0]);
    setNonBlocking(wake_[1]);
    listenFd_ = fd;
    setMaxFps(o.maxFps);
    stopping_.store(false);
    thread_ = std::thread([this] { loop(); });
    DECK_LOG_INFO("web", "WEB DISPLAY: http://<this unit>:%u/", static_cast<unsigned>(port_));
    return {};
}

void WebServer::stop() noexcept
{
    if (thread_.joinable())
    {
        stopping_.store(true);
        const char b = 'q';
        [[maybe_unused]] const auto r = ::write(wake_[1], &b, 1);
        thread_.join();
    }
    for (int* fd : {&listenFd_, &wake_[0], &wake_[1]})
        if (*fd >= 0)
        {
            ::close(*fd);
            *fd = -1;
        }
    clients_.store(0);
}

void WebServer::publish(const deck::render::DrawList& list, std::int64_t heardFrame)
{
    if (! running() || clients_.load(std::memory_order_relaxed) == 0)
        return;
    encodeFrame(list, options_.canvasW, options_.canvasH, scratch_, heardFrame);
    auto frame = std::make_shared<const std::vector<std::uint8_t>>(scratch_);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        frame_ = std::move(frame);
        ++frameSeq_;
    }
    const char b = 'f';
    [[maybe_unused]] const auto r = ::write(wake_[1], &b, 1);
}

std::vector<WebInput> WebServer::takeInput()
{
    std::vector<WebInput> out;
    std::lock_guard<std::mutex> lock(inputMutex_);
    out.swap(input_);
    return out;
}

void WebServer::publishLamps(std::string text)
{
    if (! running() || clients_.load(std::memory_order_relaxed) == 0)
        return;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (lamps_ && *lamps_ == text)
            return;
        lamps_ = std::make_shared<const std::string>(std::move(text));
        ++lampSeq_;
    }
    const char b = 'l';
    [[maybe_unused]] const auto r = ::write(wake_[1], &b, 1);
}

void WebServer::sendText(std::uint64_t client, std::string text)
{
    {
        std::lock_guard<std::mutex> lock(outboxMutex_);
        outbox_.emplace_back(client, std::move(text));
    }
    const char b = 's';
    [[maybe_unused]] const auto r = ::write(wake_[1], &b, 1);
}

void WebServer::loop()
{
    std::vector<Client> clients;
    std::vector<pollfd> fds;
    std::uint64_t nextId = 1;
    std::vector<std::pair<std::uint64_t, std::string>> outbox;
    while (! stopping_.load())
    {
        {
            std::lock_guard<std::mutex> lock(outboxMutex_);
            outbox.swap(outbox_);
        }
        for (auto& [id, text] : outbox) // the browser audio's signalling, to one browser each
            for (auto& c : clients)
                if (c.id == id && c.websocket && ! c.closing)
                {
                    const auto header = frameHeader(1, text.size());
                    c.queue(header.data(), header.size());
                    c.queue(text.data(), text.size());
                }
        outbox.clear();
        const std::int64_t minGapNs = 1'000'000'000LL / std::max(1, maxFps_.load(std::memory_order_relaxed));
        // The newest frame, and whether a client is due one.
        std::shared_ptr<const std::vector<std::uint8_t>> frame;
        std::shared_ptr<const std::string> lamps;
        std::uint64_t seq = 0, lampSeq = 0;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            frame = frame_;
            seq = frameSeq_;
            lamps = lamps_;
            lampSeq = lampSeq_;
        }
        for (auto& c : clients) // the lamps: a small text message, whenever they changed
            if (c.websocket && ! c.closing && lamps && c.lampSeq != lampSeq)
            {
                const auto header = frameHeader(1, lamps->size());
                c.queue(header.data(), header.size());
                c.queue(lamps->data(), lamps->size());
                c.lampSeq = lampSeq;
            }
        const std::int64_t now = base::os::monotonicNs();
        int timeoutMs = 1000;
        for (auto& c : clients)
        {
            if (! c.websocket || c.closing || ! frame || c.frameSeq == seq || c.pending())
                continue;
            const std::int64_t wait = c.lastFrameNs + minGapNs - now;
            if (wait > 0)
            {
                timeoutMs = std::min(timeoutMs, static_cast<int>(wait / 1'000'000) + 1);
                continue;
            }
            const auto header = frameHeader(2, frame->size());
            c.queue(header.data(), header.size());
            c.queue(frame->data(), frame->size());
            c.frameSeq = seq;
            c.lastFrameNs = now;
        }

        fds.clear();
        fds.push_back({listenFd_, POLLIN, 0});
        fds.push_back({wake_[0], POLLIN, 0});
        for (const auto& c : clients)
            fds.push_back({c.fd, static_cast<short>(POLLIN | (c.pending() ? POLLOUT : 0)), 0});
        if (::poll(fds.data(), fds.size(), timeoutMs) < 0 && errno != EINTR)
            break;

        if ((fds[1].revents & POLLIN) != 0)
        {
            char buf[64];
            while (::read(wake_[0], buf, sizeof buf) > 0)
            {
            }
        }
        if ((fds[0].revents & POLLIN) != 0)
            for (;;)
            {
                const int fd = ::accept(listenFd_, nullptr, nullptr);
                if (fd < 0)
                    break;
                if (static_cast<int>(clients.size()) >= options_.maxClients)
                {
                    ::close(fd);
                    continue;
                }
                setNonBlocking(fd);
                const int one = 1;
                ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
                Client c;
                c.fd = fd;
                c.id = nextId++;
                clients.push_back(std::move(c));
            }

        for (std::size_t i = 0; i < clients.size() && i + 2 < fds.size(); ++i)
        {
            auto& c = clients[i];
            const short ev = fds[i + 2].revents;
            bool drop = (ev & (POLLERR | POLLHUP | POLLNVAL)) != 0;
            if (! drop && (ev & POLLIN) != 0)
            {
                std::uint8_t buf[4096];
                const auto n = ::recv(c.fd, buf, sizeof buf, 0);
                if (n <= 0)
                    drop = n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK);
                else
                    c.in.insert(c.in.end(), buf, buf + n);
            }
            if (! drop && ! c.websocket && ! c.closing)
            {
                const std::string_view text(reinterpret_cast<const char*>(c.in.data()), c.in.size());
                const auto end = text.find("\r\n\r\n");
                if (end == std::string_view::npos)
                    drop = c.in.size() > kMaxHead;
                else
                {
                    const auto req = parseRequest(text.substr(0, end + 4));
                    std::string reply;
                    if (req && req->method == "GET" && req->path == "/ws" && req->upgrade == "websocket" &&
                        ! req->websocketKey.empty())
                    {
                        reply = upgradeResponse(req->websocketKey);
                        c.websocket = true;
                        clients_.fetch_add(1, std::memory_order_relaxed); // publish() encodes from the next frame
                        frameRequest_.store(true, std::memory_order_relaxed);
                    }
                    else if (req && req->method == "GET" && (req->path == "/" || req->path == "/index.html"))
                    {
                        reply = httpResponse(200, "OK", "text/html; charset=utf-8", kPage);
                        c.closing = true;
                    }
                    else if (req && req->method == "GET" && (req->path == "/favicon.svg" || req->path == "/logo.svg"))
                    { // fork 0.3.0: the logo (WebLogo.h)
                        reply = httpResponse(200, "OK", "image/svg+xml",
                                             req->path == "/logo.svg" ? kLogoSvg : kFaviconSvg);
                        c.closing = true;
                    }
                    else
                    {
                        reply = httpResponse(404, "Not Found", "text/plain", "not found\n");
                        c.closing = true;
                    }
                    c.in.clear();
                    c.queue(reply.data(), reply.size());
                }
            }
            else if (! drop && c.websocket)
                for (;;)
                {
                    std::uint8_t opcode = 0;
                    std::vector<std::uint8_t> payload;
                    const long used = readClientFrame(c.in.data(), c.in.size(), opcode, payload);
                    if (used < 0)
                    {
                        drop = true;
                        break;
                    }
                    if (used == 0)
                        break;
                    c.in.erase(c.in.begin(), c.in.begin() + used);
                    if (opcode == 8) // close: answer it, then hang up
                    {
                        const auto h = frameHeader(8, 0);
                        c.queue(h.data(), h.size());
                        c.closing = true;
                    }
                    else if (opcode == 9) // ping
                    {
                        const auto h = frameHeader(10, payload.size());
                        c.queue(h.data(), h.size());
                        c.queue(payload.data(), payload.size());
                    }
                    else if (opcode == 1 && isSignal(std::string_view(reinterpret_cast<const char*>(payload.data()),
                                                                       payload.size())))
                    {
                        const std::string_view text(reinterpret_cast<const char*>(payload.data()), payload.size());
                        if (sink_ != nullptr)
                            sink_->onSignal(c.id, text);
                        else
                        {
                            static constexpr std::string_view kOff = "rtc off unavailable";
                            const auto h = frameHeader(1, kOff.size());
                            c.queue(h.data(), h.size());
                            c.queue(kOff.data(), kOff.size());
                        }
                    }
                    else if (opcode == 1) // text: input lines (WebProtocol.h)
                    {
                        const std::string_view text(reinterpret_cast<const char*>(payload.data()), payload.size());
                        std::lock_guard<std::mutex> lock(inputMutex_);
                        std::size_t at = 0;
                        while (at < text.size())
                        {
                            const auto end = std::min(text.find('\n', at), text.size());
                            WebInput in;
                            if (input_.size() < kMaxInput && parseInput(text.substr(at, end - at), in))
                                input_.push_back(in);
                            at = end + 1;
                        }
                        frameRequest_.store(true, std::memory_order_relaxed); // show the result at once
                    }
                }
            if (! drop && c.pending())
            {
                const auto n = ::send(c.fd, c.out.data() + c.sent, c.out.size() - c.sent, MSG_NOSIGNAL);
                if (n > 0)
                    c.sent += static_cast<std::size_t>(n);
                else if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)
                    drop = true;
            }
            if (! drop && c.closing && ! c.pending())
                drop = true;
            if (drop)
            {
                ::close(c.fd);
                c.fd = -1;
                if (c.websocket && sink_ != nullptr)
                    sink_->onClientGone(c.id);
            }
        }
        std::erase_if(clients, [](const Client& c) { return c.fd < 0; });
        int watching = 0;
        for (const auto& c : clients)
            watching += c.websocket ? 1 : 0;
        clients_.store(watching, std::memory_order_relaxed);
    }
    for (auto& c : clients)
    {
        ::close(c.fd);
        if (c.websocket && sink_ != nullptr)
            sink_->onClientGone(c.id);
    }
}
} // namespace app::web
