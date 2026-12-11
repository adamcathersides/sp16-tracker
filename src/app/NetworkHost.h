// The unit's network in the application (fork): the LINK port (eth0) by DHCP or a STATIC address, and an SSH server
// for debug access. UTILITY › SYSTEM › NETWORK holds the settings (net.mode DHCP / STATIC / OFF, net.ssh OFF / ON,
// text preferences net.address / net.netmask / net.gateway / net.dns); this host follows them.
//
// It uses the unit's own tools, as root (the boot menu runs apps as root): BusyBox's udhcpc (kept running, so the
// lease is renewed), ifconfig and route, and the unit's dropbear (dropbearmulti). One shell script written to the
// run folder (RAM) does the configuring: udhcpc's event script, `static` and `ssh` (script()). OFF leaves the
// interface as it is (the stock software's lease, the boot menu's 169.254.16.16 alias).
//
// SSH: key login only (-s -g), port 22, user root. The public keys come from <data>/ssh/authorized_keys (the app's
// data folder: <stick>/<id>-data/ssh/ on the unit), copied to /root/.ssh (RAM) at each start; the host key is made
// once and kept in the same folder, so the fingerprint stays the same. No key: no server (the status says so).
//
// Only the unit runs it (Bootstrap): the desktop app never changes the computer's network. Message thread only.
#pragma once

#include "deck/os/Process.h"

#include <filesystem>
#include <string>
#include <string_view>

namespace app
{
class SettingsValues;

struct NetworkPaths
{
    std::string iface = "eth0";
    std::filesystem::path runDir;  // the script, status, pid and log files (RAM)
    std::filesystem::path sshDir;  // authorized_keys and the host key (kept: the app's data folder)
    std::filesystem::path rootSsh = "/root/.ssh";
    std::string shell = "/bin/sh";
    std::string udhcpc = "/sbin/udhcpc";
    std::string dropbear = "/usr/sbin/dropbearmulti";
    std::string resolvConf = "/etc/resolv.conf";
};

class NetworkHost
{
public:
    enum class Mode
    {
        Dhcp,
        Static,
        Off
    };
    struct Config
    {
        Mode mode = Mode::Dhcp;
        bool ssh = false;
        std::string address, netmask, gateway, dns;
        bool operator== (const Config&) const = default;
    };
    struct Status
    {
        std::string address; // the interface's own IPv4 address ("" = none)
        std::string network; // "DHCP 192.168.1.20", "DHCP: WAITING FOR A SERVER", "STATIC: ADDRESS?", "OFF", ...
        std::string ssh;     // "OFF", "ON", "NO KEY", "FAILED: <its last log line>", "STARTING"
    };

    // `settings` null: tests call apply().
    NetworkHost(SettingsValues* settings, NetworkPaths paths);
    ~NetworkHost();
    NetworkHost(const NetworkHost&) = delete;
    NetworkHost& operator= (const NetworkHost&) = delete;

    // Once per UI frame: reads the settings every kReadEveryMs, applies a changed configuration, restarts a DHCP
    // client or SSH server that stopped.
    void frame(double nowMs);
    void apply(const Config& c, double nowMs);
    Status status() const;

    static Config readConfig(const SettingsValues& s);
    static bool validIpv4(std::string_view text);
    // The script's text for `p` (its paths baked in).
    static std::string script(const NetworkPaths& p);

    static constexpr double kReadEveryMs = 1000.0;
    static constexpr double kRestartAfterMs = 5000.0;  // a DHCP client that exited
    static constexpr double kSshRetryMs = 30000.0;     // an SSH server that failed

private:
    void startDhcp(double nowMs);
    void runStatic();
    void startSsh(double nowMs);
    void stopDhcp();
    void stopSsh();
    void killStale(const char* pidFile, std::string_view name) const;
    std::string statusFileText() const;
    std::filesystem::path run(const char* name) const { return paths_.runDir / name; }
    std::filesystem::path sshLog() const { return paths_.sshDir / "ssh.log"; } // on the stick: readable afterwards

    SettingsValues* settings_;
    NetworkPaths paths_;
    Config config_;
    bool applied_ = false;
    bool scriptOk_ = false;
    double lastRead_ = -1e18;
    deck::base::os::Child dhcp_, static_, ssh_;
    bool dhcpRunning_ = false, staticRunning_ = false, sshRunning_ = false;
    double dhcpExitedAt_ = -1e18, sshFailedAt_ = -1e18;
    bool sshFailed_ = false, sshNoKey_ = false;
    std::string staticError_;
    std::string sshError_; // the SSH server's last log line when it stopped
};
} // namespace app
