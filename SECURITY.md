# Security and antivirus false-positive policy

## Scope

This policy applies to the GTA V Legacy x64 release of BullyHealthRingV. The current repository does not yet build a runtime ASI, so there is no finished mod binary to scan or submit for a vendor verdict.

## Build and code requirements

- Build from the public source using the documented Windows x64 toolchain.
- Do not use executable packers, runtime code encryption, binary obfuscators, or anti-analysis/anti-debugging tricks.
- Do not add process injection, remote-thread creation, persistence, network access, or unrelated system modification. If a genuine GTA V integration requirement ever needs a sensitive API, document its exact purpose and review it before merging.
- Keep dependencies minimal and identify their origin and licence.
- Do not include third-party executables or DLLs unless their source, licence, and purpose are clear.
- Keep release builds and test builds distinguishable. Do not present test executables as the mod.
- Never store signing keys, certificates, VirusTotal API keys, or other credentials in the repository.

## Release audit

Before publishing an ASI:

1. Build the release from the reviewed source on Windows x64.
2. Run `tools/audit_release.ps1 -BinaryPath <path-to-ASI>`.
3. Review the PE architecture, Authenticode status, file version metadata, and SHA-256 output.
4. Scan the exact release file with current antivirus engines. Record the file hash, scan date, engine names, and verdicts; do not describe an unscanned file as clean.
5. For a suspected false positive, submit the exact file to the detecting vendor and request reanalysis. VirusTotal aggregates vendor verdicts; it cannot independently erase a vendor detection.

The audit script checks file identity and provenance-related metadata. It is not a malware detector and does not guarantee a zero-detection VirusTotal result.

## Authenticode

A trusted code-signing certificate may help establish publisher identity and reputation, but it does not guarantee that SmartScreen or antivirus products will accept a new file. Do not use self-signed certificates as a supposed antivirus fix. Signing will be considered only when a legitimate publisher identity and certificate are available.

## Reporting

When reporting a detection, provide the exact file SHA-256, product/engine name, detection label, scan date, and vendor case result where available. Do not upload private or unreleased binaries to public multi-engine scanning services without approval.
