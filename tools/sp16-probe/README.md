# sp16-probe

A read-only look at the SP-16's system, to plan the network work (LINK port: static IP / DHCP) and a possible
USB-B console. It changes nothing on the unit.

Build: `tools/sp16-probe/build.sh` → `deliverables/unit-armel/sp16-probe` (armel, glibc 2.13, checked).

Use:
1. Copy `sp16-probe` to the stick's root, next to `autoexec.bin`.
2. Optional: plug an Ethernet cable into the LINK port (to a router or a computer) first, so the report shows a link.
3. Start the unit, plug the stick in, pick **SP-16 probe** in the boot menu. It runs for a few seconds (the screen
   shows nothing), then the boot menu comes back.
4. The stick now has `sp16-probe-report/report.txt`, `dmesg.txt` and, if the kernel has one, `config.gz`
   (plus `bootmenu.log`, which has the launcher's `runner: net:` lines).

The report holds details of your unit (MAC address, serial numbers in the kernel log): do not commit it to this
public repository.
