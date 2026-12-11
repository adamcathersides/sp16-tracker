# src/deck/os/macos — planned

Not implemented yet (plan §13.3, decision D9). A macOS port implements every service header of `deck/os/` here,
reusing `src/deck/os/posix/` where it applies (pthread, dlopen, sockets, rename/fsync). Known differences to cover:
`WaitWord` → `os_sync_wait_on_address`, `Event`/`Poller`/`Timer` → kqueue, `Thread` real-time → time-constraint
policy / audio workgroups, `File::syncFile` → `F_FULLFSYNC`, `Paths` → `~/Library/...`.

Nothing outside `src/deck/os/macos/` and `src/deck/platforms/macos/` may change for the port.
