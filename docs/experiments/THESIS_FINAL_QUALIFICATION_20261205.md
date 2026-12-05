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


## Extended evaluation (separate experimental contracts)

All commands require a freshly built Release x64 viewer, committed sources,
and unique output directories. Use the existing canonical frozen-100k manifest
for final_experiment phases; set HAIRGPU_FROZEN_ASSET_MANIFEST or pass
--asset-manifest with the actual existing path. Do not change the historical bundle.

~~~powershell
python tools/final_stage/hairgpu_final_experiment.py --phase follower-trajectory --output out/follower_trajectory --arm qualified --continue-on-error
python tools/final_stage/hairgpu_final_experiment.py --phase crossover --output out/crossover --arm qualified --continue-on-error
python tools/final_stage/hairgpu_final_experiment.py --phase power --output out/power --arm qualified --continue-on-error
python tools/final_stage/hairgpu_final_experiment.py --phase lod --output out/lod --arm qualified --continue-on-error
python tools/final_stage/hairgpu_final_experiment.py --phase fault --output out/fault --continue-on-error
python tools/final_stage/hairgpu_exploratory_suite.py --phase scale --output out/scale --quality
python tools/final_stage/hairgpu_exploratory_suite.py --phase shape --output out/shape --quality
python tools/final_stage/hairgpu_exploratory_suite.py --phase multi-scalp --output out/multi_scalp --quality
python tools/final_stage/hairgpu_exploratory_suite.py --phase fiber-patch --output out/fiber_patch --quality
python tools/final_stage/hairgpu_final_evidence.py --session out --output out/extended_evidence.json
~~~

- Scale: 25k/50k/100k displayed strands; 32/64/128 points. Exploratory
  manifest schema, native export+validation and hashes; not the frozen
  canonical 70.31/70.32 dataset. Shape length is a generator reference value,
  not a claim that every strand has that exact physical arc length.
- Shape: reference 100/500/1000 mm and synthetic straight/wave/helix.
- Follower trajectory: deterministic stratified sample of up to 128 followers,
  current and previous positions, every 120 frames; full-update reference
  must pass route and observed-write checks. Not exhaustive all-frame quality.
- Fault recovery: three consecutive observed clean partial counter frames.
  Missing source frames cannot establish recovery or geometric correctness.
- Energy: integrate adjacent single-board nvidia-smi samples with bounded
  gaps. Board energy during sampled process lifetime including warm-up;
  not isolated HairSystem energy or whole-PC consumption.
- Crossover: report only measured negative-to-positive p95 brackets at
  observed dynamic ratios, matched configuration and at least three seeds.
  Missing brackets are inconclusive; no automatic policy calibration.
- LOD: true instanced-ribbon draw reduction (all guides and strided followers);
  fixed levels and 120-frame switching. Physics workload remains full.
  This is render LOD, not a simulation topology/particle LOD transition.
- Multi-scalp: two separate scalp islands with remapped root triangles and
  Guide/Follower indices in one scene, shared animation rig; S01 only.
  Independent character animation and arbitrarily many characters are not supported.
- Fiber patch: suspended straight fibers rooted to a planar two-triangle surface,
  same solver, no head/body colliders. This is a transfer prototype, not a
  calibrated textile, fur or woven-cloth material model.
- GPU measurement, native asset roundtrip, CI and hypothesis validation are
  separate gates. No synthetic test constitutes experimental evidence.

## SS correctness hardening

The clean-block shortcut now requires a live per-group static certificate
(cache/extension versions, source/validation age, finite cached and endpoint
positions). Full classification also rejects non-finite previous start points
and incompatible cache topology. A stale or malformed guide dirty interval
requests a full follower range rather than silently declaring it clean.
Formal comparison checks guide buffer bounds and both reference and proposal
finiteness before calculating metrics; negative sentinel or non-finite metrics
are excluded from valid denominators and counted as invalid, including mapped
follower coverage. These changes preserve buffer layouts and require a fresh
Release build and new qualification timings; they do not establish zero missed
updates, GPU race freedom or physical error bounds. The regression tests are
source-contract tests, not real GPU evidence.

`python -m unittest discover -s tests/final_stage -p test_novelty01_ss_correctness.py -v`

Cache age is now enforced on the full classifier as well as the shortcut;
expired certificates must pass through dynamic work before reuse. Normal cache
rebuilds stamp topology, reject non-finite local coordinates, and do not carry
an incompatible topology's previous local endpoint. Shadow NaN errors force
revalidation; baseline fallback flags also mark guide dirty ranges. The SS
source tests run in the existing Windows Build and Test workflow.

## SS ownership and recovery hardening

- Reset owner tables before initialization or a new contiguous baseline rebase.
  Publish the actual destination generation in partial dispatch constants.
- Fixed-slot remap reuses only its own matching owner; the non-optional
  ablation carries slots once and publishes ownership without scattering
  obsolete owner references into extensions. Formal invariants distinguish
  optional static groups from intentionally retained non-optional slots.
- Strict non-fault qualification reads post-remap counters before live
  physics; rejection triggers the existing capacity-admission fallback
  reason. Both readbacks are included in capacityGuardMs. Fault experiments
  retain their diagnostic route and are not a safety guarantee.
- Even/odd repair dispatches separate neighboring segment reads/writes;
  shared-point resolution restricts writes to the owning endpoint and
  follower propagation uses a conservative two-segment halo for bends.
- These are source-level changes, not evidence of race freedom or measured
  correctness. Rebuild and rerun qualification, fault recovery, ablations,
  and timing. Historical results must not be relabeled as this commit.

Final static endpoints are checked against the reused certificate after
neighboring constraint/repair passes. A drift beyond the static position
threshold invalidates the certificate for the next frame. Non-optional static
slots are retained during transitions. Evidence aggregation excludes mixed
source identities across seeds and known applied-input mismatches; invalid
trajectory samples are inconclusive. Sampled RMSE first/last values and the
descriptive slope per 1000 frames help inspect long-term drift (not a proof of
continuous error bounds or a substitute for a soak run).

## Independent sampled certificate audit

Quality trajectory runs now capture the actual pre-solve group flag buffer
alongside Guide snapshots; full-dynamic frames are explicitly marked and do
not contribute static samples. The manifest binds the classification artifact.
The analysis joins identical frames and compares both endpoints of each
classified-static group against the independent A12 trajectory. It reports
coverage, invalid samples, maximum discrepancy and threshold exceedances.
This is sampled accumulated trajectory disagreement, not causal false-negative
rate, and cannot establish all-frame zero missed updates. Additional list,
child, SDF, linked-list and follower point bounds checks were added to the
SG-APT shader. Other shaders and GPU synchronization still require validation.

## Remaining qualification gates

Determinism now requires three distinct repetitions and all three recorded
hashes, with equality within the same seed/variant/scenario; missing hashes
are failures, not successful equality. The final report rechecks the matrix.
Soak adds a provisional 108000-frame, 90% telemetry coverage and <=1 MiB/min
memory growth criterion; missing evidence is inconclusive. Fault recovery
adds a provisional 120-frame deadline and detects observed subsequent relapse;
post-confirmation support requires five or more observed partial samples and
90% coverage. These new criteria are proposals fixed before confirmation,
not historical results or proof of leak-free/geometry-correct execution.

## Performance-preserving scheduling refactor

The pre-solve range pass now builds only the guide ranges consumed by the
solver. Follower/render intervals are produced once after repair, eliminating
an unused pre-solve follower pass and duplicate range counters. Existing
GPU-generated indirect arguments dispatch the compacted dynamic/static/repair
lists rather than launching groupCount threads for each list kernel. The
non-optional arm skips a remap dispatch that was guaranteed to return. The
clean-block shortcut tests cheap eligibility before loading endpoint data.
The safety predicates, equation/iteration counts, strict admission readbacks,
reference instrumentation and direct-dispatch ablation remain intact. This
changes workload submission and accounting, not proof of speedup; rebuild,
re-run quality gates and time paired runs on the same commit.

## Why P can be slower: measured cost attribution

Run the same built Release viewer with a fresh output directory:

```powershell
python tools/final_stage/hairgpu_final_experiment.py --phase performance-causes --output results/performance_causes_20261205
python tools/final_stage/hairgpu_final_evidence.py --session results/performance_causes_20261205 --output results/performance_causes_report.json
```

Four successive B0/P configurations isolate strict CPU admission, dense
payload layout (which requires strict admission), and baseline-history rebase.
Each has three seeds in S01/S11/S15 and separate formal quality and
performance runs. The existing crossover/feedback/mechanisms phases remain
available for actual dynamic ratio, feedback synchronization and ablations.
The report joins delayed counters to their source frame, gives conditional
partial/full-route and dynamic-ratio-bin timing, per-stage coverage and mean
cost, observed work counters, and matched changes in the paired p95 gap.
Do not sum p95s, treat missing timings as zero, subtract CPU wait from GPU
elapsed time, interpret estimated bytes as measured bandwidth, or infer
causal effects from workload correlations. Require quality and input parity
before comparing speed; no new measured performance claims are made here.

The earlier two strict admission readbacks are now consolidated into one
post-metadata/pre-physics check. Raw count bounds and remap/owner failure
checks remain; indirect argument generation clamps list counts, remap bounds
its compacted rank, and B4 migration bounds source indices. The migration
comparison now reads counters through its existing UAV rather than binding
the same resource simultaneously as SRV and UAV. Static application preserves
the classifier's transform state (the transition pass already stamps root
version), so follower dirty propagation cannot lose that reason. Fault
injection remains separate. Revalidate capacity/owner fault cases and both
P/B4 before using timings; synchronization cost is still counted in the frame.

## Consolidated block and guide range work

Block invalidation and rebuild now execute within the same block-owner thread;
there is no separate global dispatch between them. Contiguous uniform Guide
layouts use one 64-lane workgroup per Guide, locally reducing begin/end/flags
and publishing once. This replaces clear + atomic scatter, plus the separate
post-solve count pass, without changing the dirty predicate or guard band.
Nonuniform layouts retain the old scatter path. The standalone legacy
entrypoints are retained for compatibility. Follower propagation reuses its
already validated parent interval. Re-run all formal quality and performance
arms: the reduction changes scheduling, not equations, and may not win for
every GPU or workload.

The normal legacy readback now transfers counters and requested quality metrics
only. Dynamic/repair lists are retained exclusively for the interactive thesis
update-color view. CPU-side Guide/Follower list reconstruction and the
performance wrapper's dummy follower vector have been removed; telemetry
reads the actual GPU dirty-follower count. A pending formal metric Map no
longer consumes its slot prematurely. On the 508000-group asset, the two
legacy list copies would otherwise total 4064000 bytes per submitted slot;
this is a logical transfer reduction, not measured PCIe bandwidth. The
existing query-gated performance feedback controller is retained.

## Stage 5–7: shared root frames and stable parallel scan

A new root-frame pass stores current/previous root bases once per Guide,
using the same triangle, barycentric and basis equations as the prior mode-2
per-group evaluation. Both partial and baseline rebase paths refresh it.
The block-total scan now uses 256 lanes with contiguous tiles and an integer
prefix over tile totals; output ranks remain stable. The preflight map is
updated for both the preceding guide reduction and the new root-frame pass.
These are source changes, not measured speedup or bitwise GPU parity proof.

Optional-payload owner publication now uses the compacted dynamic list and
its indirect arguments, retaining full-slot publication for nonoptional
arms. Old-generation retirement and payload data copies remain necessary
for the present ownership contract; no unsafe in-place aliasing is used.
Fixed-index runs no longer allocate B4 migration buffers. Quality-only
metric storage is allocated only for reference modes; the invariant shader
binds no unused metric UAV. Root-frame storage is included in buffer audits.
The root angular displacement uses the half-angle identity instead of two
transcendentals; floating-point rounding may differ near a threshold, so
rerun classification/trajectory quality validation. The full classifier,
watchdog, cache check, shared-point passes and safety invariants still run;
their elimination would need independent correctness evidence.

## Persistent fixed-slot storage

Fixed-index payload slots now keep a single physical data buffer; the four
owner tables and their generation/version/retire checks are retained. The
old data SRV is unbound when writing fixed slots. Existing valid payloads
stay in place, and only newly admitted slots are initialized. Classification
reads the persistent buffer before remap; the solver writes it afterwards
on the ordered immediate context. Dense rank storage still uses distinct
source and destination buffers because ranks can change. This optimization
also applies to nonoptional fixed-slot comparisons so that their copy cost
is not artificially inflated. The allocation audit reports actual buffers.
Counter bytes now exclude nonexistent fixed-slot copies. Fault/rebase and
quality comparisons must be rerun; no numerical equivalence is claimed yet.
The owner-list regression checks were updated to require current compacted
list binding and bounded indices instead of the old unconditional scan.

## Fused watchdog/cache and shared endpoint fast path

Normal post-solve CacheUpdate performs the same watchdog test first, with
one full coverage counter increment instead of per-Group contention. Both
checks share endpoint reads; all groups remain covered and watchdog failure
metadata is preserved before any cache early return. Watchdog GPU time is
now included in CacheUpdate, not a separately timed pass. Baseline history
rebase retains its separate behavior. For validated contiguous topology,
parent end and child start reference the identical point record, with one
owner writer per endpoint; resolving two materialized copies is redundant.
The owned-endpoint path checks indices and preserves the finite-position
and previous-position repair behavior. Nonuniform and injected-fault runs
retain the candidate/resolve path. Scratch candidates are allocated only
when that path is used. Compare both paths against quality references before
claiming equivalence; these are not measured performance results.

Candidate classification no longer performs three classes of global atomic
counting that the mandatory prefix scan overwrites. The scan remains the
single authoritative count source. Clean static owner validation avoids
redundant metadata stores. Fixed-slot retirement compares the remapped
current generation (not the old generation); a retained owner is counted
as reuse rather than allocation, preserving its original allocation epoch.
Historical allocation/retirement counters are not directly comparable to
this corrected accounting. Full certificate and invariant coverage remains.
