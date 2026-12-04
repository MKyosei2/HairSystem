# Thesis final qualification (2026-12-05)

This branch preserves the historical 100k 70.31/70.32 contracts. The new dense
payload/rebase/strict-admission configuration is opt-in, not a claim of speedup.
All tests and timings must refer to the same commit, Release binary, asset
manifest and shader hash. Qualification must precede confirmation.

## Windows execution

From the repository root, after building Release x64 and locating the existing
canonical frozen-100k asset manifest, run:

~~~powershell
python tools/final_stage/hairgpu_final_experiment.py --phase dense-qualification --output out/thesis_dense_qualification --asset-manifest PATH_TO_FROZEN_MANIFEST
python tools/final_stage/hairgpu_final_experiment.py --phase guide-reference --output out/thesis_guide_reference --asset-manifest PATH_TO_FROZEN_MANIFEST --continue-on-error
python tools/final_stage/hairgpu_final_experiment.py --phase mechanisms --output out/thesis_mechanisms --asset-manifest PATH_TO_FROZEN_MANIFEST --continue-on-error
python tools/final_stage/hairgpu_final_experiment.py --phase reference --output out/thesis_follower_reference --asset-manifest PATH_TO_FROZEN_MANIFEST --continue-on-error
python tools/final_stage/hairgpu_final_evidence.py --session out --output out/thesis_final_evidence.json
~~~

Use separate new directories for sensitivity, fault, feedback, memory,
ratio, ablation and confirmation. Select and freeze an arm before confirmatory
measurements; do not choose a winning arm retrospectively. Low-spec measurement
uses the low-spec profile on a physical GTX 1660, not a projected result.

## Interpretation and limits

- Strict admission synchronously reads the admission counters before the
  partial solver. Include its cost in frame time; a small payload capacity can
  still force a real full-dynamic fallback.
- Guide reference uses an independent A12 all-dynamic-candidate SG-APT run.
  Reject it when the post-initialization route is not all-dynamic SG-APT or
  inputs/source identity do not match. Snapshots sample every 120 frames.
- Follower reference remains one-step position error, not a continuous velocity
  reference. The legacy Guide oracle is not an analytic or same-equation oracle.
- Static-sample denominator, invalid samples and issued/resolved reference counts
  are recorded; missing reference coverage cannot establish quality.
- Timing confidence intervals bootstrap distinct seed means, not frames or
  repeated runs of the same seed. Three seeds is a minimum exploratory sample.
- Report conditional outcomes, including failure/inconclusive outcomes. A plan,
  compile, synthetic unit test or unused execution path is not real GPU evidence.
- Do not reinterpret range-derived render counters as actual GPU vertex writes.
- Cross-size asset generation, hair-shape suites, energy, multi-character and
  LOD/other geometry require further implementation or separate measurement.
