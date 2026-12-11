// sp16-probe: a read-only look at the SP-16's system, started from the boot menu like any app.
//
// It changes nothing on the unit. It writes what it finds to <stick>/sp16-probe-report/ (BOOTMENU_STICK; on a desktop the
// first argument, else ./sp16-probe-out) and exits; the boot menu then comes back:
//   report.txt   kernel, user, network (interfaces, addresses, routes, carrier), USB gadget state, kernel modules,
//                tools on the system (busybox applets, ifconfig / ip / udhcpc / ...), mounts, processes
//   dmesg.txt    the kernel log
//   config.gz    the kernel's build configuration, when it has /proc/config.gz
// It also prints progress to stdout, which the boot menu adds to bootmenu.log.
//
// Build: tools/sp16-probe/build.sh (armel, glibc 2.13, in the toolchain container), or `cc probe.c` for the desktop.
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/klog.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define PROBE_VERSION "0.1.2"

// ------------------------------------------------------------------------------------------- boot menu app-info note
// docs/apps.md of the boot menu: section .note.appinfo, owner APPINFO, type 1, a 128-byte header then RGBA8 pixels.
struct Pixel { uint8_t r, g, b, a; };
struct AppInfo
{
    uint32_t namesz, descsz, type;
    char owner[8];
    char magic[4];
    uint16_t format, headerSize;
    char name[48];
    char version[24];
    char id[40];
    uint16_t width, height;
    uint32_t pixelFormat;
    struct Pixel pixels[16 * 16];
};
__attribute__((section(".note.appinfo"), aligned(4), used)) static const struct AppInfo kAppInfo = {
    .namesz = 8,
    .descsz = sizeof(struct AppInfo) - 20,
    .type = 1,
    .owner = "APPINFO",
    .magic = {'A', 'I', 'N', 'F'},
    .format = 1,
    .headerSize = 128,
    .name = "SP-16 probe",
    .version = PROBE_VERSION,
    .id = "io.github.adamcathersides.sp16probe",
    .width = 16,
    .height = 16,
    .pixelFormat = 1,
    .pixels = {[0 ... 255] = {0x2f, 0x8f, 0x6f, 0xff}},
};

// ------------------------------------------------------------------------------------------------------- output
static FILE* g_report;
static char g_dir[1024];

static void say(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    printf("sp16-probe: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

static void out(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_report, fmt, ap);
    va_end(ap);
}

static void section(const char* title)
{
    out("\n==================== %s\n", title);
    fflush(g_report);
}

static void sub(const char* title) { out("\n---- %s\n", title); }

// A file's text (up to `limit` bytes), or why not.
static void catFile(const char* path, size_t limit)
{
    sub(path);
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
    {
        out("(cannot open: %s)\n", strerror(errno));
        return;
    }
    char buf[4096];
    size_t total = 0;
    ssize_t n;
    while (total < limit && (n = read(fd, buf, sizeof buf)) > 0)
    {
        fwrite(buf, 1, (size_t) n, g_report);
        total += (size_t) n;
    }
    if (total >= limit)
        out("\n(... cut at %zu bytes)\n", limit);
    else if (total > 0 && buf[(n > 0 ? n : 1) - 1] != '\n')
        out("\n");
    close(fd);
}

// One line of a small file (sysfs attributes), without its newline; "" when unreadable.
static const char* line1(const char* path, char* buf, size_t size)
{
    buf[0] = '\0';
    FILE* f = fopen(path, "re");
    if (! f)
        return buf;
    if (fgets(buf, (int) size, f))
        buf[strcspn(buf, "\n")] = '\0';
    fclose(f);
    return buf;
}

// Runs `cmd` through /bin/sh with stdout + stderr into the report; killed after `timeoutMs`.
static void run(const char* cmd, int timeoutMs)
{
    sub(cmd);
    fflush(g_report);
    int p[2];
    if (pipe(p) != 0)
    {
        out("(no pipe: %s)\n", strerror(errno));
        return;
    }
    pid_t pid = fork();
    if (pid < 0)
    {
        out("(cannot fork: %s)\n", strerror(errno));
        close(p[0]);
        close(p[1]);
        return;
    }
    if (pid == 0)
    {
        setpgid(0, 0);
        int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0)
            dup2(devnull, 0);
        dup2(p[1], 1);
        dup2(p[1], 2);
        close(p[0]);
        close(p[1]);
        execl("/bin/sh", "sh", "-c", cmd, (char*) NULL);
        _exit(127);
    }
    close(p[1]);
    struct timespec start;
    clock_gettime(CLOCK_MONOTONIC, &start);
    char buf[4096];
    size_t total = 0;
    int timedOut = 0;
    for (;;)
    {
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        long elapsed = (now.tv_sec - start.tv_sec) * 1000 + (now.tv_nsec - start.tv_nsec) / 1000000;
        if (elapsed >= timeoutMs)
        {
            timedOut = 1;
            break;
        }
        struct pollfd pfd = {p[0], POLLIN, 0};
        int r = poll(&pfd, 1, (int) (timeoutMs - elapsed));
        if (r < 0 && errno == EINTR)
            continue;
        if (r <= 0)
        {
            timedOut = r == 0;
            break;
        }
        ssize_t n = read(p[0], buf, sizeof buf);
        if (n <= 0)
            break;
        if (total < 512 * 1024)
            fwrite(buf, 1, (size_t) n, g_report);
        total += (size_t) n;
    }
    close(p[0]);
    if (timedOut)
    {
        kill(-pid, SIGKILL);
        out("\n(killed after %d ms)\n", timeoutMs);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    if (WIFEXITED(status) && WEXITSTATUS(status) != 0)
        out("(exit status %d)\n", WEXITSTATUS(status));
    else if (WIFSIGNALED(status) && ! timedOut)
        out("(signal %d)\n", WTERMSIG(status));
}

static void listDir(const char* path)
{
    sub(path);
    DIR* d = opendir(path);
    if (! d)
    {
        out("(cannot open: %s)\n", strerror(errno));
        return;
    }
    struct dirent* e;
    while ((e = readdir(d)))
        if (e->d_name[0] != '.')
            out("%s\n", e->d_name);
    closedir(d);
}

// Every *.ko below `path` (relative paths), at most `depth` folders deep.
static int walkModules(const char* path, const char* rel, int depth)
{
    DIR* d = opendir(path);
    if (! d)
        return 0;
    int count = 0;
    struct dirent* e;
    while ((e = readdir(d)))
    {
        if (e->d_name[0] == '.')
            continue;
        char full[1024], relp[1024];
        snprintf(full, sizeof full, "%s/%s", path, e->d_name);
        snprintf(relp, sizeof relp, "%s%s%s", rel, rel[0] ? "/" : "", e->d_name);
        struct stat st;
        if (lstat(full, &st) != 0)
            continue;
        if (S_ISDIR(st.st_mode) && depth > 0)
            count += walkModules(full, relp, depth - 1);
        else if (strlen(e->d_name) > 3 && strcmp(e->d_name + strlen(e->d_name) - 3, ".ko") == 0)
        {
            out("%s\n", relp);
            ++count;
        }
    }
    closedir(d);
    return count;
}

static int copyFile(const char* from, const char* to)
{
    int in = open(from, O_RDONLY | O_CLOEXEC);
    if (in < 0)
        return -1;
    int o = open(to, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (o < 0)
    {
        close(in);
        return -1;
    }
    char buf[8192];
    ssize_t n;
    int total = 0;
    while ((n = read(in, buf, sizeof buf)) > 0)
        if (write(o, buf, (size_t) n) == n)
            total += (int) n;
    fsync(o);
    close(o);
    close(in);
    return total;
}

// ------------------------------------------------------------------------------------------------------ sections
static void whoAndWhat(void)
{
    section("SYSTEM");
    struct utsname u;
    if (uname(&u) == 0)
        out("uname: %s %s %s %s %s\n", u.sysname, u.nodename, u.release, u.version, u.machine);
    out("uid %d euid %d gid %d\n", (int) getuid(), (int) geteuid(), (int) getgid());
    char cwd[512];
    out("cwd: %s\n", getcwd(cwd, sizeof cwd) ? cwd : "?");
    sub("environment (BOOTMENU_*, PATH)");
    extern char** environ;
    for (char** e = environ; *e; ++e)
        if (strncmp(*e, "BOOTMENU_", 9) == 0 || strncmp(*e, "PATH=", 5) == 0)
            out("%s\n", *e);
    catFile("/proc/version", 4096);
    catFile("/proc/cmdline", 4096);
    catFile("/proc/cpuinfo", 16384);
    catFile("/proc/meminfo", 8192);
    catFile("/proc/uptime", 256);
    catFile("/etc/issue", 4096);
    catFile("/etc/os-release", 4096);
    catFile("/etc/debian_version", 256);
    catFile("/etc/inittab", 16384);
    listDir("/etc/init.d");
    catFile("/etc/rc.local", 16384);
    catFile("/proc/mounts", 16384);
    catFile("/proc/filesystems", 8192);
    run("df", 3000);
}

static void network(void)
{
    section("NETWORK");
    sub("/sys/class/net");
    DIR* d = opendir("/sys/class/net");
    if (! d)
        out("(cannot open: %s)\n", strerror(errno));
    else
    {
        struct dirent* e;
        while ((e = readdir(d)))
        {
            if (e->d_name[0] == '.')
                continue;
            static const char* const attrs[] = {"address", "operstate", "carrier", "speed", "duplex", "mtu",
                                                "flags",   "type",      "ifindex"};
            out("%s:", e->d_name);
            for (size_t i = 0; i < sizeof attrs / sizeof attrs[0]; ++i)
            {
                char path[512], buf[256];
                snprintf(path, sizeof path, "/sys/class/net/%s/%s", e->d_name, attrs[i]);
                out(" %s=%s", attrs[i], line1(path, buf, sizeof buf));
            }
            char link[512], target[512];
            snprintf(link, sizeof link, "/sys/class/net/%s/device/driver", e->d_name);
            ssize_t n = readlink(link, target, sizeof target - 1);
            target[n > 0 ? n : 0] = '\0';
            out(" driver=%s\n", n > 0 ? (strrchr(target, '/') ? strrchr(target, '/') + 1 : target) : "");
        }
        closedir(d);
    }

    sub("getifaddrs (IPv4)");
    struct ifaddrs* list = NULL;
    if (getifaddrs(&list) != 0)
        out("(failed: %s)\n", strerror(errno));
    else
    {
        for (struct ifaddrs* a = list; a; a = a->ifa_next)
        {
            if (! a->ifa_addr || a->ifa_addr->sa_family != AF_INET)
                continue;
            char addr[64] = "", mask[64] = "";
            inet_ntop(AF_INET, &((struct sockaddr_in*) a->ifa_addr)->sin_addr, addr, sizeof addr);
            if (a->ifa_netmask)
                inet_ntop(AF_INET, &((struct sockaddr_in*) a->ifa_netmask)->sin_addr, mask, sizeof mask);
            out("%s: %s netmask %s%s%s\n", a->ifa_name, addr, mask, (a->ifa_flags & IFF_UP) ? " UP" : "",
                (a->ifa_flags & IFF_RUNNING) ? " RUNNING" : "");
        }
        freeifaddrs(list);
    }
    catFile("/proc/net/dev", 8192);
    catFile("/proc/net/route", 8192);
    catFile("/proc/net/arp", 8192);
    catFile("/proc/net/if_inet6", 8192);
    catFile("/proc/net/udp", 16384);
    catFile("/proc/net/tcp", 16384);
    catFile("/etc/network/interfaces", 8192);
    catFile("/etc/resolv.conf", 4096);
    catFile("/etc/hosts", 4096);
    catFile("/etc/hostname", 256);
    run("ifconfig -a", 3000);
    run("ip addr", 3000);
    run("ip route", 3000);
    run("route -n", 3000);
    run("ethtool eth0", 3000);
    run("mii-tool -v eth0", 3000);
}

static void usb(void)
{
    section("USB GADGET (the USB-B port)");
    listDir("/sys/class/udc");
    DIR* d = opendir("/sys/class/udc");
    if (d)
    {
        struct dirent* e;
        while ((e = readdir(d)))
        {
            if (e->d_name[0] == '.')
                continue;
            char path[512], buf[256];
            snprintf(path, sizeof path, "/sys/class/udc/%s/state", e->d_name);
            out("%s state=%s\n", e->d_name, line1(path, buf, sizeof buf));
        }
        closedir(d);
    }
    listDir("/sys/kernel/config");
    listDir("/sys/kernel/config/usb_gadget");
    catFile("/root/pdj/usb_gadget.sh", 32768);
    listDir("/sys/bus/usb/devices");
    run("lsusb", 3000);
}

static void modules(void)
{
    section("KERNEL MODULES");
    catFile("/proc/modules", 16384);
    listDir("/sys/module");
    struct utsname u;
    uname(&u);
    char path[512];
    snprintf(path, sizeof path, "/lib/modules/%s", u.release);
    listDir(path);
    sub("*.ko files below /lib/modules (any release)");
    int n = walkModules("/lib/modules", "", 8);
    out("(%d modules)\n", n);
    snprintf(path, sizeof path, "/lib/modules/%s/modules.dep", u.release);
    catFile(path, 65536);
    // Modules shipped elsewhere (Pioneer's own folders).
    sub("*.ko files below /root and /usr/local");
    n = walkModules("/root", "/root", 4) + walkModules("/usr/local", "/usr/local", 4);
    out("(%d modules)\n", n);
}

static void tools(void)
{
    section("TOOLS");
    static const char* const names[] = {
        "sh",      "bash",       "busybox", "ifconfig", "ip",       "route",   "udhcpc",  "dhclient", "dhcpcd",
        "zcip",    "avahi-autoipd", "ethtool", "mii-tool", "ping",  "telnetd", "dropbear", "sshd",   "getty",
        "login",   "modprobe",   "insmod",  "rmmod",    "lsmod",    "mount",   "nc",      "wget",     "curl",
        "tftp",    "inetd",      "httpd",   "ntpd",     "ntpdate",  "hwclock", "stty",    "strace",   "gdbserver",
    };
    static const char* const dirs[] = {"/bin", "/sbin", "/usr/bin", "/usr/sbin", "/usr/local/bin", "/usr/local/sbin",
                                       "/root/pdj"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i)
    {
        out("%-14s", names[i]);
        int found = 0;
        for (size_t k = 0; k < sizeof dirs / sizeof dirs[0]; ++k)
        {
            char path[256], target[256];
            snprintf(path, sizeof path, "%s/%s", dirs[k], names[i]);
            struct stat st;
            if (lstat(path, &st) != 0)
                continue;
            found = 1;
            ssize_t n = S_ISLNK(st.st_mode) ? readlink(path, target, sizeof target - 1) : -1;
            target[n > 0 ? n : 0] = '\0';
            out(" %s%s%s", path, n > 0 ? " -> " : "", target);
        }
        out("%s\n", found ? "" : " (none)");
    }
    run("busybox", 3000);
    run("busybox --list", 3000);
    listDir("/root");
    listDir("/root/pdj");
    listDir("/usr/local/pdj");
}

// The tracker's network (app/NetworkHost): the unit's dropbear and the logs a tracker run left on the RAM disk.
static void sshAndNet(void)
{
    section("SSH / TRACKER NETWORK");
    run("ls -la /usr/sbin/dropbear* /usr/bin/dropbear* /usr/bin/dbclient /usr/bin/scp 2>&1", 3000);
    run("/usr/sbin/dropbearmulti", 3000);
    run("/usr/sbin/dropbear -h", 3000);
    run("/usr/sbin/dropbearmulti dropbearkey -h", 3000);
    run("grep -E '^root:' /etc/passwd; ls -la /root /root/.ssh", 3000);
    run("for f in /tmp/bootmenu/run/*/net/* /tmp/*/net/*; do [ -f \"$f\" ] || continue; "
        "echo \"== $f\"; cat \"$f\"; echo; done", 3000);
    run("ls -la \"$BOOTMENU_STICK\"/*-data/*/ssh 2>&1; cat \"$BOOTMENU_STICK\"/*-data/*/ssh/ssh.log 2>&1", 3000);
    run("ps | grep -E 'dropbear|udhcpc' | grep -v grep", 3000);
}

static void processes(void)
{
    section("PROCESSES");
    DIR* d = opendir("/proc");
    if (! d)
        return;
    struct dirent* e;
    while ((e = readdir(d)))
    {
        if (e->d_name[0] < '0' || e->d_name[0] > '9')
            continue;
        char path[512], buf[1024];
        snprintf(path, sizeof path, "/proc/%s/cmdline", e->d_name);
        int fd = open(path, O_RDONLY | O_CLOEXEC);
        if (fd < 0)
            continue;
        ssize_t n = read(fd, buf, sizeof buf - 1);
        close(fd);
        if (n <= 0)
        {
            char comm[256];
            snprintf(path, sizeof path, "/proc/%s/comm", e->d_name);
            out("%6s [%s]\n", e->d_name, line1(path, comm, sizeof comm));
            continue;
        }
        for (ssize_t i = 0; i < n - 1; ++i)
            if (buf[i] == '\0')
                buf[i] = ' ';
        buf[n] = '\0';
        out("%6s %s\n", e->d_name, buf);
    }
    closedir(d);
}

static void kernelLog(void)
{
    char path[1100];
    snprintf(path, sizeof path, "%s/dmesg.txt", g_dir);
    int size = klogctl(10, NULL, 0); // SYSLOG_ACTION_SIZE_BUFFER
    if (size <= 0)
        size = 1 << 17;
    char* buf = malloc((size_t) size);
    int n = buf ? klogctl(3, buf, size) : -1; // SYSLOG_ACTION_READ_ALL
    FILE* f = fopen(path, "we");
    if (f)
    {
        if (n > 0)
            fwrite(buf, 1, (size_t) n, f);
        else
            fprintf(f, "(klogctl failed: %s)\n", strerror(errno));
        fflush(f);
        fsync(fileno(f));
        fclose(f);
    }
    free(buf);
    say("kernel log: %d bytes", n);
}

// ------------------------------------------------------------------------------------------------------------ main
int main(int argc, char** argv)
{
    const char* stick = getenv("BOOTMENU_STICK");
    if (argc > 1)
        snprintf(g_dir, sizeof g_dir, "%s", argv[1]);
    else if (stick && *stick)
        snprintf(g_dir, sizeof g_dir, "%s/sp16-probe-report", stick); // not <stick>/sp16-probe: that is the program
    else
        snprintf(g_dir, sizeof g_dir, "sp16-probe-out");
    mkdir(g_dir, 0755);
    char path[1100];
    snprintf(path, sizeof path, "%s/report.txt", g_dir);
    g_report = fopen(path, "we");
    if (! g_report && access("/root/data", W_OK) == 0) // the boot menu's data folder for this app, on the stick too
    {
        say("cannot write %s (%s): using /root/data", path, strerror(errno));
        snprintf(g_dir, sizeof g_dir, "/root/data");
        snprintf(path, sizeof path, "%s/report.txt", g_dir);
        g_report = fopen(path, "we");
    }
    if (! g_report)
    {
        say("cannot write %s: %s", path, strerror(errno));
        return 1;
    }
    say("version %s, writing %s", PROBE_VERSION, g_dir);
    time_t now = time(NULL);
    out("sp16-probe %s, %s", PROBE_VERSION, ctime(&now));

    whoAndWhat();
    say("system done");
    network();
    say("network done");
    usb();
    say("usb done");
    modules();
    say("modules done");
    tools();
    say("tools done");
    sshAndNet();
    say("ssh done");
    processes();
    kernelLog();

    snprintf(path, sizeof path, "%s/config.gz", g_dir);
    int cfg = copyFile("/proc/config.gz", path);
    section("END");
    out("config.gz: %s\n", cfg > 0 ? "copied" : "none (/proc/config.gz missing)");
    fflush(g_report);
    fsync(fileno(g_report));
    fclose(g_report);
    sync();
    say("done");
    return 0;
}
