# Native-only experiment migration

Current main builds one HairSystem.exe containing the C++ GUI and experiment commands. The separate experiment project is retired. Formal source/build/signer evidence is pinned to the same executable hash for both roles. The separate T01-T07 practical acquisition uses the frozen completed formal session; its evidence does not count toward the 90-run contract. Legacy custom-control, exploratory and ablation plans still require their own real acquisition validation.

The active thesis design is the paired B0/P revision 70.32 design: 10 pilot + 36 quality + 36 performance + 4 determinism + 4 soak = 90 counted runs, 45 per method. Qualification is outside counted evidence. The workload, GPU admission, signed binaries, window guard, failure policy and evidence identity checks remain mandatory.

## Run paths

- On the migration branch, use `tools/final_stage/Run_Thesis_B0_P_Native.ps1` with the explicit commit and appropriate stage. This produces development evidence only.
- On main **after the migration has been reviewed and merged**, the existing `Run_Thesis_B0_P_Formal_7032_FIXED.ps1` uses the native formal matrix command. It retains the original main-branch admission requirement.
- `Test-NativeOnlyContracts.ps1` checks the tracked source inventory, executable-launch dependencies, native self-tests and paired 90-run plan. CI does not provision or invoke an interpreter.

## Compatibility and limits

The historical multi-method suite, 650 combinations and exploratory/ablation diagnostic measurement modes are **not equivalent to the current signed B0/P acquisition path**. Their planning and/or existing-evidence analysis remains available. New acquisition for these legacy modes is not qualified and returns a nonzero status rather than generating misleading measurement evidence. In particular `Invoke-NativeSuitePlan.ps1` writes explicitly nonformal plan records. Legacy reports and workbook exports consume existing data, not synthetic observations. Historical documents and commit history may still mention the retired implementation.

The source inventory reaching zero retired scripts is not evidence of a real GPU test or of compatibility of every retired experiment. The native 90-run acquisition requires validation on the target Windows/RTX 4070 Ti SUPER host before thesis evidence can be certified. Do not use development results or plan-only artifacts as formal evidence.

## Preparation hardening

The 47-item source preflight now validates the actual native asset-binding implementation and checks the low-end hardware profile as a theoretical target, never as measured GTX evidence. Both the native launcher and local formal preparation run native-only contract checks; the migration launcher also compiles all 55 shader entry points before GPU capture. The native formal plan expands the actual PowerShell `all` argument to S01–S18 and still requires the exact counted 90-run design. The final preparation gate rechecks each qualification matrix and each case's artifact index, input identity and window guard. Read-only NVIDIA queries have bounded retries; measured cases are not silently retried or overwritten. A missing measurement, changed source, invalid signature or corrupt evidence remains fatal. Target hardware validation remains mandatory.


## Further pre-run safeguards

Native frame validation now distinguishes raw CSV counters from unavailable JSONL values using the exact metric-availability bit. Available counters must remain present and equal. Formal cases emit the database consumer's environment, validation and artifact manifest directly from measured evidence. `--export-native-formal-database SESSION SCHEMA OUTPUT` is an offline export of a previously accepted 70.32 session; every case is revalidated, the 90/45/45 counts are enforced and export output is separate from immutable formal evidence. `-PrepareOnly -RetryQualification -SessionId <id>` on the formal FIXED orchestrator preserves a failed qualification attempt outside the active evidence tree and reruns qualification against the same frozen session. `-SyncMain` is explicit and disallowed during retry or resume; without it the local main and locally known origin/main must already match the pinned SHA. New formal runs now always qualify before counted measurement. The migration launcher writes a separate nonformal readiness record. This does not claim arbitrary mid-case recovery or real GPU verification.


## Interrupted formal stage recovery (70.32)

Use `-ResumeInterruptedStage` with the same exact commit and existing SessionId only after a prepared session was interrupted during a counted measurement stage. Completed stages must form the canonical prefix and are revalidated against the native matrix plan, exact seeded timeline, original artifact hashes and frozen executables. The entire unfinished stage is preserved outside the session and is rerun in the original counterbalanced order; this deliberately does not splice partial measured pairs across an interruption. Recorded fatal case or failed matrix evidence blocks recovery. No automatic retry or overwrite of formal measurements is permitted. Downstream report/archive interruption recovery is not provided by this switch. Diagnostic checkpoint logging is excluded from counted runs. The preparation/measurement session JSON is replaced atomically. Database imports preserve explicitly unavailable metrics and distinguish applicability from successful measurement.


The formal and migration Prepare paths now sign the native tool before any local executable self-test, and recheck its signature before reuse. A formal orchestrator holds an exclusive per-session lock until it exits. Migration measurements use the same required frame fields, observed RTX adapter checks and memory/GPU-health validation as formal captures, but remain explicitly nonformal; no certification or main-branch change follows from a development pass. The native database CLI now includes its defining header and the export validates SQLite integrity and foreign keys.


## Merge stabilization

The recovery fixture runs in a separate Windows PowerShell 5.1 process, so CI checks the actual child exit code rather than an inherited `$LASTEXITCODE`. Viewer/DB/XLSX integration steps still fail the workflow on errors and are attempted after a successful native build even when an earlier independent test fails. Session identifiers reject ambiguous or reserved filesystem names. The matrix launcher uses the existing fresh-directory guard exactly once. DB export records missing/not-applicable long-run and thermal evidence as unknown instead of implying success. No GPU measurements or acceptance gates are skipped by these changes.


## Bounded export and merge admission

The formal database converts frame rows in 2048-row transactional batches. Workbook generation streams SQLite rows and ZIP entry content, retaining only a bounded buffer and central-directory metadata. At more than 25,000 frame rows, the main workbook contains a RawFrameIndex and separate .xlsx.frames parts (maximum 25,000 rows each), with an index.json and SHA-256 per part. SQLite remains the authoritative complete evidence store. ZIP32 bounds are enforced per workbook. A synthetic 906,000-row CI fixture checks stream count and worksheet XML; it does not simulate all metric columns or certify actual GPU output. The previous formal export SQL error (metric_id versus derived_metric_id) is fixed.

Process sampling now records elapsed duration, cadence, PID and sample count; missing time/gaps fail integrity. Window shutdown is assessed immediately after process exit, before evidence serialization. Thermal conditioning records live loaded samples separately from idle endpoints. A finite non-loaded/unstable outcome remains nonfatal per 70.32. Development qualification has an explicit retry that preserves old diagnostic evidence. Formal postprocessing recovery (`-ResumePostprocessing`) requires all 90 measured cases to revalidate, retains old downstream artifacts, and reruns report/branch checks/gate/archive without rerunning measurements; a recorded failed gate or branch change is fatal. The pre-run storage estimate uses measured qualification size and 906,000 expected frames. Archives are created and extracted via Windows tar and verified against the source tree by member hashes before publication. No Python or research physics change is introduced.

Preparation readiness is published only after the storage admission succeeds. If every qualification case already passed, a qualification retry revalidates those captures rather than repeating them solely because storage admission failed. Archive output may not be inside the source tree. The raw-frame index records relative paths to the split workbooks.


The formal database identity includes `experiment_profile` so Pilot and Quality runs with otherwise identical measurement settings remain distinct. The native formal exporter rejects mismatched per-profile frame counts and verifies all 906,000 rows, per-run SQL counts, and integrity before Excel output. CI uses the exact 90-run plan and real runtime schema with synthetic rows (`real_measurement=0`, `is_valid=0`) to test the actual split exporter: 37 workbooks, contiguous ranges, SHA-256, worksheet row counts. This is a synthetic storage test, not GPU qualification or formal evidence. The existing migration `PrepareOnly` entry performs signed Prepare, Qualification and CheckPrepared without starting the diagnostic 90-run matrix; run it on the actual Windows GPU host with a trusted signing certificate and exact commit. Do not use its readiness as formal acceptance.
