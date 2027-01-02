# Security policy

Vena is an active development project built on Blood, which is
pre-alpha upstream. Blood's cryptography and TLS are unaudited;
Vena inherits that status and is not production-hardened yet.
Do not use it to protect real data without your own audit.

## Reporting a vulnerability

Please report security issues privately to
**anonymous@rebirth666.com**, or via GitHub Security Advisories on
this repository (Security tab → Report a vulnerability). Open an
issue only if the problem is not sensitive. Include the Vena
version/tag, Blood version, and a minimal reproduction if you can.
Please do not disclose a vulnerability publicly before a fix is
available.

## Native code and capabilities

- `vena-sqlite` vendors the public-domain SQLite amalgamation
  (fetched with checksum verification by `scripts/fetch-sqlite.sh`)
  and links it via FFI; that is the only vendored native code.
- `vena-tls` optionally uses Blood's `tls.awslc` (AWS-LC) via FFI.
- `vena-cli` spawns `blood` subprocesses for `dev`/`build` with
  fixed argument lists, never shell strings from untrusted input.
- Packages declare the minimum capabilities they need; core `vena`
  declares `.Clock`, `.Fs`, `.Net`, and `.Random` (the last mints
  CSPRNG session and CSRF tokens).
- The `@vena/client` npm package ships zero dependencies and no
  lifecycle scripts; every shipped file is pinned by SHA-256 in
  `clients/package-manifest.json` and verified fail-closed by
  `scripts/npm-adapter.mjs`. Repository files are pinned the same
  way in `SHA256SUMS`.
