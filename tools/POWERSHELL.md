# PowerShell entry points and ownership

Use Windows PowerShell 5.1. The supported preparation entry point does
not change Windows security settings. The following inventory separates
public workflows, internal implementation, diagnostics, tests and
signing. Do not execute every script in order.

| Role | Script(s) |
| --- | --- |
| Formal preparation and execution | final_stage/Run_Thesis_B0_P_Formal_7032_FIXED.ps1 |
| Internal stage implementation | final_stage/Run_Thesis_B0_P_Formal.ps1, Run_Thesis_B0_P_Formal_7030.ps1, Run_Thesis_B0_P_Formal_7031.ps1, Run_Thesis_B0_P_Formal_7032.ps1 |
| Native development only | final_stage/Run_Thesis_B0_P_Native.ps1, Invoke-NativeMigrationEntry.ps1 |
| Native build and process helpers | final_stage/Build-NativeExperimentForTests.ps1, Resolve-HairSystemMSBuild.ps1, Invoke-HairSystemNativeProcess.ps1 |
| Formal evidence helpers | final_stage/FormalApprovedArtifacts.ps1, FormalArchive.ps1, FormalRecovery.ps1, FormalStorage.ps1 |
| Read-only or explicit diagnostic workflows | final_stage/Test-ExecutableAdmission.ps1, Read-HairSystemBuildReceipt.ps1, Read-HistoricalAdmissionEvidence.ps1, Review-HistoricalFormalResults.ps1, Run-NativeDiagnostic.ps1 |
| Suite and legacy diagnostic helpers | final_stage/Invoke-NativeSuitePlan.ps1, Resolve-SuiteConfigPath.ps1, Run-LegacyNoveltyNative.ps1, Run_B0_Readiness_Smoke.ps1, Run_Novelty01_Readiness_Smoke.ps1 |
| Native tests | final_stage/Test-NativeOnlyContracts.ps1, Test-NativePreparationContracts.ps1 |
| Repository test scripts | ../tests/final_stage/Test-FormalOrchestrator7032.ps1, Test-FormalRecovery.ps1, Test-FormalStorageArchive.ps1, Test-WindowsExecutablePackaging.ps1 |
| Phase 1 compatibility tools | phase1/Run-NativeProxy.ps1, Start-NativeProxyForm.ps1 |
| Practical evaluation (not formal 70.32) | ../Run-ThesisPracticalEvaluation.ps1 |
| Signing (authorized release owner only; local test certificates are not OS approval) | signing/New-FormalSignedRelease.ps1, Sign-HairSystemBuild.ps1, Sign-BuildOutputIfPossible.ps1, Create-HairSystemTestBundle.ps1, Create-InternalTestCodeSigningCert.ps1, Install-InternalTestCodeSigningCert.ps1 |

## Execution trust and signing diagnostics

Get-WindowsPolicyPreflight.ps1 is read-only. It records event 3118 alongside
3033, 3077 and 3089, candidate activity correlations, exact flat-hash denial
matches where available, and explicit CiTool access denial. A missing event
does not imply permission. Test-ExecutableAdmission.ps1 distinguishes
historical denials, packaging checks and actual optional execution probes.
The signing observation records separate pre/post hashes; it is not a
publisher authorization. Internal test certificates are not approved
release signing credentials. The formal launcher refuses known unsuitable
self-issued/unsigned modes under Smart App Control On without rebuilding.

## Standard single executable (current main)

The solution builds only HairSystem.exe. The same executable provides the GUI,
native self-tests, experiment controller and reports. Formal builds use
Release x64, HairGpuFormalBuild=true, HairGpuStep0ProfileEnabled=false.
Prepare owns the single build/sign operation, or verifies an independently
authorized v2 artifact. Asset verifies and freezes the same bytes. The GUI
and controller remain separate processes when necessary; each process
requires normal Windows execution admission. The standalone experiment
project is retired. Old two-image sessions cannot be resumed.

The formal 90-run design and all GPU qualification/evidence gates remain.
The FIXED runner without -PrepareOnly runs all stages. Use the preparation-only
switch for an explicit checkpoint, or the documented resume switches to
continue an eligible single-image session. No script changes OS policy.

Test-IntegratedExperimentHost.ps1 remains a compatibility name for the
standard image regression; -NoBuild -PackagingOnly only inspects packaging.
It is not formal readiness or authorization. Practical T01-T07 acquisition
uses Run-ThesisPracticalEvaluation.ps1 with a completed formal session and
separate output; these runs do not count toward the formal 90.

## Minimal preparation

The obsolete V8/V9 repair launchers, redundant safe-suite batch and retired
7032_All entry have been removed. Their previous versions remain in Git
history. Use the FIXED runner for formal work and the listed diagnostic
scripts for independent diagnostics. Do not delete generated artifacts to
resolve an OS execution denial.

After synchronizing clean main and establishing actual permission to
run the local research executables, invoke the FIXED runner once with
`-PrepareOnly`, the exact commit, a unique session ID, output root and
the appropriate artifact mode. It saves both boundary records under
qualification/<session-id>/ and never starts the 90 formal runs.
Do not use a giant interactive wrapper. Use the original session ID and
`-FinalizePreparation` if only storage/readiness failed after the
qualification checkpoint. If execution is denied, preserve process logs
and seek legitimate publisher/policy resolution; do not retry unchanged
denied artifacts.

All tracked scripts are parsed by the Windows CI parser check before native
builds when CI is available. A parser pass does not imply a runtime pass.

Build ownership: use ApprovedArtifact for already authorized artifacts without rebuilding or signing. LocalResearch and LocalBuild require fresh formal binaries; an IDE build receipt alone cannot certify source identity. Prepare runs the native preparation suite once, then the dependency/plan audit; Asset keeps its independent final checks. Ordinary build and formal execution remain separate.


## Windows policy preflight (before formal preparation)

Run from clean main in Windows PowerShell 5.1:

```powershell
& .\tools\final_stage\Get-WindowsPolicyPreflight.ps1 -Repo $PWD.Path
```
This reads existing Code Integrity records, associates image-name candidates with
nonempty ActivityIDs, preserves raw XML and all named event fields, and exports
local policy enumeration, image SHA-256, Authenticode and certificate metadata.
It does not launch HairSystem, build, sign, install certificates, change security
settings or claim formal readiness. Authenticode validity and local certificate
inventory are not proof of Windows execution permission. Missing fields or
unreadable logs are unknown, not an allow decision. If CiTool access is denied,
run the same diagnostic in an elevated PowerShell if authorized; do not change
policy. A matching event is not proof of the current file hash. The official
70.32 runner requires actual normal execution admission.

## Signed release and execution admission

The existing signing/New-FormalSignedRelease.ps1 supports CertificateStore and
ExternalSignTool (provider DLL and metadata). It requires a real signing service
or certificate and a fresh release checkout; it does not grant OS approval.
After the release owner verifies and supplies the manifest digest and signer,
Test-ApprovedReleaseAdmission.ps1 can optionally test the exact deployed images
without any rebuild or signing. It calls the same manifest verifier and ordinary
native process runner as formal preparation. Failure is final for that attempt.
To avoid duplicate testing when ready to measure, invoke the existing FIXED
runner directly with -ArtifactMode ApprovedArtifact and the pinned manifest,
digest and signer; it already performs actual admission and qualification.
For unsigned local research the FIXED runner also supports explicit LocalResearch
when the owner has legitimately established execution permission; never claim
that changing this parameter grants permission. Do not select self-signed
certificates automatically. No extra wrapper requires a signing thumbprint in
LocalResearch mode. The 70.32 scientific gates are unchanged.

The read-only preflight now records exact SHA256 Flat Hash matches for event
3077, including up to 20 previous local captures, separately from the live log.
These records identify previous denials, not the present policy's allow list.
An empty current log is explicitly not permission.
