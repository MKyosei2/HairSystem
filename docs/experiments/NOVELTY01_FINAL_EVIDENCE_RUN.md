# SG-APT final experiment entry point (experimental)
 
Use the `Novelty01` branch and rebuild Release x64 from the exact commit before
measurement. The existing 70.31 contract and frozen asset remain unchanged.
The "original" arm denotes old control settings on the new source, not the
historical 70.31 binary.

## Run from the repository root in PowerShell

```powershell
python -m unittest discover -s tests/final_stage -p 'test_novelty01_*.py' -v
python tools/final_stage/hairgpu_novelty01_preflight.py --repo . --require-fxc
msbuild HairSystem.sln /m /t:Rebuild /p:Configuration=Release /p:Platform=x64 /p:HairGpuStep0ProfileEnabled=false /p:HairGpuFormalBuild=true
python tools/final_stage/hairgpu_final_experiment.py --phase diagnostic --output evidence/final_diagnostic
python tools/final_stage/hairgpu_final_evidence.py --session evidence/final_diagnostic --output evidence/final_diagnostic_report.json
```

The diagnostic phase uses short real GPU runs of B0 and P across four settings
arms. Inspect route/counter coverage, actual input signatures, and reference
error before selecting settings. Do not use smoke timing as publication proof.
Each output directory must be new.

Additional phases (run after a successful build and diagnostic; each has its own output):
 
```powershell
python tools/final_stage/hairgpu_final_experiment.py --phase sensitivity --output evidence/final_sensitivity
python tools/final_stage/hairgpu_final_experiment.py --phase feedback --arm optimized --output evidence/final_feedback
python tools/final_stage/hairgpu_final_experiment.py --phase ablation --output evidence/final_ablation
python tools/final_stage/hairgpu_final_experiment.py --phase confirmation --arm optimized --output evidence/final_confirmation
python tools/final_stage/hairgpu_final_evidence.py --session evidence/final_confirmation --output evidence/final_confirmation_report.json
```

Choose the confirmation arm from diagnostic results, freeze the choice before
confirmation, and record selection criteria. The example uses optimized
provisionally, not because it has demonstrated superiority. Async feedback is
experimental and isolated in the feedback phase; it is not enabled by default.
Do not overwrite previous failures or select only favorable runs.

The audit distinguishes CPU route decisions from delayed GPU counter samples,
measured frames from cumulative quality samples, and logical payload capacity
from process memory. The follower reference metric covers mapped non-root
endpoints against the existing one-step legacy solver, not a continuous
trajectory or same-equation full SG-APT reference. Render error is not independently
measured. Applied-input signatures cover selected CPU-side inputs, not every
GPU input. The final report intentionally does not assert H1-H5 support.

Not yet covered by this revision: arbitrary asset scaling outside the frozen
100k formal workload, independent fault-injection cases, complete point-level
GPU compaction, same-equation reference, and buffer-by-buffer resident memory
accounting. Actual Windows build, shader compilation and GPU runs must be
verified before drawing conclusions.
