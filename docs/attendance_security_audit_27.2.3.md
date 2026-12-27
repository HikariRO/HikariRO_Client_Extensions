# HikariRO Client Extensions — security audit of 27.2.3.0

Date: 27 December 2026. Branch: `hro_daily_rewards_ui`.
Scope: the **original GitHub Actions ZIP and exact DLL** reported blocked by
Chrome, compared against version 27.2.1.0; static source inspection and
instrumented portable parser tests. No DLL was executed during the audit,
and no new binary was compiled, signed or substituted. The audit is not
a comprehensive Windows runtime evaluation or a malware-free guarantee.

## Exact artifact identity

| | 27.2.1.0 (comparison) | 27.2.3.0 (currently blocked) |
| --- | --- | --- |
| Source commit | 60f581fdaa7f265600f6cb202cb9364597225400 | 3039840aecaf18c18f30ffec635da0e40fec0c91 |
| Actions run | [52077416305](https://github.com/HikariRO/HikariRO_Client_Extensions/actions/runs/52077416305) | [52079482415](https://github.com/HikariRO/HikariRO_Client_Extensions/actions/runs/52079482415) |
| Artifact ID | 17962794382 | 17964375823 |
| ZIP SHA-256 | 0f65b2c638b9208e0527f80b05745659115cdc20faba4d3cc255b7814986e0be | f4b4dc82425ee182dee3c8c55a107e0ae75415396d6a74d7b64c1933aa9dc484 |
| DLL SHA-256 | 83a00bb08a0bfac607cf4dd694aabeaa9b5a25b2ab6d97a4301cecfdce92d1ec | 9c4a2c0c8ef401f0c3841d336955dde083bc4d24f0bb9a8abd510215055f9c89 |
| DLL size | 251392 bytes | 260096 bytes |

Both exact ZIPs were retrieved via the GitHub artifact API; both digests matched
GitHub's recorded artifact digest. Each archive contains one DLL and four
text reports (BUILD-INFO, SHA256SUMS, DEFENDER-REPORT, CLAMAV-REPORT). Both
extracted DLLs matched their manifests. The Windows build and independent
Linux scanner jobs succeeded, including GitHub attestation verification of
the same hash. Microsoft Defender engine 1.1.26110.10, definitions
1.467.195.0: no threats; ClamAV 1.5.5, signatures 28223: 0 infected files for
both. These are the scan results from the original CI runs, not a claim of
another fresh antivirus database update during the audit.

## PE comparison

| Check | 27.2.1 | 27.2.3 |
| --- | --- | --- |
| Architecture | PE32 i386 | PE32 i386 |
| Sections | 6 | 6 |
| Import modules | 5 | 5 |
| Imports including three Winsock ordinal imports | 176 | 191 |
| Export names | DirectDrawCreateEx, DirectDrawEnumerateExA | same |
| TLS directory | absent | absent |
| Authenticode certificate | absent | absent |
| Overlay/trailing data | 0 bytes | 0 bytes |
| Writable + executable section | none | none |
| ASLR, DEP/NX | enabled | enabled |
| CFG flag | absent | absent |

The sections (.text, .rdata, .data, .fptable, .rsrc, .reloc) retain their
permission types. Code entropy is similar: 6.66 to 6.69 bits/byte; this
is not by itself a malware determination. The file grows by 8704 bytes.
No new imported DLL module, export or embedded URL was observed. No clear
external command, registry autorun, or download-service string was found
in the ASCII/UTF-16 string inspection. These observations cannot rule out
all behavior hidden behind dynamic resolution or runtime inputs.

15 new imports, all accounted for by the preview changes:

- GDI32: GetTextExtentPoint32W, GetTextMetricsW, TextOutW.
- KERNEL32: GlobalAlloc, GlobalFree, GlobalLock, GlobalUnlock, lstrlenW.
- USER32: CloseClipboard, EmptyClipboard, OpenClipboard, ScreenToClient,
  SetClipboardData, SetCursor, wsprintfW.

The clipboard path in `hro_daily_ui.h` writes only the validated NPC map
and coordinates on an explicit click. It does not read clipboard contents
or initiate navigation. No new socket connection or new game-memory hook
was added by the preview commit. The DLL remains unsigned, and its
existing DirectDraw proxy and in-process network hooks are security-sensitive
behaviors. The precise Google detection signal is unknown.

## Source and input-handling review

The exact source files (ddraw.c, daily UI/network/protocol/visibility and
item-preview headers, tests and build workflow) were checked against GitHub
blob identities at the inspected commit. Compared with 27.2.1 the changes
are limited to item preview rendering, local itemInfo parsing, collection
art handling, version metadata, test and documentation. No new packaged
third-party dependency was introduced in this diff.

- The server remains authoritative for eligibility and delivery; the
  Attendance claim uses the existing game connection, not a custom external
  endpoint. Catalogue lengths, item IDs, days, metadata and quantities are
  bounded. The local itemInfo interpreter does not execute Lua.
- Existing network interception is limited to modules in the current
  process. The proxy loads the system DirectDraw library. Existing cooking
  UI functionality includes game-command capture/replay and keyboard
  simulation; it predates the new preview. The release logging routine is
  inactive. The reviewed source does not establish a separate telemetry
  endpoint or read clipboard content. These are source observations, not
  observed Windows runtime behavior.
- Manual code review identified legacy robustness issues to address before
  broad distribution. They are **not proof** of an exploit or the cause of
  Chrome's classification:

| Priority | Finding | Recommended remediation (preserve behavior) |
| --- | --- | --- |
| High | Local GRF/BMP readers have incomplete bounds checks when handling incorrect resource sizes and image headers. | Validate compressed/aligned sizes, file bounds, BMP header, palette, pixel offsets, dimensions and stride using checked arithmetic before decoding or calling GDI. Reject malformed files. |
| High | Resource path assembly uses unchecked concatenation into fixed MAX_PATH buffers. | Use checked path joining and reject paths that exceed the buffer. Constrain resource names to expected local asset paths. |
| Medium | Existing import-table hook processing does not fully validate mapped PE bounds or the outcome of every memory-protection change. | Validate the module's mapped image, import directory and pointer bounds; fail safely on protection errors and limit hooks to confirmed game modules where compatible. |
| Medium | DllMain loads the system DirectDraw module and starts a worker thread under the loader lock. | Defer nontrivial initialization until after loader lock, with safe one-time initialization and lifecycle handling. See [Microsoft DLL best practices](https://learn.microsoft.com/windows/win32/dlls/dynamic-link-library-best-practices). |
| Defense in depth | ASLR/NX are present, CFG is not indicated. | Evaluate the compiler/linker's control-flow protection with full client compatibility tests; no obfuscation or disabling protections. |

The first two findings are especially relevant to the newly used collection
art path, but the implementations are pre-existing in the shared resource
loader. None of these findings has been fixed in this audit-only change.
No proof-of-concept exploit was made and the Windows-specific code has not
been executed on an actual 20250604 client.

## Instrumented portable tests

On Linux/GCC, the existing item-preview and Attendance protocol/visibility
unit tests passed with AddressSanitizer and UndefinedBehaviorSanitizer.
A deterministic malformed-input campaign ran 100,000 iterations across
random/altered Lua text, markup and fragmented game-wire records (50,742
control-frame callbacks) with no sanitizer errors. Leak detection was
disabled because the audit environment uses ptrace; Linux wchar_t and
Windows WCHAR differ. This is coverage of portable parsers, not the Win32
GDI/GRF loader, network hook or DLL initialization. Reproducible test:

```sh
gcc -std=c11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer tests/security_portable_audit.c -o /tmp/hro-audit
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 /tmp/hro-audit
```

## Conclusion and review status

The audit confirms the exact files and clean original CI scan reports and
finds no evidence of an added malicious payload in the examined changes.
It does not prove a false positive, nor can it establish that this file
or any prior build is completely safe. No certificate purchase, code
obfuscation, change to Chrome protection, alternative packaging or new
distribution was performed.

A report for the exact download was submitted through the official Google
Safe Browsing URL report form; the UI displayed "Submission was successful."
There is no reclassification or clearance yet. See the [submission record](chrome_download_review.md).
Preserve the audited artifact and only distribute a future hardened version
following normal build, security verification and compatibility testing.
A full Windows runtime audit in an isolated client test environment is
still outstanding.
