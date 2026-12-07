# SignPath release setup — project-side configuration

[release-contract.json](release-contract.json) is the repository's CI
contract. It is not a provider-side import file. Actual enrollment,
organization, artifact configuration, trusted build system, approval policy
and credentials must be configured in the SignPath service by the project
owner. No project, certificate or production access is provisioned by this
file. The service's current terms and supported configuration syntax must be
confirmed during enrollment.

## Project owner checklist

- Review the complete repository history for private material and secrets,
  and confirm the rights to distribute the MIT-licensed software.
- Apply at https://signpath.org/; confirm actual acceptance and zero-cost
  production signing before proceeding. No paid fallback is configured.
- Configure trusted GitHub builds restricted to MKyosei2/HairSystem main
  and the approved Windows workflow; require authorized reviewers as
  appropriate. The artifact configuration receives a ZIP containing
  HairSystem.exe at its root and returns the Authenticode-signed and
  timestamped HairSystem.exe at its root. Do not sign other binaries.
- Configure GitHub environment signpath-release with appropriate deployment
  branch restrictions and reviewer controls supported by the account.
  CODEOWNERS is not sufficient to enforce them.
- Configure the single scoped Secret SIGNPATH_API_TOKEN and the six
  Variables in release-contract.json. Only set
  SIGNPATH_FREE_PROGRAM_APPROVED=true after actual free-program approval.
  Obtain SIGNPATH_SIGNER_THUMBPRINT independently from the approved production
  certificate; do not extract the expected value from an untrusted download.
  Never commit credentials or paste tokens into public discussions.
- After the source tests pass, dispatch Windows Build and Test on main with
  run_signpath_release enabled. The workflow checks enrollment settings,
  builds one fresh formal executable, submits only that image using the
  pinned SignPath action, verifies the returned publisher/timestamp and PE
  payload, then uploads a release candidate. No measurement executable is
  launched by the release job.
- Review the release and request independently. Deploy only the approved
  runtime inventory to a clean matching checkout and use ApprovedArtifact
  mode. Preserve prior frozen sessions; do not rebuild or re-sign the
  approved binary. Verify actual Windows execution admission, Qualification,
  and the formal 90-run suite before asserting research results.

See [the full deployment and verification procedure](../../docs/experiments/APPROVED_ARTIFACTS.md).
