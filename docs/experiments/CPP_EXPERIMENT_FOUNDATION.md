# Native experiment migration: foundation (development history)

**Current main:** GUI, experiment commands and reporting now run from the same `HairSystem.exe`. The following migration chronology describes earlier implementations and is not the formal execution contract. For formal runs use [70.32 orchestration](NOVELTY01_FORMAL_7032_ORCHESTRATION.md).

This is an additive C++17 foundation for the migration branch. It is not an
implementation of the 70.32 formal run. Existing Python and PowerShell entry
points remain active and must not be deleted until their replacement is
connected and equivalence-tested.

## Build and test

From a VS 2022 Developer PowerShell:
```powershell
msbuild HairSystem.vcxproj /m /p:Configuration=Release /p:Platform=x64
.\bin\Release\HairSystem\HairSystem.exe --self-test
```

The integrated MSBuild target uses Windows SDK BCrypt and Win32 APIs, no
Python, pip, third-party download, or runtime package manager. It uses a
static MSVC runtime. Windows application control and signature requirements
still apply; no security policy changes are performed. The existing Viewer
project and its signing path are unchanged.

## Foundation contract

- UTF-8 JSON parser/writer with duplicate-key rejection, nesting bound,
  strict escaping and surrogate handling; deterministic object ordering.
  Number lexemes are preserved: NOT Python canonical JSON hash equivalence.
- JSONL and quoted CSV parsing/writing, including BOM, multiline fields and
  trailing empty fields; no application schema validation yet.
- SHA-256 through CNG, streaming file reads, no-replace atomic file publish.
- Windows child process runner: explicit absolute executable/cwd, CRT
  argument quoting, restricted inherited standard handles, separate raw
  stdout/stderr files, job-object process tree and timeout, native exit code
  and immutable start/final JSON records. Inherits parent environment;
  per-case environment overrides and hardware telemetry are future work.
  Detached workers are not supported by this runner.
- Development-only session creation checks the branch, expected HEAD,
  tree SHA and clean worktree. Outputs are restricted to an external
  directory. No formal evidence is generated.
- Statistics: finite sample filtering, linear interpolation (n-1) for
  p95/p99 and strict over-budget comparison. Numeric edge cases and exact
  Python fmean/canonical JSON equivalence remain to be tested.

## Migration gate

Do not use this tool to run a formal experiment. Formal Prepare, formal asset
binding, Qualification execution, 90-run matrix, Window Guard, Report,
FinalGate, Archive, and local-debug recovery are not yet implemented. Exit 92 must remain
fatal, guard failure 96 must remain fatal, and performance/quality
threshold misses remain recorded scientific outcomes, not integrity
failures. The legacy files remain the reference and live execution path.
Delete Python sources only after callers, tests and CI are migrated.

## Native preparation increment

The development-only preparation command now performs host admission, a
Release Viewer rebuild, signing through the existing signing script using
an explicit certificate thumbprint, native/shader self-tests, canonical
100k asset export and validation, and an immutable development manifest.
It intentionally requires the migration branch and writes no formal
session or formal qualification result. It is not a substitute for the
existing formal runner. The qualification plan records the 30 fixed
diagnostic runs plus 2/4/6 thermal-conditioning runs; it does not run them.
The legacy Python files remain reachable from the old formal runner and CI.

## Native matrix and guarded process increment

--matrix-plan REPO formal emits the 90 scheduled runs (45 each B0/P).
--matrix-plan REPO qualification N emits the 30 fixed diagnostic runs plus
2*N thermal runs (N=1..3). These are plans, never execution evidence. Thermal
cycles are candidates, not an observed plateau. Scenario files and contract
are hashed but seeded events and exact canonical physical inputs are not yet
materialized. Do not launch the Viewer for these cases until the case builder,
hash-equivalence and validation path have been implemented.

ProcessSpec supports child-only environment overrides and removal of inherited
HAIRGPU_ variables (case-insensitive). The development Window Guard is integrated
into runProcess as an opt-in mode. It requires a 1920x1080 client and primary
display, disables resize/maximize, monitors client/display, allows a two-second
window-loss grace only after lock, preserves native nonzero exit codes, and
maps native success without valid guard evidence to 96. Its separate evidence
schema is explicitly nonformal. Self-tests cover a child without a window and
native 92; actual visible-window acquisition, DPI and resize testing on the
target GPU host remain required. No Qualification or formal runs are executed
by the new plan commands.

## Seeded physical inputs

The native seeded timeline implementation ports all 18 event definitions,
SHA-256-derived seed amplitudes and frame offsets, stable sorting, and
newline-terminated canonical JSON used by the existing Python matrix.
Numeric emission uses shortest round-trip scientific conversion with Python's
fixed/scientific exponent thresholds; strict floating-point compilation
prevents fused arithmetic changing seed values. CI compares the actual
complete timeline bytes with the existing Python oracle for 18 scenarios,
three seeds, and three frame profiles (162 cases). Python is retained only
as the migration reference in this comparison, not invoked by the native
materialization command. Equality is not claimed before this gate passes.

--materialize-inputs produces per-run timeline and development case drafts,
and checks pair/repetition parity. Drafts are deliberately marked nonformal
and non-executable; runtime controls, hardware contract binding, asset and
shader identity, settings hashes, and telemetry validation remain required.
Neither this command nor --seeded-timeline starts the Viewer.

## Native development capture and frame audit

The native CLI now accepts --run-development-case REPO SESSION GIT_EXE
formal|qualification CYCLES RUN_KEY. This is an opt-in, single development
capture, never a formal run. It binds the prepared asset, commit, viewer,
shader, parameter and hardware-profile hashes; builds the case configuration
and isolated HAIRGPU environment; launches the Viewer with window monitoring;
samples private/working-set bytes and CPU times; checks hashes again; and
audits raw CSV/JSONL frame evidence. The output is CAPTURED_PENDING_FULL_VALIDATION
rather than COMPLETE. Earlier preparation manifests must be regenerated
because they do not contain the new source hashes. Actual Viewer acceptance
and capture on the target host have not yet been verified. GPU memory/health,
full hardware, visual, settings, quality and decision validation, batch
qualification/thermal execution, formal final gates and archives remain open.
The native audit rejects missing/invalid frame fields, inconsistent case
identity, frame gaps, and fatal states. p95 misses are recorded separately,
not treated as frame corruption. No Python sources were removed because
legacy paths and comparison tests still use them.

## Visual metrics and qualification capture

The BMP reader/foreground metrics/average hash were ported from the Python
analyzer; CI compares three synthetic BMP fixtures (24/32-bit, padding,
top-down and bottom-up) with the legacy analyzer. Development captures now
require the independent visual thresholds and check the Viewer summary flag.

--capture-development-qualification REPO SESSION GIT_EXE NVIDIA_SMI_EXE
sequentially captures the existing maximum 36-run qualification plan.
It may stop thermal conditioning after two loaded readings within 3 C
(34 or 36 runs in practice). A non-loaded/unstable plateau is recorded
as nonfatal. This uses the development single-case capture and outputs
CAPTURED_PENDING_FULL_VALIDATION, never READY_FOR_FORMAL. Complete GPU
memory and hardware sampling, runtime settings/quality checks, and formal
evidence integration remain outstanding. Run on the target host only
after the native build and signing have been validated. No automated
GPU experiment is initiated by CI.

## Native development matrix, report and archive

The native development CLI now supports 90-run sequential capture, a report
with per-case statistics, aggregates of case medians, B0/P paired differences,
determinism hash observations and a fail-closed development evidence gate.
Each completed capture indexes all evidence files (excluding the result that
contains its index); reporting checks file membership and hashes, window
evidence, workload, settings/summary identity, visual and frame telemetry.
The archive command invokes an explicit Windows tar.exe, extracts the ZIP
to verify every member against the source index, then writes a SHA-256 sidecar.
No Python is invoked by these commands. Decision audit is separately ported
and comparison tested. The new gate is explicitly not the formal 70.32
FinalGate: signature verification, full GPU/quality/soak and formal artifact
schema parity, plus real Windows GPU execution, are not established.
Do not delete the legacy Python implementation or use these outputs as
formal thesis evidence until those checks are complete.

## Native GPU resource probes

The native process sampler uses Win32 PDH dedicated/shared GPU Process Memory
counters and the installed NVIDIA NVML DLL (System32 only) for target-device
temperature, clock, utilization, P-state and power. Unavailable counters are
null, not zero. Samples are retained only while the Viewer is alive. The
hardware audit summarizes actual-probe measurement windows, loaded GPU
temperature/clock outcomes, memory peaks and resource slopes. It remains
a development diagnostic, not formal host admission or soak certification.
PDH/NVML availability, sampling overhead, and real GPU behavior require
verification on the target host.

## Replacement and trust verification

The decision-audit Python implementation and its Python unit-test file are
removed. Their six core regression behaviors are covered by native self-tests,
and the old matrix's optional --decision-audit mode invokes the native
Release executable (build HairSystem.vcxproj first). This removes
one real runtime implementation rather than leaving two active copies.
The prior decision oracle passed on commit 936c927; the remaining native
tests include the observed, missing, overlapping and invalid cases.

Preparation records a cache-only WinVerifyTrust result and the exact expected
signer SHA-1 thumbprint and signed Viewer SHA-256. Runtime verifies them again.
No online revocation check is performed by this native verifier. Development
asset manifest includes canonical format metadata but retains DEVELOPMENT_FROZEN
and the migration source branch. The baseline contamination audit and eight
frame performance thresholds are now connected. Qualification uses in-process
loaded GPU samples for thermal evidence rather than post-exit utilization.
These are not a claim of formal gate parity or actual GPU execution.

## Native entry point

Run_Thesis_B0_P_Native.ps1 is a Windows PowerShell 5.1 entry point with
explicit Validate, Prepare, Qualification, Matrix and Archive stages. It
does not invoke Python or modify the Git branch. A full expected commit is
mandatory; the native binary hash is pinned at preparation and checked
before later stages. Matrix capture now rechecks the qualification run
count, exact ordering, per-case result digests, artifact indexes and guard
evidence. The proposal CSV schema and descriptive quality metrics are checked
using C++. No actual GPU experiment is initiated by the new CI parser check.
This entry point does not replace the main-branch formal runner, and still
produces only development evidence. Do not present it as READY_FOR_FORMAL.

## Batch Python retirement

Two executable engineering utilities (naming audit and resource estimate) and eight source-contract regression modules are replaced by EngineeringAudits.cpp and SourceContractTests.cpp. The native source test preserves the previous checks, with the package member check updated to the C++ resource implementation. The F5 project test checks the current literal XML layout and exact argument tokens rather than a general XML parser. The legacy verification batch invokes the native resource and source checks; the two historical Windows source workflows also run the replacement tests. The historical manifest.json records the original July package and is intentionally not rewritten. Resource estimates are not measured GPU evidence. The rest of the Python formal runner and its tests remain active.

Retired paths:
- `tools/dev/naming_audit.py`
- `tools/final_stage/hairgpu_novelty01_resource_audit.py`
- `tests/final_stage/test_repository_dedup_contract.py`
- `tests/final_stage/test_viewer_foundation_single_owner.py`
- `tests/final_stage/test_f5_local_capture_project_contract.py`
- `tests/final_stage/test_local_debug_capture_vector_contract.py`
- `tests/final_stage/test_v9_deployment_proof_contract.py`
- `tests/final_stage/test_novelty01_d3d11_binding_counts.py`
- `tests/final_stage/test_visual_evidence_contract.py`
- `tests/final_stage/test_novelty01_package_completion_contract.py`


## Native trajectory, bundle lock and startup test

Guide/follower trajectory and certificate classification comparisons stream
one binary snapshot at a time and reject missing, truncated or mismatched
identities. The legacy final evidence module invokes the native executable
for these operations. The native lock verifies immutable bundle membership,
sizes and hashes; the older batch still calls the existing Python freeze
generator and verifier before creating/rechecking the native lock. The
startup test launches the real Viewer and requires WM_CLOSE followed by
zero exit; reports are checkpointed. It is not a substitute for an actual
GPU startup test. The old safe runtime wrapper has been consolidated into
its original authoritative runtime suite. The obsolete one-time environment
patch generator is retired, since it would restore removed scripts.

## Native detailed analysis and exploratory assets

Power, fault recovery, crossover, LOD and sampled soak analysis now run in ExtendedAnalysis.cpp. Exploratory generation validation and native export run in ExploratoryAsset.cpp. The remaining historical Python runners use a JSON subprocess bridge; their regression tests are retained and run against the C++ implementation. This is not yet removal of the entire legacy runner or formal gate.


## Legacy matrix and core evaluation utilities

Legacy 650 and final5 matrix generation uses native C++ with the original
method-bit order, baseline distinction, run counts and settings hash. The
new commands accept JSON settings (snake_case equivalent of the old options):
--generate-650-config FILE, --generate-final5 FILE. Core evaluation uses
--core-eval-config FILE or --core-eval CLI INPUT TEACHER BUNDLE OUTPUT.
The legacy batch still uses Python for the runtime suite itself. Native
generators refuse to overwrite previous files.


## Regression migration and duplicate facade retirement

Long-run hair stability (including the 1,200-frame CPU analogue), thesis
edit evidence source contracts, extended analysis and exploratory asset
fixtures are now native regression tests. A small CI bridge check remains
to ensure the historical Python callers still reach the C++ implementations.
The redundant runtime-suite package facade is removed; imports now resolve
directly to the single authoritative runtime-suite file. This is a
consolidation, not a native port of that remaining runtime suite.

## Formal report and final gate retirement

The legacy 70.29–70.32 report and final-gate entry points now call the C++ executable, with explicit revision and original session/output layout. The native executable is built, signed using the same certificate as the Viewer, self-tested and pinned at Asset. Eight Python report/gate files are retired. This does not replace Python freeze, matrix, preflight or other legacy stages; migration-branch development evidence remains nonformal. Existing sessions without a pinned native tool must not be resumed through this changed runner.

The shader SS and performance readback source-contract modules are replaced by ShaderSafetyContracts.cpp. All prior assertions are retained as native source checks; the legacy Asset stage runs them after the native binary is signed. These checks are not GPU execution evidence.

## Formal asset retirement

Formal freeze and verification now use the native Preparation.cpp implementation. It preserves the original three canonical members and SHA-256 bundle encoding, requires clean main and the actual Viewer round-trip in both generation and manual import modes, and rejects reparse-point members. Refreeze is explicit; a previous bundle is restored on publication failure when possible. Legacy manual import without a Viewer and dirty-worktree overrides are intentionally no longer supported. Native command: --freeze-formal-asset TEMPLATE BUNDLE VIEWER REPO GIT OPERATOR create|refreeze [ASSET TOPOLOGY SETTINGS]; --verify-formal-asset BUNDLE [VIEWER]. The development bundle remains distinct and cannot become a formal main bundle.

Remaining legacy Python callers now resolve and probe the actual interpreter executable, without passing a launcher-only -3 flag to it. This is temporary compatibility, not a Python-free runner. The native self-test includes a synthetic 90-row report/gate fixture and rejects a tampered Viewer hash. No synthetic fixture is retained as experimental evidence.

## Native preflight

The preflight source checks, all 47 checklist entries, 52 main compute entry points, 3 render-cache entry points, register and constant layout validation, Git identity and optional CSV schema validation are now implemented in NativePreflight.cpp. The header is compiled into the executable. FXC is invoked explicitly for each entry point and its exit code/output is recorded. Formal Asset now runs strict preflight after building and signing the native tool; Prepare retains its legacy matrix checks. The remaining Python matrix calls the native executable as a bridge. Migration-branch preflight is source evidence only.

## Native legacy analyses and orchestration

Preflight, branch-context, H1-H5 conditional research gates, practical edit reports, legacy B8 reports and legacy merge gates are native implementations. The two legacy matrix orchestration wrappers are replaced by LegacyMatrixOrchestrator.cpp. Both intentionally still invoke the remaining Python matrix with a verified interpreter: these are not Python-free end-to-end experiments. The legacy report now pairs by seed as well as scenario/repetition and rejects duplicates, requires explicit payload-zero evidence, and retains full textual state hashes in edit reports. Branch-context overrides that mix evidence are no longer supported. No historical or development evidence is promoted to formal main evidence.

## Native readiness smoke

The B0 and P readiness launchers now build and invoke the native executable without Python. Each capture uses a newly exported, Viewer-validated 100k asset (32 groups per block), 120 warmup and 600 measured frames. Existing Viewer processes must be closed, not killed automatically. The native audit requires strictly increasing source indices and complete core CSV/JSONL parity, 95% finite positive timing, and P mechanism/zero-counter evidence. Readiness remains nonformal; real GPU execution is required to confirm the new path.

The seven-preset Step0 baseline validator and aggregate are now native. The batch entry point builds the native tool and no longer resolves Python. It rejects multiple competing files per preset, validates baseline flags on every frame, requires actual measurement evidence and preserves previous validation files.

The 19 diagnostic phases and 4 exploratory workload families now use DiagnosticOrchestration.cpp. The native plans retain all old arms and flags. A separate historical-oracle CI check compares every phase and arm. Diagnostic execution still calls the legacy matrix; only plan generation is independent of Python. Resume now uses immutable final_plan.json and per-arm started/result records rather than rewriting the plan.

The complete/runtime source contracts now execute in NoveltySourceContracts.cpp. AssetBinding.cpp validates all three actual bundle member SHA-256 hashes and supplies four required Viewer environment bindings. The original direct Python runner is still active for legacy workflows, so its historical binding fixture is retained as a CI oracle from the pinned commit, not copied back into the tree. The historic owner-fix patch/package tool is replaced with --owner-source-archive: read-only verification followed by git archive of the exact committed tree. It does not patch the source or fabricate build/GPU PASS evidence. The previous historical baseline packaging and automatic patch mode are discontinued.

The legacy owner-fix package checks the historical `oldOwnerStillClaimsTarget` repair explicitly. The current shader does not contain that old repair; the archive command therefore fails closed rather than claiming that patch exists. The ordinary source contracts instead validate the current generation-local and fixed-slot ownership paths. No shader algorithm was modified as part of the language migration.

## Native local debugger reporting

Viewer F5 postprocessing and the detached watcher now use the matching Debug/Release HairSystem.exe. Current main links the native reporter into the standard executable; earlier migration builds used a separate project. The native report preserves the diagnostic-only label, complete and recovered streams, measurement-phase statistics, per-second data, SVG graphs, hash list, and explicit path-scoped Git delivery. Recovery refuses ambiguous competing streams and uses a named mutex. Missing Git no longer prevents report generation. Automatic Git push is still opt-in. New derived files use atomic replacement; generated per-second buckets split at phase boundaries and unavailable delta counters are blank rather than fabricated zero. The native report is not a formal data validator.

## Native proxy bookkeeping (Phase 1–7)

The former Phase1 CLI, Streamlit form, SQLite/Excel modules and Phase2–7 research script are replaced by ProxyPipeline.cpp, ProxyResearch.cpp, NativeSqlite.cpp and NativeWorkbook.cpp plus a Windows PowerShell form/launcher. No NumPy/openpyxl/Streamlit runtime is required. Native SQLite loads the Windows system winsqlite3.dll only. XLSX uses a standard uncompressed ZIP32 package with typed cells and frozen headers. It refuses worksheet/cell/ZIP limits rather than silently truncating. Output run directories are immutable; existing databases remain appendable. The linear fit uses one-sided Jacobi SVD, with a rank-aware minimum-norm solution; it is not asserted bit-identical to NumPy. Proxy corrective/contact constants remain explicitly nonformal. The form is Windows-only and synchronous, not a browser app. The original hairgpu_cli remains the proxy calculation owner.

The older final SQLite workbook export is native too: --final-workbook retains all 26 sheets, the SQL comparison queries, validation rows and PASS/FAIL formatting. Existing Python complete-v2 still imports runs into SQLite; it invokes only the native exporter. The 70.30 thermal/clock outcome policy is implemented by FormalOutcomePolicy.cpp with native self-tests and a historical binding regression. The legacy Python matrix still delegates to this executable and remains required; invalid issue structures are now rejected instead of discarded, and nonfinite observed values stay fatal. No formal certification is inferred from workbook generation.

## Native evidence persistence and pre-novelty acceptance

FinalDatabase.cpp ports the previous run/frame alias mapping and availability-mask handling to Windows SQLite. PreNoveltyArchive.cpp checks five acceptance phases (v2) or historical four phases (v1), verifies coverage identities and counts, rejects error/lock markers, imports the three analysis phases, writes the 26-sheet workbook and coverage-only SVGs, snapshots the frozen bundle, and verifies ZIP content by extraction before publishing a completion marker. It uses Windows tar.exe and requires extra temporary disk space for staging/extraction. Existing completion evidence is never overwritten. The remaining Python runtime suite still produces the input artifacts; this does not certify the 70.32 native capture path. CompletionGate.cpp replaces the older standalone completion validator. The frozen asset checker is stricter than the historical standalone check.

Native --final-evidence SESSION OUTPUT now owns the detailed SG-APT re-audit, with source-frame counter joining, GPU pass coverage, applied input parity, independent reference checks, memory/allocation/LOD/soak/power evidence, seed-cluster bootstrap and mixed-source rejection. Its MT19937 bootstrap uses the historical integer seed and 53-bit selection algorithm. Synthetic fixtures exercise missing metrics and repeated delayed samples; full real-GPU parity remains unverified.


## Native seeded-event and BMP implementation ownership

The legacy matrix and final runner now delegate physical seed-event generation and BMP parsing/metrics to the native Release executable. The old algorithm bodies are removed from the active branch. Independent CI parity checks retrieve the pre-change function definitions from the pinned commit 961e8fa47d28d3de74df51085646df5ad66ec296 (not from the current compatibility adapters). Seed tests cover five distinct seeds per scenario and the native BMP sampler accepts explicit axis bounds. Prepare and legacy test launchers build the native dependency before running compatibility checks. The seven remaining Python runtime modules and six Python regression files are still required by the historical execution path; do not claim Python-free formal execution or formal GPU parity from this change.


## Consolidated revision dispatch and native formal window monitor

The 70.30/70.31/70.32 Python revision scripts are replaced by a single compatibility dispatcher, hairgpu_formal_revision.py. The Win32 window acquisition, style lock, primary/client size monitoring, loss grace and revision-specific guard evidence are implemented in WindowGuard.cpp. 70.31 fails immediately on window loss; 70.32 permits only the existing two-second shutdown grace. The old Python process sampler and matrix remain active; the adapter attaches the native monitor to the actual Viewer PID and preserves original nonzero exits. Six redundant revision implementation/test files are retired and the regression cases are consolidated. A native self-test validates the guard exit and grace policy but is not live GPU evidence. Verify the Windows build and actual 1920x1080 Viewer lifecycle before formal use.


## Native legacy case generation

Cartesian case generation, special replay/soak expansion and paired counterbalanced order now invoke native planners. Case normalization, settings hashes and capture/validation remain in the legacy Python path. Native fixtures and a pinned historical oracle verify plan ordering and normalized records. Asset preparation/refreeze and startup20 no longer require a Python interpreter; configuration path resolution uses PowerShell. Pre-novelty tests are consolidated into the existing runtime test module with their cases retained. These changes do not promote development captures to formal evidence.


## Python-independent local preparation and explicit native entry

Use `Run_Thesis_B0_P_Native.ps1 -Stage PrepareOnly -ExpectedCommit <exact SHA> -SigningThumbprint <40 hex> -Repo <repo> -OutputRoot <external directory> -SessionId <id>` for native preparation, qualification and readiness validation. `-Stage CheckPrepared` rechecks frozen inputs, signature, hashes and qualification artifacts. `-Stage Matrix` rechecks readiness and current host conditions; `-Stage RunAll` runs all stages and archive. The FIXED/All scripts accept explicit `-NativeDevelopment`; they reject an unintended checkout of main from the migration branch. This path is development evidence, never formal certification. Native local preparation checks replace Python execution during legacy Prepare/Asset; actual legacy measurement still resolves and pins the interpreter separately. Historical regression remains in CI. No change makes incomplete GPU evidence valid.


The former `hairgpu_formal_revision.py` entry is retired. The existing matrix accepts an explicit revision (or the isolated environment value supplied by PowerShell), binds it to each case and directly calls the native outcome policy and native window monitor via the strict runtime owner. No import-time monkey patch remains. Legacy Python still owns process sampling and remaining output validation; this is not a complete runtime migration.
