#include "app/NetworkHost.h"

#include "app/SettingsValues.h"
#include "deck/base/Log.h"
#include "deck/os/Socket.h"

#include <cmath>
#include <csignal>
#include <fstream>
#include <sstream>
#include <system_error>

namespace app
{
namespace
{
namespace fs = std::filesystem;

// A path or word as one single-quoted shell word.
std::string shellWord(std::string_view s)
{
    std::string q = "'";
    for (char c : s)
        q += c == '\'' ? std::string("'\\''") : std::string(1, c);
    return q + "'";
}

// The last non-empty line of a (small) log file, cut to fit a settings row.
std::string lastLine(const fs::path& file)
{
    std::ifstream f(file);
    std::string line, last;
    while (std::getline(f, line))
        if (! line.empty())
            last = line;
    return last.size() > 60 ? last.substr(0, 60) : last;
}

std::string firstLine(const fs::path& file)
{
    std::ifstream f(file);
    std::string line;
    std::getline(f, line);
    return line;
}

bool writeFile(const fs::path& file, const std::string& text)
{
    std::ofstream f(file, std::ios::trunc);
    f << text;
    return static_cast<bool>(f);
}

const char* modeName(NetworkHost::Mode m)
{
    switch (m)
    {
        case NetworkHost::Mode::Dhcp: return "DHCP";
        case NetworkHost::Mode::Static: return "STATIC";
        case NetworkHost::Mode::Off: break;
    }
    return "OFF";
}
} // namespace

NetworkHost::NetworkHost(SettingsValues* settings, NetworkPaths paths) : settings_(settings), paths_(std::move(paths))
{
    std::error_code ec;
    fs::create_directories(paths_.runDir, ec);
    scriptOk_ = writeFile(run("net.sh"), script(paths_));
    // udhcpc runs it as a program (the app itself runs it through the shell).
    fs::permissions(run("net.sh"), fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec, ec);
    scriptOk_ = scriptOk_ && ! ec;
    if (! scriptOk_)
        DECK_LOG_WARN("net", "cannot write %s", run("net.sh").c_str());
    // A DHCP client or SSH server of an earlier run of the app (it crashed) would hold the interface / port 22.
    killStale("udhcpc.pid", "udhcpc");
    killStale("dropbear.pid", "dropbear");
    fs::remove(run("status"), ec);
}

NetworkHost::~NetworkHost()
{
    stopDhcp();
    stopSsh();
    if (staticRunning_)
        static_.kill();
}

void NetworkHost::killStale(const char* pidFile, std::string_view name) const
{
    const std::string text = firstLine(run(pidFile));
    if (text.empty())
        return;
    char* end = nullptr;
    const long pid = std::strtol(text.c_str(), &end, 10);
    if (pid <= 1 || end == text.c_str())
        return;
    // Only when that pid still runs that program (a pid can be reused).
    std::ifstream cmd("/proc/" + std::to_string(pid) + "/cmdline");
    std::string line;
    std::getline(cmd, line);
    if (line.find(name) == std::string::npos)
        return;
    DECK_LOG_INFO("net", "stopping a %.*s left by an earlier run (pid %ld)", static_cast<int>(name.size()),
                  name.data(), pid);
    ::kill(static_cast<pid_t>(pid), SIGTERM);
}

NetworkHost::Config NetworkHost::readConfig(const SettingsValues& s)
{
    Config c;
    const long mode = std::lround(s.get("net.mode", 0));
    c.mode = mode == 1 ? Mode::Static : mode == 2 ? Mode::Off : Mode::Dhcp;
    c.ssh = std::lround(s.get("net.ssh", 0)) == 1;
    c.address = s.text("net.address");
    c.netmask = s.text("net.netmask");
    c.gateway = s.text("net.gateway");
    c.dns = s.text("net.dns");
    return c;
}

bool NetworkHost::validIpv4(std::string_view t)
{
    int parts = 0;
    std::size_t i = 0;
    while (i <= t.size())
    {
        std::size_t j = i;
        int value = 0;
        while (j < t.size() && t[j] >= '0' && t[j] <= '9' && j - i < 3)
            value = value * 10 + (t[j++] - '0');
        if (j == i || value > 255 || (j < t.size() && t[j] != '.'))
            return false;
        ++parts;
        if (j == t.size())
            break;
        i = j + 1;
    }
    return parts == 4;
}

std::string NetworkHost::script(const NetworkPaths& p)
{
    std::ostringstream s;
    s << "#!/bin/sh\n"
         "# sp16-tracker's network script (written by app/NetworkHost at each start): udhcpc's event script\n"
         "# (deconfig / bound / renew / leasefail / nak), `static ADDRESS NETMASK GATEWAY DNS` and `ssh`.\n"
      << "IF=" << shellWord(p.iface) << "\n"
      << "STATUS=" << shellWord((p.runDir / "status").string()) << "\n"
      << "RESOLV=" << shellWord(p.resolvConf) << "\n"
      << "KEYS=" << shellWord(p.sshDir.string()) << "\n"
      << "ROOTSSH=" << shellWord(p.rootSsh.string()) << "\n"
      << "DB=" << shellWord(p.dropbear) << "\n"
      << "DBPID=" << shellWord((p.runDir / "dropbear.pid").string()) << "\n"
      << R"SH(
# set_address ADDRESS NETMASK ROUTERS DNS DOMAIN
set_address() {
  ifconfig "$IF" "$1" netmask "${2:-255.255.255.0}" up || return 1
  while route del default dev "$IF" 2>/dev/null; do :; done
  for r in $3; do route add default gw "$r" dev "$IF" && break; done
  if [ -n "$4" ]; then
    { [ -n "$5" ] && echo "search $5"; for d in $4; do echo "nameserver $d"; done; } > "$RESOLV"
  fi
  return 0
}

case "$1" in
  deconfig)
    ifconfig "$IF" 0.0.0.0 up
    echo "waiting" > "$STATUS" ;;
  bound|renew)
    if set_address "$ip" "$subnet" "$router" "$dns" "$domain"; then echo "bound $ip" > "$STATUS"
    else echo "error" > "$STATUS"; fi ;;
  leasefail|nak)
    echo "waiting" > "$STATUS" ;;
  static)
    if set_address "$2" "$3" "$4" "$5" ""; then echo "static $2" > "$STATUS"
    else echo "error" > "$STATUS"; exit 1; fi ;;
  ssh)
    # Everything printed here lands in <data>/ssh/ssh.log (on the stick), the last line on the SSH row.
    echo "ssh: start $(date)"
    "$DB" 2>&1 | head -n 4
    mkdir -p "$ROOTSSH" && chmod 700 "$ROOTSSH" || { echo "cannot make $ROOTSSH"; exit 2; }
    tr -d '\r' < "$KEYS/authorized_keys" > "$ROOTSSH/authorized_keys" || { echo "cannot copy the keys"; exit 3; }
    chmod 600 "$ROOTSSH/authorized_keys"
    # dropbear ignores authorized_keys under a home folder others may write to (the unit's / is a RAM tmpfs), and
    # reads it from root's home in /etc/passwd: both made right, and logged for the next look.
    HOMEDIR=$(dirname "$ROOTSSH")
    chmod go-w "$HOMEDIR" 2>/dev/null
    PWHOME=$(grep '^root:' /etc/passwd 2>/dev/null | cut -d: -f6)
    if [ "$ROOTSSH" = /root/.ssh ] && [ -n "$PWHOME" ] && [ "$PWHOME" != /root ]; then
      mkdir -p "$PWHOME/.ssh" && chmod 700 "$PWHOME/.ssh" && chmod go-w "$PWHOME" &&
        cp "$ROOTSSH/authorized_keys" "$PWHOME/.ssh/authorized_keys" && chmod 600 "$PWHOME/.ssh/authorized_keys"
    fi
    echo "root's home in /etc/passwd: ${PWHOME:-?}"
    ls -ld "$HOMEDIR" "$ROOTSSH" "$ROOTSSH/authorized_keys" ${PWHOME:+"$PWHOME" "$PWHOME/.ssh"} 2>&1
    # A multi-call dropbear picks its program by the name it runs as (older ones ignore `dropbearmulti dropbear`).
    BIN="$ROOTSSH/bin"
    mkdir -p "$BIN" && ln -sf "$DB" "$BIN/dropbear" && ln -sf "$DB" "$BIN/dropbearkey" || { echo "cannot link $DB"; exit 4; }
    # The host key lives in RAM (the stick's FAT has no Unix permissions); a copy on the stick keeps it the same.
    KEEP="$KEYS/dropbear_rsa_host_key"
    HK="$ROOTSSH/dropbear_rsa_host_key"
    rm -f "$HK"
    if [ -s "$KEEP" ]; then cp "$KEEP" "$HK"; chmod 600 "$HK"; fi
    if [ ! -s "$HK" ]; then
      rm -f "$HK"
      if "$BIN/dropbearkey" -t rsa -s 2048 -f "$HK"; then
        cp "$HK" "$KEEP" || echo "could not keep the host key on the stick"
      else
        rm -f "$HK"
        echo "no dropbearkey: the server makes its own host key (-R)"
      fi
    fi
    if [ -s "$HK" ]; then
      echo "dropbear -r $HK"
      exec "$BIN/dropbear" -F -E -s -g -r "$HK" -p 22 -P "$DBPID"
    fi
    exec "$BIN/dropbear" -F -E -s -g -R -p 22 -P "$DBPID" ;;
esac
exit 0
)SH";
    return s.str();
}

void NetworkHost::frame(double nowMs)
{
    if (settings_ != nullptr && nowMs - lastRead_ >= kReadEveryMs)
    {
        lastRead_ = nowMs;
        const Config c = readConfig(*settings_);
        if (! applied_ || ! (c == config_))
            apply(c, nowMs);
    }
    if (dhcpRunning_ && dhcp_.wait(0).has_value())
    {
        dhcpRunning_ = false;
        dhcpExitedAt_ = nowMs;
        DECK_LOG_WARN("net", "the DHCP client stopped; starting it again in %.0f s", kRestartAfterMs / 1000.0);
    }
    if (! dhcpRunning_ && config_.mode == Mode::Dhcp && applied_ && nowMs - dhcpExitedAt_ >= kRestartAfterMs)
        startDhcp(nowMs);
    if (staticRunning_)
        if (auto rc = static_.wait(0))
        {
            staticRunning_ = false;
            if (*rc != 0)
                staticError_ = "FAILED";
            DECK_LOG_INFO("net", "STATIC %s: exit %d", config_.address.c_str(), *rc);
        }
    if (sshRunning_ && ssh_.wait(0).has_value())
    {
        sshRunning_ = false;
        sshFailed_ = true;
        sshFailedAt_ = nowMs;
        sshError_ = lastLine(sshLog());
        DECK_LOG_WARN("net", "the SSH server stopped: %s (%s); trying again in %.0f s", sshError_.c_str(),
                      sshLog().c_str(), kSshRetryMs / 1000.0);
    }
    if (config_.ssh && ! sshRunning_ && applied_ && nowMs - sshFailedAt_ >= kSshRetryMs)
        startSsh(nowMs);
}

void NetworkHost::apply(const Config& c, double nowMs)
{
    const Config old = config_;
    const bool first = ! applied_;
    config_ = c;
    applied_ = true;
    const bool addressChanged = first || c.mode != old.mode ||
                                (c.mode == Mode::Static && (c.address != old.address || c.netmask != old.netmask ||
                                                            c.gateway != old.gateway || c.dns != old.dns));
    if (addressChanged)
    {
        DECK_LOG_INFO("net", "%s mode %s", paths_.iface.c_str(), modeName(c.mode));
        stopDhcp();
        std::error_code ec;
        fs::remove(run("status"), ec);
        staticError_.clear();
        if (c.mode == Mode::Dhcp)
            startDhcp(nowMs);
        else if (c.mode == Mode::Static)
            runStatic();
    }
    if (first || c.ssh != old.ssh)
    {
        stopSsh();
        sshFailed_ = false;
        sshError_.clear();
        sshFailedAt_ = -1e18;
        if (c.ssh)
            startSsh(nowMs);
    }
}

void NetworkHost::startDhcp(double nowMs)
{
    if (! scriptOk_)
        return;
    auto child = deck::base::os::Child::spawn(
        paths_.udhcpc,
        {"-f", "-i", paths_.iface, "-s", run("net.sh").string(), "-p", run("udhcpc.pid").string(), "-t", "5", "-T",
         "3", "-A", "10", "-x", "hostname:sp16-tracker"},
        run("udhcpc.log").string());
    if (! child)
    {
        DECK_LOG_WARN("net", "cannot start %s: %s", paths_.udhcpc.c_str(), child.error().detail.c_str());
        dhcpExitedAt_ = nowMs;
        return;
    }
    dhcp_ = std::move(child.value());
    dhcpRunning_ = true;
}

void NetworkHost::runStatic()
{
    const auto& c = config_;
    if (! validIpv4(c.address))
        staticError_ = "ADDRESS?";
    else if (! validIpv4(c.netmask))
        staticError_ = "NETMASK?";
    else if (! c.gateway.empty() && ! validIpv4(c.gateway))
        staticError_ = "GATEWAY?";
    else if (! c.dns.empty() && ! validIpv4(c.dns))
        staticError_ = "DNS?";
    if (! staticError_.empty() || ! scriptOk_)
        return;
    if (staticRunning_)
        static_.kill();
    auto child = deck::base::os::Child::spawn(
        paths_.shell, {run("net.sh").string(), "static", c.address, c.netmask, c.gateway, c.dns},
        run("static.log").string());
    if (! child)
    {
        staticError_ = "FAILED";
        return;
    }
    static_ = std::move(child.value());
    staticRunning_ = true;
}

void NetworkHost::startSsh(double nowMs)
{
    std::error_code ec;
    sshNoKey_ = ! fs::is_regular_file(paths_.sshDir / "authorized_keys", ec);
    if (sshNoKey_)
    {
        fs::create_directories(paths_.sshDir, ec); // so the folder to put the key in is there
        sshFailedAt_ = nowMs;                      // looked at again in kSshRetryMs
        return;
    }
    if (! scriptOk_)
        return;
    auto child =
        deck::base::os::Child::spawn(paths_.shell, {run("net.sh").string(), "ssh"}, sshLog().string());
    if (! child)
    {
        sshFailed_ = true;
        sshFailedAt_ = nowMs;
        return;
    }
    ssh_ = std::move(child.value());
    sshRunning_ = true;
    sshFailed_ = false;
    DECK_LOG_INFO("net", "SSH server starting (keys from %s)", paths_.sshDir.c_str());
}

void NetworkHost::stopDhcp()
{
    if (dhcpRunning_)
        dhcp_.kill();
    dhcpRunning_ = false;
}

void NetworkHost::stopSsh()
{
    if (sshRunning_)
        ssh_.kill();
    sshRunning_ = false;
    sshNoKey_ = false;
}

NetworkHost::Status NetworkHost::status() const
{
    Status s;
    for (const auto& i : deck::base::os::networkInterfaces())
        if (i.name == paths_.iface && ! (i.address == deck::base::os::Ipv4::any()))
            s.address = i.address.text();
    const std::string st = firstLine(run("status"));
    switch (config_.mode)
    {
        case Mode::Dhcp:
            if (st.rfind("bound", 0) == 0 && ! s.address.empty())
                s.network = "DHCP " + s.address;
            else if (st == "error")
                s.network = "DHCP: FAILED";
            else
                s.network = "DHCP: WAITING FOR A SERVER";
            break;
        case Mode::Static:
            if (! staticError_.empty())
                s.network = "STATIC: " + staticError_;
            else if (st == "error")
                s.network = "STATIC: FAILED";
            else
                s.network = "STATIC " + config_.address;
            break;
        case Mode::Off: s.network = s.address.empty() ? "OFF" : "OFF (" + s.address + ")"; break;
    }
    s.ssh = ! config_.ssh  ? "OFF"
            : sshNoKey_    ? "NO KEY"
            : sshFailed_   ? (sshError_.empty() ? std::string("FAILED") : "FAILED: " + sshError_)
            : sshRunning_  ? "ON"
                           : "STARTING";
    return s;
}
} // namespace app
