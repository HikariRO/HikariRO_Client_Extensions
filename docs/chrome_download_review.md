# Chrome Safe Browsing download warning — review request

Status: **prepared, not submitted**. The warning was observed in the affected
user's Chrome browser. The repository is public, but the file is a GitHub
Actions artifact, not a download hosted on our own verified website.
A site-level Search Console review is not available for GitHub's domain.
Submit the report from the affected Chrome installation using **Help →
Report an issue** (include the warning screenshot and download URL if
available). If Chrome offers its own additional security check, use it;
do not disable Safe Browsing. The Chrome feedback report does not guarantee
a response or reclassification.

Official instructions: https://support.google.com/chrome/answer/95315?hl=en
and https://support.google.com/chrome/answer/6261569?hl=en

## Report text (English)

**Subject: Suspected false-positive dangerous-download warning for HikariRO Client Extensions**

Chrome displayed "This file is dangerous" when downloading the public
HikariRO Client Extensions test build from GitHub Actions on 26 December
2026. We request a review of this specific artifact's download verdict.

- Artifact name: HikariRO-Attendance-ddraw-x86.zip
- Original build: https://github.com/HikariRO/HikariRO_Client_Extensions/actions/runs/52020342865
- Artifact ID: 17939173887
- Exact artifact URL: https://github.com/HikariRO/HikariRO_Client_Extensions/actions/runs/52020342865/artifacts/17939173887
- Source commit: https://github.com/HikariRO/HikariRO_Client_Extensions/commit/175586f4055d9edd3e46bb3d808a53f1b9a497c1
- ZIP SHA-256: 15997fea3cb32b42bea2d05c9347d5633fd5a840129234daba9a89ee8d1a3546
- Extracted ddraw.dll SHA-256: c7beb640f8a8bfe399b4ade968edf016ca6e5c0299d6f5526a2483ef5fa694f5
- Independent security audit: https://github.com/HikariRO/HikariRO_Client_Extensions/actions/runs/52022024028

The artifact contains one unsigned x86 Windows DLL. It is a client
extension with publicly available source for the HikariRO game, intentionally
installed by the user next to the game executable. It provides game-specific
user interfaces and uses a DirectDraw proxy and in-process hooks for the
game client. The flagged commit changes the attendance item information
display and reward metadata parser only, with no new hooks, memory
manipulation or networking APIs. The previous and flagged binaries have
identical import tables and export names. Microsoft Defender (engine
1.1.26110.10, signatures 1.467.189.0) reported no threats in either original
DLL, and ClamAV 1.5.5 with updated official signatures reported zero infected
files. We verified the original GitHub artifact digests and extracted DLL
hashes before scanning; the files were not executed.

We understand that clean scans are not conclusive and ask Google to review
the exact identified artifact rather than whitelist a broad website or
disable download protection. Thank you.

## Follow-up

The current test build workflow now includes a product version resource,
a SHA-256 manifest, GitHub build provenance, and automated Defender and
ClamAV checks. This improves verification of new builds; it does not change
the old artifact and is not an assertion that Google has cleared it.
