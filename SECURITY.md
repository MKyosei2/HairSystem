# Security policy

## Supported scope

Report vulnerabilities affecting the current main branch, Windows build and
runtime, native formal experiment tooling, shader assets, or release and
signing provenance. Historical research outputs are retained for provenance
and are not supported software releases. No support SLA is promised.

## Reporting a vulnerability

Use GitHub's private vulnerability reporting feature for this repository if
it is enabled: https://github.com/MKyosei2/HairSystem/security/advisories .
If unavailable, contact the repository maintainer privately via an established
contact channel and request a private reporting method. Do not post secrets,
private keys, proof-of-concept payloads or unredacted logs in public issues.
A useful report includes the commit, relevant OS/build configuration,
affected component, expected and actual behavior, and a minimal sanitized
reproduction. The maintainer will review and coordinate a fix/disclosure
when feasible. Do not perform unauthorized testing against other systems.

## Release signing and Windows trust

- Only the first-party HairSystem.exe is sent to the configured signing
  service. Third-party binaries must not be submitted or re-signed.
- Production signing requires genuine provider enrollment, a restricted
  signing policy, an independently confirmed publisher identity, a valid
  Authenticode signature and timestamp, and release-owner review.
- Keep API credentials in restricted GitHub Secrets, never in source,
  artifacts, screenshots, issue text or logs. Rotate exposed credentials.
- Verify the exact commit/tree, manifest digest, runtime inventory and
  signed executable identity before deployment.
- A valid signature, a successful CI job or a matching hash is not proof of
  Windows execution permission. Smart App Control/Application Control
  denials remain fatal. Never disable or bypass Windows security policies.
- Synthetic test fixtures and compile-only outputs are not formal
  measurements. Do not publish them as research results.

See [approved artifact admission](docs/experiments/APPROVED_ARTIFACTS.md)
and the [SignPath release contract](.github/signpath/release-contract.json).
