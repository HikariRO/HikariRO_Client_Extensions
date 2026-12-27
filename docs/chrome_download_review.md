# Chrome Safe Browsing download warning — review request

## Current incident — 27 December 2026

**Submitted.** The Google Safe Browsing report form 
(https://safebrowsing.google.com/safebrowsing/report_error/?hl=en)
displayed `Submission was successful.` after submission of the following URL
and details. This is acknowledgment of receipt, **not** a clearance,
reclassification, case identifier, guaranteed reply, or finding of a false
positive. The form is a URL-reporting channel; the artifact may require
a GitHub account to download. No temporary signed download URL, credentials,
or binary sample was supplied.

- Artifact ID: 17964375823
- Exact reported URL: https://github.com/HikariRO/HikariRO_Client_Extensions/actions/runs/52079482415/artifacts/17964375823
- Version: 27.2.3.0
- Report type: This page is safe (suspected incorrect download warning, not broad site whitelisting)
- Source: https://github.com/HikariRO/HikariRO_Client_Extensions/commit/3039840aecaf18c18f30ffec635da0e40fec0c91
- ZIP SHA-256: `f4b4dc82425ee182dee3c8c55a107e0ae75415396d6a74d7b64c1933aa9dc484`
- DLL SHA-256: `9c4a2c0c8ef401f0c3841d336955dde083bc4d24f0bb9a8abd510215055f9c89`

Exact additional details sent (788 characters):

> Chrome on Windows blocks HikariRO-Attendance-ddraw-x86.zip (v27.2.3.0) with the red 'This file is dangerous' warning. Please review this specific download, not the entire site. ZIP SHA-256: f4b4dc82425ee182dee3c8c55a107e0ae75415396d6a74d7b64c1933aa9dc484. DLL SHA-256: 9c4a2c0c8ef401f0c3841d336955dde083bc4d24f0bb9a8abd510215055f9c89. Source commit: 3039840aecaf18c18f30ffec635da0e40fec0c91 (HikariRO/HikariRO_Client_Extensions). GitHub Actions run 52079482415 verified provenance and Defender/ClamAV reported no detections. This unsigned DirectDraw proxy displays game UI and copies NPC coordinates on click. Static review found no evidence of malicious payload; code hardening remains planned. Artifact access may require GitHub sign-in. Please advise how to provide a sample if needed.

See [technical audit of 27.2.3.0](attendance_security_audit_27.2.3.md)
for independent static inspection, code review, and sanitizer tests. Keep
the original artifact available for the review. Do not alter the
payload, repackage it to avoid detection, or distribute it while flagged.
If Google requires a sample, use the authorized official review channel.
Current tests cannot establish the binary is completely safe. No signing
certificate has been purchased.

---

## Historical incident — 26 December 2026

The earlier report below was prepared but not submitted. Its hashes and
observations refer to a different build; they must not be used to
identify the current download.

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

