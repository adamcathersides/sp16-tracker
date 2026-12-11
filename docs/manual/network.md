---
title: Network and SSH
nav_order: 12
---

# Network and SSH (the LINK port)

The **LINK** port on the back of the SP-16 is an Ethernet port. The tracker sets it up by itself (DHCP, the
default) or with an address you give it (STATIC), and it can run an **SSH server** for debug access: a shell on the
unit from a computer on the same network.

The settings are in **UTILITY › SYSTEM › NETWORK** (SHIFT + HOME, then SYSTEM). They are on the SP-16 only: the
desktop app leaves the computer's network alone.

| Row | |
|---|---|
| **NETWORK** | **DHCP** (default): the address comes from your router, and is renewed while the app runs. **STATIC**: the addresses below. **OFF**: the app leaves the port as it is. |
| **STATUS** | `DHCP 192.168.1.20` once the router answered; `DHCP: WAITING FOR A SERVER` without a cable or router. |
| **ADDRESS / NETMASK / GATEWAY / DNS** | STATIC only: push to type the address with the keyboard. GATEWAY and DNS may stay empty. |
| **SSH SERVER** | **OFF** (default) / **ON**. |
| **SSH** | `ON  ssh root@192.168.1.20`, `NO KEY` (see below), `FAILED`. |

Plug the cable in before or after starting the app; DHCP keeps asking until a router answers. The boot menu also
gives the port the fixed address **169.254.16.16** (a direct cable to a computer works with that).

## SSH: debug access

SSH logs in as **root** with a **key only** (no password logins). Anyone holding the private key can do anything on
the unit while SSH SERVER is ON, so keep it OFF when you are not using it, and only on a network you trust.

1. On your computer, make an **RSA** key for the unit (the unit's SSH server is old: it does not know newer key
   types):

   ```bash
   ssh-keygen -t rsa -b 4096 -f ~/.ssh/sp16 -C sp16
   ```

2. Copy the **public** key `~/.ssh/sp16.pub` to the stick as
   `sp16-tracker-data/sp16-tracker/ssh/authorized_keys` (one key per line; more keys may follow). The folder is
   made the first time SSH SERVER is turned ON.
3. On the unit: UTILITY › SYSTEM › **SSH SERVER ON**. The first start makes the unit's host key (a few seconds) and
   keeps it in the same folder, so the unit's fingerprint stays the same.
4. Connect, with the address from the SSH row. The unit's SSH server is **dropbear 0.52**: it only speaks an old key
   exchange (`diffie-hellman-group1-sha1`) and the old `ssh-rsa` signature, which current OpenSSH turns off, so
   allow them for this host:

   ```bash
   ssh -i ~/.ssh/sp16 -o IdentitiesOnly=yes -o KexAlgorithms=+diffie-hellman-group1-sha1 \
       -o HostKeyAlgorithms=+ssh-rsa -o PubkeyAcceptedAlgorithms=ssh-rsa root@192.168.1.20
   ```

   Or once in `~/.ssh/config`, then `ssh sp16` (and `scp file sp16:/tmp/`):

   ```
   Host sp16
       HostName 192.168.1.20
       User root
       IdentityFile ~/.ssh/sp16
       IdentitiesOnly yes
       KexAlgorithms +diffie-hellman-group1-sha1
       HostKeyAlgorithms +ssh-rsa
       PubkeyAcceptedAlgorithms ssh-rsa
   ```

   These old algorithms are weak by today's standards: another reason to keep SSH SERVER OFF when not in use.

An SSH session starts with a short `PATH`: `export PATH=/sbin:/usr/sbin:/bin:/usr/bin` gives you `ifconfig`, `ip`
and the rest.

What is where on the unit: the root file system, `/etc` and `/tmp` are in RAM (gone at power-off); the stick is
`/media/usb1/sda1` and the app's data folder `/root/data`; the tools are BusyBox's.

If the SSH row says FAILED (it shows the last line of the reason), or a login is refused, the server's own messages are
on the stick in `sp16-tracker-data/sp16-tracker/ssh/ssh.log`.
