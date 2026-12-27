# Client Extensions 27.2.5.0 — startup compatibility regression

Observed with 27.2.4.0: all extension windows stopped responding; internal
HRODAILY control records appeared in the game chat. The previous security
change coupled the process-wide HUD worker to the first DirectDraw export.
A client that only loads the proxy (for example with another rendering path)
never starts the common window and packet-processing worker.

The process-lifetime worker is now scheduled exactly once at DLL attachment,
without waiting on the new thread, loading libraries, inspecting hooks, or
creating windows from DllMain. Real DirectDraw loading remains lazy, restricted
to the system directory. The thread handle is closed immediately. The export
path can retry scheduling if attachment could not create the worker; it never
starts a duplicate one. /MT CRT thread notifications are retained. The worker
retries a transient initial module-snapshot failure; the existing image,
pointer, module scope and memory protection checks remain unchanged.

This is a deliberate compatibility exception to the 27.2.4 loader hardening:
CreateThread is called on attachment, but actual work is deferred and DllMain
does not wait. This is not a generally recommended pattern for arbitrary
unloadable DLLs; HikariRO's extension has a process-lifetime worker.

The Windows CI regression loads the actual resulting DLL without calling either
DirectDraw export, verifies creation of all six extension windows, and uses
a loopback socket to exercise the existing receive path with fixture control
frames and ordinary bytes. No RO binary or game server is required. Existing
portable resource/protocol tests, CFG/ASLR/DEP verification, Defender,
attestation, and independent ClamAV gates are preserved.

Real client 20250604 testing still required. No emulator protocol, attendance
configuration, UI features, game executable, or client data are changed.
