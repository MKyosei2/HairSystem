# SG-APT final experiments (Novelty01)

The original 70.31 contract and canonical 100k asset are unchanged. Use the
asset bundle generated in the prior formal session on main. The matrix still
rejects an asset of another provenance or workload. Rebuild from the exact
Novelty01 commit. New options are controlled diagnostics, not historical
70.31 results or proof of superiority.

## Qualification first (PowerShell from repo root)

```powershell
git switch Novelty01
git pull --ff-only origin Novelty01
python -m unittest discover -s tests/final_stage -p 'test_novelty01_*.py' -v
python tools/final_stage/hairgpu_novelty01_preflight.py --repo . --require-fxc
msbuild HairSystem.sln /m /t:Rebuild /p:Configuration=Release /p:Platform=x64 /p:HairGpuStep0ProfileEnabled=false /p:HairGpuFormalBuild=true
```

Set the actual absolute path from the existing formal session (not a dummy):
 
```powershell
$env:HAIRGPU_FROZEN_ASSET_MANIFEST = (Resolve-Path "PATH_TO_PREVIOUS_SESSION/asset/frozen_asset_manifest.json").Path
.\tools\final_stage\Run-NativeDiagnostic.ps1 -Phase qualification -Output evidence/qualification
bin/Release/HairSystemExperiment/HairSystemExperiment.exe --final-evidence evidence/qualification evidence/qualification_report.json
```

Qualification is four actual short B0/P runs (S01 and S15). Check errors,
actual input signatures, partial execution and counter source coverage.
If qualification fails, preserve the output and diagnose it; do not start the
large confirmation matrix. Build and shader gate success alone is not GPU proof.

## Separate phases

```powershell
.\tools\final_stage\Run-NativeDiagnostic.ps1 -Phase diagnostic -Output evidence/diagnostic
.\tools\final_stage\Run-NativeDiagnostic.ps1 -Phase ratio -Output evidence/ratio
.\tools\final_stage\Run-NativeDiagnostic.ps1 -Phase sensitivity -Output evidence/sensitivity
.\tools\final_stage\Run-NativeDiagnostic.ps1 -Phase reference -Output evidence/reference
.\tools\final_stage\Run-NativeDiagnostic.ps1 -Phase fault -Output evidence/fault
.\tools\final_stage\Run-NativeDiagnostic.ps1 -Phase feedback -Output evidence/feedback
.\tools\final_stage\Run-NativeDiagnostic.ps1 -Phase memory -Output evidence/memory
.\tools\final_stage\Run-NativeDiagnostic.ps1 -Phase ablation -Output evidence/ablation
.\tools\final_stage\Run-NativeDiagnostic.ps1 -Phase confirmation -Arm optimized -Output evidence/confirmation
bin/Release/HairSystemExperiment/HairSystemExperiment.exe --final-evidence evidence evidence/final_report.json
```

Choose confirmation settings from diagnostic results and freeze the choice
before confirmation; optimized is a provisional example. Separate independent
sessions in different directories if source or binary changes. Use
`--asset-manifest` instead of the environment variable if preferred.
`--resume` resumes untouched planned arms only, after verifying the same
source commit, binary, template, asset hash and exact plan. It never retries
or overwrites failed/incomplete arms. `--continue-on-error` preserves failures
and executes subsequent arms. Fault runs intentionally retain the unchanged
formal integrity gate and may fail it; inspect actual detector evidence rather
than treating expected failure as a successful benchmark.

## Evidence meaning

- Ratio is a diagnostic **forced dynamic candidate floor** (0/1/5/10/20/30/40/50/60/70/80/90/100%); it never forces static. Report the observed actual dynamic ratio and fallback separately.
- Same-equation reference uses copied live positions after Guide solve and before Follower reconstruction, then runs every Follower through the same root-bind and integration kernels. It measures mapped non-root endpoints; it is not an independent full Guide trajectory oracle.
- Render validation compares partial cache frames with the actual live position buffer. It records checked points, mismatches, nonfinite points and maximum error. No samples means unavailable.
- Buffer inventory records D3D11 descriptor ByteWidth of SG-APT resources at shutdown, not VRAM residency. External performance staging, legacy renderer and allocator overhead are not included. Compare process private memory and DXGI measurements separately.
- Fault tests submit invalid payload index or inconsistent version/ownership once on a real partial frame; detector evidence must come from the matching GPU source frame. Submission alone is not detection or recovery.
- Applied input audit covers selected CPU-side solver-entry inputs, not every GPU input. No audit is performed in timed Performance runs.
- Hypothesis verdicts are conditional to measured conditions and require actual path coverage and matched comparisons. Provisional thresholds in native/HypothesisGate.cpp are not replacements for formal execution contract. An unused path or insufficient samples is INCONCLUSIVE.
- The strict 100k asset contract deliberately remains intact. Cross-size asset
  scaling and an independent full Guide same-equation trajectory reference
  require a separate verified workload contract. They are not established by
  the fixed-workload diagnostics.

No experimental result is bundled or fabricated. Windows build and actual
GPU measurements are required.
