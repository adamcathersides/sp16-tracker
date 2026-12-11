// app::NetworkHost (fork): SYSTEM › NETWORK's settings reach the unit's tools — DHCP (udhcpc + the event script),
// STATIC (ifconfig / route / resolv.conf) and the SSH server (dropbear, key login only). The unit's tools are
// stand-ins here (shell scripts logging their arguments, found through PATH and NetworkPaths), so nothing touches
// this computer's network.
#include "app/NetworkHost.h"
#include "app/SettingsValues.h"
#include "deck/os/Time.h"

#include <catch_amalgamated.hpp>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <thread>

using app::NetworkHost;
namespace fs = std::filesystem;

namespace
{
std::string slurp(const fs::path& p)
{
    std::ifstream f(p);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

void writeExe(const fs::path& p, const std::string& text)
{
    std::ofstream(p) << text;
    fs::permissions(p, fs::perms::owner_all);
}

// A stand-in dropbearmulti: `dropbearkey` (after -f FILE is parsed into F) and `dropbear` run the given shell lines.
std::string multi(const std::string& log, const std::string& key, const std::string& server)
{
    return "#!/bin/sh\nn=$(basename \"$0\")\n"
           "[ \"$n\" = dropbearmulti ] && { echo 'Dropbear multi-purpose version 2012.55'; "
           "echo \"'dropbear' - the Dropbear server\"; echo \"'scp' - secure copy\"; exit 1; }\n"
           "echo \"$n $*\" >> '" + log + "'\n"
           "while [ $# -gt 0 ]; do [ \"$1\" = -f ] && F=$2; shift; done\n"
           "case $n in dropbearkey) " + key + ";; dropbear) " + server + ";; esac\n";
}

// A folder with stand-ins of the unit's tools; PATH finds its ifconfig / route.
struct Rig
{
    fs::path dir;
    app::NetworkPaths paths;
    fs::path log;

    Rig()
    {
        dir = fs::temp_directory_path() /
              ("net-host-" + std::to_string(deck::base::os::processId()) + "-" +
               std::to_string(deck::base::os::monotonicNs()));
        fs::create_directories(dir / "bin");
        log = dir / "calls.log";
        const std::string L = log.string();
        writeExe(dir / "bin" / "ifconfig", "#!/bin/sh\necho \"ifconfig $*\" >> '" + L + "'\n");
        // `route del` fails (nothing left to delete), so the script's delete loop ends.
        writeExe(dir / "bin" / "route",
                 "#!/bin/sh\necho \"route $*\" >> '" + L + "'\n[ \"$1\" = del ] && exit 1\nexit 0\n");
        // udhcpc: the events a server's answer brings, then it stays (as -f does).
        writeExe(dir / "bin" / "udhcpc",
                 "#!/bin/sh\necho \"udhcpc $*\" >> '" + L + "'\n"
                 "while [ $# -gt 0 ]; do [ \"$1\" = -s ] && S=$2; [ \"$1\" = -i ] && I=$2; shift; done\n"
                 "interface=$I \"$S\" deconfig\n"
                 "interface=$I ip=10.0.0.7 subnet=255.255.255.0 router=10.0.0.1 dns='10.0.0.1 9.9.9.9' domain=lan "
                 "\"$S\" bound\n"
                 "exec sleep 30\n");
        // A multi-call binary as old as the unit's: the program is the name it runs as (a symlink); run under its
        // own name it only prints its list.
        writeExe(dir / "bin" / "dropbearmulti", multi(L, "echo hostkey > \"$F\"; exit 0", "exec sleep 30"));
        const char* path = std::getenv("PATH");
        ::setenv("PATH", ((dir / "bin").string() + ":" + (path != nullptr ? path : "/usr/bin:/bin")).c_str(), 1);
        paths.iface = "lo"; // status() reads the address from the interface: loopback is everywhere
        paths.runDir = dir / "run";
        paths.sshDir = dir / "data" / "ssh";
        paths.rootSsh = dir / "root-ssh";
        paths.udhcpc = (dir / "bin" / "udhcpc").string();
        paths.dropbear = (dir / "bin" / "dropbearmulti").string();
        paths.resolvConf = (dir / "resolv.conf").string();
    }
    ~Rig()
    {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
};

// Frames until `done` (real time: the stand-ins run as processes), at most ~5 s.
bool until(NetworkHost& h, const std::function<bool()>& done)
{
    for (int i = 0; i < 250; ++i)
    {
        h.frame(static_cast<double>(deck::base::os::monotonicNs()) / 1e6);
        if (done())
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
}

bool has(const fs::path& file, const std::string& text)
{
    return slurp(file).find(text) != std::string::npos;
}
} // namespace

TEST_CASE("network host: IPv4 addresses are checked")
{
    CHECK(NetworkHost::validIpv4("192.168.1.50"));
    CHECK(NetworkHost::validIpv4("0.0.0.0"));
    CHECK(NetworkHost::validIpv4("255.255.255.255"));
    CHECK_FALSE(NetworkHost::validIpv4(""));
    CHECK_FALSE(NetworkHost::validIpv4("192.168.1"));
    CHECK_FALSE(NetworkHost::validIpv4("192.168.1.256"));
    CHECK_FALSE(NetworkHost::validIpv4("192.168..1"));
    CHECK_FALSE(NetworkHost::validIpv4("192.168.1.1."));
    CHECK_FALSE(NetworkHost::validIpv4("1.2.3.4.5"));
    CHECK_FALSE(NetworkHost::validIpv4("1.2.3.1234"));
    CHECK_FALSE(NetworkHost::validIpv4("a.b.c.d"));
}

TEST_CASE("network host: the settings and their defaults (DHCP, SSH off)")
{
    app::SettingsValues s;
    REQUIRE(s.spec("net.mode") != nullptr);
    REQUIRE(s.spec("net.ssh") != nullptr);
    auto c = NetworkHost::readConfig(s);
    CHECK(c.mode == NetworkHost::Mode::Dhcp);
    CHECK_FALSE(c.ssh);
    s.set("net.mode", 0, 1);
    s.set("net.ssh", 0, 1);
    s.setText("net.address", "192.168.1.50");
    s.setText("net.netmask", "255.255.255.0");
    c = NetworkHost::readConfig(s);
    CHECK(c.mode == NetworkHost::Mode::Static);
    CHECK(c.ssh);
    CHECK(c.address == "192.168.1.50");
    CHECK(c.netmask == "255.255.255.0");
    s.set("net.mode", 0, 2);
    CHECK(NetworkHost::readConfig(s).mode == NetworkHost::Mode::Off);
}

TEST_CASE("network host: DHCP runs udhcpc, whose script sets the address, the route and the name servers")
{
    Rig rig;
    NetworkHost h(nullptr, rig.paths);
    h.apply({}, 0);
    const bool bound = until(h, [&] { return h.status().network.rfind("DHCP 127.0.0.1", 0) == 0; });
    INFO(h.status().network << " / log: " << slurp(rig.log) << " / status: " << slurp(rig.paths.runDir / "status") << " / udhcpc: " << slurp(rig.paths.runDir / "udhcpc.log"));
    REQUIRE(bound);
    CHECK(has(rig.log, "udhcpc -f -i lo -s "));
    CHECK(has(rig.log, "ifconfig lo 0.0.0.0 up"));                       // deconfig
    CHECK(has(rig.log, "ifconfig lo 10.0.0.7 netmask 255.255.255.0 up")); // bound
    CHECK(has(rig.log, "route add default gw 10.0.0.1 dev lo"));
    CHECK(slurp(rig.paths.resolvConf) == "search lan\nnameserver 10.0.0.1\nnameserver 9.9.9.9\n");
    CHECK(h.status().ssh == "OFF");
}

TEST_CASE("network host: STATIC checks the addresses, then sets them")
{
    Rig rig;
    NetworkHost h(nullptr, rig.paths);
    NetworkHost::Config c;
    c.mode = NetworkHost::Mode::Static;
    c.address = "192.168.1.300";
    c.netmask = "255.255.255.0";
    h.apply(c, 0);
    CHECK(h.status().network == "STATIC: ADDRESS?");
    c.address = "192.168.1.50";
    c.gateway = "192.168.1.1";
    c.dns = "192.168.1.1";
    h.apply(c, 1);
    REQUIRE(until(h, [&] { return has(rig.paths.runDir / "status", "static 192.168.1.50"); }));
    CHECK(h.status().network == "STATIC 192.168.1.50");
    CHECK(has(rig.log, "ifconfig lo 192.168.1.50 netmask 255.255.255.0 up"));
    CHECK(has(rig.log, "route add default gw 192.168.1.1 dev lo"));
    CHECK(slurp(rig.paths.resolvConf) == "nameserver 192.168.1.1\n");
    CHECK_FALSE(has(rig.log, "udhcpc"));
}

TEST_CASE("network host: OFF leaves the interface alone")
{
    Rig rig;
    NetworkHost h(nullptr, rig.paths);
    NetworkHost::Config c;
    c.mode = NetworkHost::Mode::Off;
    h.apply(c, 0);
    for (int i = 0; i < 10; ++i)
        h.frame(i * 1000.0);
    CHECK_FALSE(fs::exists(rig.log));
    CHECK(h.status().network.rfind("OFF", 0) == 0);
}

TEST_CASE("network host: SSH needs a key, then runs dropbear with key login only")
{
    Rig rig;
    NetworkHost h(nullptr, rig.paths);
    NetworkHost::Config c;
    c.mode = NetworkHost::Mode::Off;
    c.ssh = true;
    h.apply(c, 0);
    CHECK(h.status().ssh == "NO KEY");
    CHECK(fs::is_directory(rig.paths.sshDir)); // the folder to put the key in

    // A key saved on a computer that ends lines with CR LF.
    std::ofstream(rig.paths.sshDir / "authorized_keys") << "ssh-rsa AAAAB3Nza test@pc\r\n";
    c.ssh = false;
    h.apply(c, 1);
    c.ssh = true;
    h.apply(c, 2);
    REQUIRE(until(h, [&] { return has(rig.log, "dropbear -F"); }));
    CHECK(h.status().ssh == "ON");
    // The host key is made in RAM (FAT has no Unix permissions) and a copy kept on the stick.
    const auto ramKey = (rig.paths.rootSsh / "dropbear_rsa_host_key").string();
    CHECK(has(rig.log, "dropbearkey -t rsa -s 2048 -f " + ramKey));
    CHECK(has(rig.log, "dropbear -F -E -s -g -r " + ramKey + " -p 22"));
    CHECK(slurp(rig.paths.rootSsh / "authorized_keys") == "ssh-rsa AAAAB3Nza test@pc\n");
    CHECK(slurp(rig.paths.sshDir / "dropbear_rsa_host_key") == "hostkey\n"); // kept beside the keys
    CHECK(has(rig.paths.sshDir / "ssh.log", "Dropbear multi-purpose version")); // the log is on the stick

    c.ssh = false;
    h.apply(c, 3);
    CHECK(h.status().ssh == "OFF");
}

TEST_CASE("network host: a failing SSH server shows its reason, and no dropbearkey means -R")
{
    Rig rig;
    // A dropbear without dropbearkey that refuses to start.
    writeExe(rig.dir / "bin" / "dropbearmulti",
             multi(rig.log.string(), "echo 'unknown program dropbearkey' >&2; exit 1",
                   "echo 'dropbear: unknown argument -X' >&2; exit 1"));
    fs::create_directories(rig.paths.sshDir);
    std::ofstream(rig.paths.sshDir / "authorized_keys") << "ssh-rsa AAAA x\n";
    NetworkHost h(nullptr, rig.paths);
    NetworkHost::Config c;
    c.mode = NetworkHost::Mode::Off;
    c.ssh = true;
    h.apply(c, 0);
    REQUIRE(until(h, [&] { return h.status().ssh.rfind("FAILED", 0) == 0; }));
    CHECK(h.status().ssh == "FAILED: dropbear: unknown argument -X");
    CHECK(has(rig.log, "dropbear -F -E -s -g -R -p 22"));
    CHECK(has(rig.paths.sshDir / "ssh.log", "no dropbearkey: the server makes its own host key (-R)"));
}
