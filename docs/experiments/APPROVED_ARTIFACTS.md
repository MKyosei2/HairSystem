# Formal approved artifact admission (70.32, single-image main)

Current main uses one Release x64 formal image, `bin/Release/HairSystem/HairSystem.exe`.
The authorized release owner supplies a v2 manifest, its independently communicated
SHA-256, the independently authorized signer thumbprint and the original
formal_release_build.log. The manifest binds the exact main commit and source tree,
formal build and Step0 flags, approval reference, build log digest and all runtime
.exe/.dll/.cso/.hlsl files in the standard Release directory. It must contain exactly
one .exe. Use `tools/signing/New-FormalSignedRelease.ps1` on an authorized release
host. Deploy the approved files without modifying them. No approval is inferred
from a local hash, certificate or Authenticode result.

Required manifest identifiers: schema = hairsystem-approved-artifacts-v2;
executableTopology = single-image-v1. Other fields retain their names below.
Do not convert a v1 manifest into v2 or reuse the historical native image.
Both logical roles must have the same approved SHA-256. Prepare verifies the
original signed bytes; Asset copies provenance and verifies those same bytes.
The FIXED runner still performs ordinary OS admission, qualification, 90-run
evidence checks and archive verification. If execution is denied, stop and
consult the policy owner or use an independently permitted research host.

LocalBuild and LocalResearch also build once in Prepare; LocalResearch is
only for hosts already authorized to run unsigned research programs. No
mode changes or weakens policy.

## Smart App Control and publisher signing

The 2026-12-07 measurement host reported Smart App Control On and blocked a
locally self-issued test-signed image with native error 4551. The project
now refuses LocalBuild with a self-issued selected signer, and LocalResearch,
when Smart App Control is On, before a formal rebuild. This is a conservative
project preflight, not a claim that all unsigned Windows applications are
blocked. Unknown policy state is not permission. No automatic fallback,
re-signing, alternate loader, or policy modification is performed.

ApprovedArtifact requires a non-self-issued publisher certificate, a valid
Authenticode signature and a timestamp, plus the independently supplied
manifest digest and signer. The release owner uses CertificateStore or an
already installed authorized ExternalSignTool provider with its provider
metadata and RFC3161 timestamp endpoint. The producer cannot obtain a
publisher identity or OS approval by itself. New manifests include observed
publisher subject/issuer, timestamp signer thumbprint, signing provider
mode and pre-sign executable digest. If present, publisher and timestamp
metadata are compared to the actual signed artifact. Current-time offline
certificate-chain observations are diagnostic, not proof of OS admission
or timestamp-time chain validation.

MSBuild's .exe.build-info.txt is an observation of build output. A separate
.exe.signing-info.json and the signing evidence directory record actual
pre/post SHA-256, signer and timestamp chain metadata, and the exact build
receipt digest. Matching local observations explain the byte transition;
unexplained or stale records are not promoted to source or trust evidence.
The signed release also writes formal_release_signing.json. The original
build receipt is not overwritten by signing. Neither record proves OS
execution permission.

## SignPath Foundation release route (optional, enrollment required)

Repository-side release policy: [release-contract.json](../../.github/signpath/release-contract.json).
This is a project-owned, versioned CI contract, **not** an importable SignPath
portal configuration or proof of enrollment. See
[portal setup and review checklist](../../.github/signpath/README.md).
The independent production policy must be configured by the accepted project
owner. The CI source job checks the repository's policy files and signing
contract before a release request may proceed.

The owner must review repository and full Git history for secrets, personal
information, unpublished thesis data and redistribution rights, choose an
authorized open-source license, and publish only if appropriate. Public
visibility alone is not open-source eligibility. Apply at https://signpath.org/
and obtain acceptance and confirmation that production signing costs zero.
No paid fallback is used. Service terms may change.

Configure the approved SignPath organization, project and production signing
policy. The artifact configuration must accept the GitHub Actions artifact
archive containing exactly HairSystem.exe at its root, sign that PE with an
Authenticode timestamp, and return HairSystem.exe at the root of the signed
output. Apply provider trusted build/origin restrictions and approvals.
Configure GitHub environment signpath-release with appropriate owner/reviewer
and main-branch restrictions, then set:

- Secret SIGNPATH_API_TOKEN: authorized submission credential.
- Variables SIGNPATH_ORGANIZATION_ID, SIGNPATH_PROJECT_SLUG,
  SIGNPATH_SIGNING_POLICY_SLUG, SIGNPATH_ARTIFACT_CONFIGURATION_SLUG.
- Variable SIGNPATH_SIGNER_THUMBPRINT: independently confirmed production
  certificate thumbprint (40 hex characters); do not derive from a download.
- Variable SIGNPATH_FREE_PROGRAM_APPROVED: true only after actual acceptance
  and zero-cost production terms.

Never commit credentials or include them in command-line logs or manifests.
Service review may be required separately; local formal PowerShell is noninteractive.

In Actions > Windows Build and Test > Run workflow, select main and enable
run_signpath_release. The signing job requires source-build-test success,
public visibility and the explicit free-program flag. It checks out exact
dispatch SHA, builds a fresh single Release x64 image, records unsigned
runtime hashes and build log, uploads only the first-party EXE, and uses
the pinned SignPath action. It checks the returned signature, timestamp,
independent signer and PE payload. It never launches the signed image in CI.

Download hairsystem-formal-signed-<commit> from the verified workflow.
It contains bin/Release/HairSystem runtime files, approved_artifacts.json,
formal_release_build.log, formal_release_signing.json, signpath_unsigned.json
and owner_review_candidate.json. Review the SignPath request, build and
signature through trusted independent channels. The candidate digest is
not by itself authorization. The authorized owner independently communicates
the approved manifest digest, signer and exact commit. Do not use test
signing or change a manifest to fit mismatching binaries.

Deploy the runtime files into the standard Release directory of a clean
matching main checkout. Preserve old output separately; do not overwrite
frozen sessions or mix inventories. Keep manifest and original build log
together outside the source worktree. Use the normal ApprovedArtifact
arguments below. The FIXED runner verifies the deployment before host
qualification; Prepare runs ordinary Windows admission and native tests.
Qualification and the 90-run experiment proceed only on success.
Neither signing nor this workflow grants OS execution permission. No Windows
policy setting changes. Enrollment, working Actions runners and genuine
project credentials are still required.

## Current v2 manifest example

The authorized owner must supply the full inventory, including every deployed
shader and runtime library. The following is a schema illustration, not a
usable manifest or an authorization.

```json
{
  "schema": "hairsystem-approved-artifacts-v2",
  "executableTopology": "single-image-v1",
  "commit": "<40 hex>",
  "sourceTreeSha": "<40 hex>",
  "formalRevision": "70.32",
  "configuration": "Release",
  "platform": "x64",
  "formalBuild": true,
  "step0ProfileEnabled": false,
  "signerThumbprint": "<40 hex>",
  "approvalReference": "<authorized release record>",
  "buildLogSha256": "<64 hex>",
  "files": [
    {"path": "bin/Release/HairSystem/HairSystem.exe", "sha256": "<64 hex>"}
  ]
}
```

The release producer also checks the solution, PE packaging and shader
inventory before signing; it does not launch the research executable or
assert that Windows has admitted it.

## Historical two-executable documentation (not current instructions)

The following prior documentation is retained for interpretation of old logs
and sessions only. Its v1 manifest, split build paths and split-image commands
are not valid for new single-image sessions.


This is an authorized release input mode, not an application-control override.
Obtain the exact current main Release x64 formal artifacts from an authorized
release owner, who must deploy them to the normal Release directories. The
runner does not copy binaries, change policy, or install certificates. No
local signing key is needed in this mode. Existing MSBuild/SDK source and
shader prerequisites remain required. LocalBuild is the default.

The owner supplies a manifest and original formal_release_build.log in the
same directory, plus the manifest digest via an independent trusted channel.
The manifest must not be self-issued as approval. Example schema (placeholders
are invalid):

```json
{
  "schema": "hairsystem-approved-artifacts-v1",
  "commit": "<40 hex main commit>",
  "sourceTreeSha": "<40 hex main tree>",
  "formalRevision": "70.32",
  "configuration": "Release",
  "platform": "x64",
  "formalBuild": true,
  "step0ProfileEnabled": false,
  "signerThumbprint": "<40 hex approved signer>",
  "approvalReference": "<authorized release record>",
  "buildLogSha256": "<64 hex>",
  "files": [
    {"path":"bin/Release/HairSystem/HairSystem.exe","sha256":"<64 hex>"},
    {"path":"bin/Release/HairSystemExperiment/HairSystemExperiment.exe","sha256":"<64 hex>"}
  ]
}
```

Include every .exe, .dll, .cso and .hlsl under both Release directories.
Missing or extra runtime files in those categories, changed hashes, invalid
signatures, wrong signers, reparse points and metadata mismatch fail closed.
The independent digest must be trusted; metadata is not itself a build
attestation. Other asset/source guards remain mandatory.

Use the FIXED runner in a PowerShell environment where scripts are authorized.
Supply the usual exact commit and session arguments plus:

```powershell
-ArtifactMode ApprovedArtifact -ApprovedManifest $ApprovedManifest -ApprovedManifestSha256 $ApprovedManifestSha256 -SigningThumbprint $ApprovedSigner
```

Use -PrepareOnly and then -ResumePrepared with the same session, commit and
artifact arguments. Do not rebuild prepared artifacts. Both actual EXE starts,
native regression, shader, qualification and storage checks remain mandatory.
If either is denied, request authorized release deployment or use a permitted
experiment environment. No change of Windows policy is implied or performed.

## Historical release ownership

The August 13 runner at commit 6d7ca21dc3bae9c9db0333742aef2c38cf84d16f used a formal Release build, signing, actual Viewer native/shader launch probes and post-sign hash pinning. The August 22 original successful run log and signer have not been recovered. This is source-based comparison, not evidence of current machine approval.

LocalBuild now rebuilds the native experiment once in Prepare and pins its verified hash and signer. Asset builds only the Viewer with the formal settings, restores the existing post-sign Viewer readiness check and reuses the same signed native bytes. Both modes retain all tests and actual OS admission; explicit policy denials remain fatal. Start a fresh session with authorized signing or an authorized artifact. No old measurements are reused.

## Read-only host settings and build isolation

The FIXED formal runner and its base runner now validate the required existing High Performance power-plan GUID instead of setting it. They do not configure Windows Error Reporting LocalDumps in the registry. Native process exit/output evidence and optional Viewer checkpoints remain; automatic WER full dumps are no longer configured by these runners. The per-process display/sleep guard remains. Scientific conditions are unchanged. The Viewer-only formal rebuild explicitly omits its native ProjectReference, suppresses referenced-project builds and leaves post-build self-tests disabled until signing. The native tool must already have passed Prepare and retain its exact signed hash. Ordinary Visual Studio builds retain the existing project reference. These fixes do not grant Windows execution permission; a permitted signed deployment or experiment host is still required.

## CI build identity and execution evidence

The Windows build and native foundation jobs now build the native tool once, then build the Viewer project alone with the same reference-isolation properties used by formal Asset. They verify the native SHA-256 before/after. The preparation contract owns the 30-case admission test and its 12 local / 18 simulated coverage validation. Native foundation and actual source gate preserve preparation evidence as CI artifacts even when subsequent tests fail. The orchestrator source gate checks the legacy path and the actual FIXED entrypoint. All four workflows still require successful actual tests; a runner allocation failure is not a source-test pass. No workflow change grants Windows application execution permission or certifies local GPU readiness. If Actions has zero executed steps and no runner, check the job's GitHub annotation and account/runner availability before rerunning or changing code.

## Qualification-only boundary (actual FIXED entrypoint)

Use the existing exact commit/session and authorized artifact arguments with `-PrepareOnly -QualificationOnly`. This runs the normal Prepare, Asset and Qualification stages; after the full native qualification verifier, window guards and frozen input hashes pass it writes `qualification/<session>/qualification_complete.json` with status `QUALIFICATION_COMPLETE`. It returns before storage admission, readiness creation and Pilot. This record is diagnostic (`formalEvidence=false`); no formal run is counted. If a prior qualification attempt failed, `-PrepareOnly -QualificationOnly -RetryQualification` may retry the existing frozen session; an existing PASS result is revalidated instead of measured again. A damaged completed checkpoint is never silently replaced.

To advance the same session, use `-FinalizePreparation` with the identical commit/session/artifact arguments (no `-SyncMain`). It verifies the checkpoint, existing qualification evidence and frozen input identity, performs storage admission, writes `preparation_ready.json`, and returns without formal measurements. Only a later `-ResumePrepared` starts the formal suite. Ordinary `-PrepareOnly` remains supported and goes straight to readiness. Explicit authorization and real process admission remain required; this change does not fix Windows 4551 or GitHub account billing. Native/Viewer MSBuild file logs use UTF-8; console text may still depend on the host code page.

## Signing identity and preparation retries

Prepare checks the new session identity before invoking the native build. The signing preflight only certifies available signing material, not OS execution approval. Asset uses the exact Prepare signer even if the certificate store has changed; a conflicting explicit signer is rejected. Qualification evidence verification runs with a bounded native process and preserved root denial evidence. These changes do not certify any local certificate or permit a blocked executable. Use an independently authorized signer or authorized release deployment. Do not keep rebuilding an image when its execution policy prerequisites have not changed.

## Authorized publisher signing (release producer)

`tools/signing/New-FormalSignedRelease.ps1` provides a producer for the existing ApprovedArtifact consumer. Run it only as the authorized release owner, using a fresh clean main checkout at the exact origin/main SHA, outside-worktree new evidence directory, genuine release authorization reference and the actual RFC3161 timestamp endpoint. `CertificateStore` accepts a real non-self-issued store-backed code-signing certificate (including a compatible hardware/provider-backed key). `ExternalSignTool` accepts a previously installed, publisher-signed SignTool `/dlib` provider and its `/dmdf` metadata, for example a configured remote publisher signing service. The provider and account must be legitimately provisioned; the script does not enroll, download, log in, create a certificate or change Windows trust. Metadata/credentials are not committed. Provider compatibility and availability must be confirmed by the release owner.

Both Release x64 EXEs are built without executing them, with Viewer reference isolation and formal flags, then signed in one SignTool batch and verified with `/pa` and Authenticode plus timestamp checks. The existing formal identity requires identical signer thumbprints for both images; if a service issues different certificates, no manifest is issued. The producer inventories actual runtime files, writes both build logs and the combined formal build log, and validates the manifest using the existing consumer before publishing it. The authorization reference is supplied by the release owner, not invented by the script. The owner reviews and conveys the manifest digest/signer through a trusted independent channel; deployment uses the single standard Release output directory. No actual experiment launch or qualification happens in the producer. Continue with the existing FIXED `-ArtifactMode ApprovedArtifact -PrepareOnly -QualificationOnly` on the permitted measurement host. A valid signature is not a promise of Windows Application Control acceptance. This route does not alter the research workload, the formal tests or the target host settings.

## LocalResearch (explicit unsigned local study mode)

On a host where ordinary locally built programs are permitted, the FIXED runner accepts `-ArtifactMode LocalResearch -PrepareOnly -QualificationOnly` without a signing account, certificate or external release manifest. This mode builds fresh unsigned native and Viewer images, pins SHA-256 and the exact clean Main identity, and requires real native and Viewer self-tests, shader tests, actual Windows process admission, frozen assets and normal qualification. It never changes Windows policy, retries a denial with a different launch mechanism, or reports an unsigned image as signed. Signed modes retain their existing publisher validation. The historical `formal_signing.json` filename is retained for compatibility; LocalResearch records `NotSigned`, empty signer, `viewerSigningRequired=false`, `hashRecordedAfterSigning=false` and `hashRecordedAfterExecutionProbe=true`. Runtime and FinalGate verify this mode-specific evidence; changing modes in a session is rejected. Disclose this unsigned local provenance in the thesis. No guarantee of execution under Smart App Control; 4551 remains fatal. If the host refuses the image, use a permitted research host without weakening its policy. No measurement counts or GPU conditions change.

## Thesis recovery: historical evidence first

Run `tools/final_stage/Review-HistoricalFormalResults.ps1` in an authorized PowerShell session; defaults scan the two formal results locations, and `-SearchRoots` can name extracted archives or other directories. It never starts HairSystem, rebuilds or signs. Outputs outside input roots include `historical_inventory.json` and, if matching matrix pairs exist, `recorded_pairs.csv`. This is a read-only inventory of saved aggregates, not full telemetry/FinalGate verification. No historical records are relabeled as current Main evidence. A recorded PASS is not a new PASS; unavailable metrics remain null. Older/incomplete sessions remain distinguishable, and archive ZIPs must be extracted by the owner into a separate directory before review. Keep the original data unchanged.

On an independently permitted measurement host only, use the FIXED runner with the same exact source and artifact mode and `-PrepareOnly -ScreeningOnly` for a fresh frozen session and a two-run B0/P Performance S14 screening. This stops before Qualification and Pilot. To measure three representative conditions S01/S11/S14 (six diagnostic runs), use the same session/commit/artifact mode with `-ScreeningFollowup`, without `-PrepareOnly` or `-SyncMain`. The repeat S14 pair is not an independent new scenario. Both use the real native formal matrix path, outputs outside sessions in `screening/<session>/`, and do not advance formal completedStages or formal guard counts. They are not equivalent to the custom-control diagnostic plans (which currently do not execute GPU measurements). If justified, run the full existing qualification on the same frozen session with `-PrepareOnly -RetryQualification` and later the unchanged formal 90-run suite. No screening result substitutes for qualification or a formal quality/safety result. Do not rerun on a host already known to deny execution unless its legitimate execution prerequisites have changed.

Optional `-RecalculatePerformanceCsv` reads the 36 recorded Performance case CSVs per eligible session, checks 6000 contiguous frame records, case/seed/100k workload, finite positive durations and zero fatal/synthetic counters, then independently calculates mean, median, linear-interpolated p95/p99, maximum and percentage within 1000/60 ms. `recalculated_performance.csv` includes each original CSV digest, source commit/session and difference from the recorded p95 where available. Missing/invalid CSVs are reported, never replaced by synthetic values. This is CSV-only descriptive recalculation, not native CSV/JSONL parity, artifact-index verification, or a new formal gate; it does not establish actual input equivalence or quality.

## Normal Visual Studio executable packaging

Historical builds: the two x64 projects compiled their own truthful VERSIONINFO resources and merge a Windows 10/11 compatibility manifest with the standard linker-generated asInvoker UAC manifest. ASLR and DEP are explicitly enabled. These are ordinary executable packaging and security settings, not code signing, an allow rule, or a claim that the operating system will trust the binaries. The version resource deliberately uses 0.0.0.0 for unversioned research builds; the exact commit and SHA-256 remain the formal identity. No publisher, signature, or external approval is invented.

The Viewer deploys its original 18 shaders to the output root and shaders subdirectory with MSBuild Copy tasks instead of a cmd post-build event. Missing required files fail the build rather than silently copying only available files. The ordinary Debug/Release builds and the formal build share this packaging. Neither project launches its own EXE during these deployment tasks. No operating system settings are modified.

Windows Application Control previously denied both unsigned and locally self-signed builds before process creation (4551). These project changes cannot change that policy or guarantee admission. Do not rebuild solely to retry a known denial. On a host where the new binaries are legitimately admitted, run the actual self-tests and formal qualification again; the modified executable hashes must not be substituted into older experiment sessions. If a verified benign build is still denied, an authorized publisher or applicable policy owner / Microsoft false-positive review is the appropriate route, not manipulating executable names, signatures, or process loading.


## Independent executable admission diagnostics (not formal preparation)

The September 19, 2026 reference session (commit 21e206250d902912fc429c0c024dcc992f522466, revision 70.31) ran on OS build 10.0.26200. Its source did not contain HairSystemExperiment.vcxproj; the December 6 C++ runner was a separate native executable (now retired). The December 6 failure occurred on 10.0.26300 before process creation. The OS change and project change are confirmed differences, not proof of the policy's exact decision. The old signer has not been independently established.

Use tools/final_stage/Test-ExecutableAdmission.ps1 in a PowerShell environment where scripts are already permitted. Default is inspection without build or launch. Select -Target Viewer or -Target Experiment to inspect one independently, -Build for an explicitly requested incremental build, and -Probe for one normal self-test of each selected executable. The Viewer diagnostic can build without the non-linking native project reference; this does not remove the formal runner's native dependency. A failed diagnostic for one target does not prevent checking the other. The diagnostic never changes security settings, signs files, performs measurements, or certifies formal readiness. Do not repeat a known failed probe on unchanged bytes and policy. The formal runner still performs its own source and artifact verification; diagnostic artifacts are not formal evidence.

Optional -HistoricalSessionDirectory reads the two historical JSON records with SHA-256 provenance, without executing or modifying historical artifacts. The shared process runner now retains raw Code Integrity event XML, event fields and activity IDs when available, while labeling correlation by recent basename as diagnostic only. Absence of a matching event is not permission. For a denied benign binary, preserve the exact hash and logs for legitimate policy/publisher review.


### Historical signature comparison and Viewer build ordering

The reference ZIP may be supplied directly to the independent diagnostic with -HistoricalArchive. The default expected SHA-256 is the recorded September archive digest; the operator may explicitly provide a separately known digest. Only the two expected JSON members at the archive root or reference session directory are read, with duplicate rejection, bounded decompression and archive hash checks. Nothing is extracted. Directory input remains supported. The recorded session ID, commit, revision 70.31, recorded PASS, signer, Viewer hash and signing-evidence hash are compared before displaying historical/current Viewer identity matches. The actual historical executable and current OS approval are not verified by this check. It cannot make a denied executable trusted.

Viewer's opt-in build-time self-tests now explicitly depend on shader deployment and use the output working directory. The default remains no executable launch during build. A comparison with the September project shows that v143, Windows SDK 10.0 selection, C++17, CRT selection, optimization and Direct3D link libraries are unchanged; do not roll back these settings as a speculative policy fix.


### IDE / PowerShell build identity

The tracked Viewer .vcxproj.user intentionally runs the DEV local-capture arguments in both Debug and Release. Formal launch uses explicit self-test / measurement arguments; do not reinterpret a successful IDE build as successful execution. The project output paths remain repository-relative. Native test builds, formal builds, authorized release production and admission diagnostics use the same installed MSBuild resolver (existing developer command environment first, otherwise vswhere requiring C++ x64 tools). Native formal builds explicitly request formalBuild=true, Step0=false and build-time self-test=false. The existing fresh formal build/sign/freeze and ApprovedArtifact verification requirements remain unchanged.

Every actual MSBuild Build invocation that reaches HairGpuRecordBuildOutput writes a neighboring .exe.build-info.txt containing the observed output path, configuration, platform, MSBuild and SDK/toolset properties and SHA-256. An IDE up-to-date check can skip MSBuild entirely; a missing receipt is not a successful build. A subsequent signature operation changes bytes and can legitimately cause a receipt mismatch; a receipt is not a source attestation or formal evidence and does not prove permission to launch. The independent diagnostic now reports receipt status and can compare the actual path and separately captured hash of an operator-reported normally working executable using -KnownWorkingExecutable and -KnownWorkingSha256 without building or launching it. This is for comparing artifacts, not changing a blocked launch route.

Both of the previously inspected HairSystem images have recorded execution denials; do not repeat attempts just to change a hash. The normal OS decision still applies, irrespective of these build settings. A legitimate publisher/policy resolution or an already authorized research environment remains necessary if ordinary execution is denied.

### Build and test ownership

Historical split builds required one fresh native build in Prepare and one fresh Viewer build in Asset. Current main builds once in Prepare and Asset verifies the same image. Arbitrary IDE binaries and mutable build receipts cannot replace formal source provenance. ApprovedArtifact is the existing no-rebuild/no-resign mode, requiring independent owner-provided manifest hash, signer, matching clean commit/tree, runtime inventory, and actual local execution probes. No new approval or signing mechanism is introduced. The native preparation suite owns the three repeated self-tests during Prepare; the subsequent native-only audit still checks all dependencies, per-revision paired plans and method flags. Asset retains its post-build verification boundary. Formal signing is first-party-only and SignOnly; the formal runner owns Viewer execution probes and will not silently replace invalid existing signatures. Native builds use the bounded process runner. Fresh Viewer cleanup fails on errors instead of silently mixing old and new outputs. Existing formal conditions, OS admission and frozen-input checks are unchanged.
