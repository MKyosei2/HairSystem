# Formal orchestration 70.32

Current main requires the single-image-v1 topology. Prepare builds/signs once or verifies a v2 approved artifact. Asset reuses the identical image without rebuilding. Old split-image sessions cannot be resumed. Windows policy admission and qualification remain required. An ordinary invocation without -PrepareOnly performs the entire 90-run sequence and archive.

The supported public formal entry point is
`tools/final_stage/Run_Thesis_B0_P_Formal_7032_FIXED.ps1`.
The former 7032_All runner has been removed. Its implementation remains in
Git history. Use the FIXED runner for both validation and preparation.

## Read-only execution preflight

The orchestrator records Smart App Control state; Prepare checks the actual
selected LocalBuild signer before compiling. When Smart App Control is On,
self-issued LocalBuild signing and unsigned LocalResearch are rejected by
project policy before a rebuild. ApprovedArtifact requires a valid publisher
signature and timestamp and independently pinned artifacts. Passing any
preflight is not Windows execution permission; ordinary admission still
must succeed. Error 4551 remains fatal. Do not repeat a known blocked build
unless authorized execution prerequisites have changed. No host security
settings are changed.

## Preparation only

Use Windows PowerShell 5.1 on an already authorized execution host.
Pin a clean main commit and use a new SessionId. Select the appropriate
artifact mode (LocalResearch, LocalBuild, or ApprovedArtifact).
Use `-PrepareOnly` to run Prepare, Asset, Qualification, frozen-input
verification and storage verification. This records
QUALIFICATION_COMPLETE first and READY_FOR_FORMAL second, then returns.
No formal Pilot or measurement stage starts. Optional screening modes
remain separate diagnostics and are not prerequisites for preparation.
Use `-PrepareOnly -QualificationOnly` only when a separate checkpoint
is desired; `-FinalizePreparation` rechecks an existing checkpoint.
A failed storage check after qualification can be finalized without
rebuilding or repeating measurements. Never rerun a known rejected
binary solely to obtain different bytes. Do not modify host security settings.

## Evidence and recovery

Formal revision 70.32 retains 90 runs (Pilot 10, Quality 36, Performance
36, Determinism 4, Soak 4; 45 B0 + 45 P). Qualification 32/34/36 runs and
screening are not formal measurements. The 70.32 Window Guard is
fixed-client-window-guard-v2; Viewer exit 92 remains fatal. Completion
requires FORMAL_COMPLETE_VALID, FinalGate PASS, all 90 guard records,
and the archived evidence hash. Resume and recovery remain explicit
modes of the same runner. No source synchronization during recovery. Recovery independently rejects a missing topology or unequal/malformed role hashes before moving any evidence. The native matrix and qualification/stage verification commands also require the running executable to identify the deployed standard image. A current 70.32 FinalGate rejects a missing topology; inspect historical sessions using the historical review tooling instead of rerunning the current gate.

The high-performance power scheme is checked by GUID
8c5e7fda-e8bf-4a96-9a85-a6e23a8c635c, not localized display name, and
the runner does not change it. The exact commit, hardware, frozen
assets, executable hashes and actual OS launch admission remain
mandatory. A build or parse check is not proof of execution permission.

For the complete script inventory and usage boundaries see
[PowerShell entry points](../../tools/POWERSHELL.md).
