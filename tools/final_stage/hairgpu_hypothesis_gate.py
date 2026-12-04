"""Conservative conditional SG-APT evidence gates, separate from run integrity.

A finding describes only the observed conditions, never all hair workloads.
Thresholds below are provisional research criteria, not retroactive changes
to the frozen 70.31 execution contract. Keep them fixed before confirmation.
"""
from collections import defaultdict
import math
import random
import statistics

CRITERIA = {
    "minimum_paired_runs": 3,
    "minimum_distinct_partial_samples": 5,
    "minimum_partial_counter_coverage": 0.25,
    "reference_max_mm": 0.5,
    "minimum_reference_frame_coverage": 0.90,
    "frozen_follower_nonroot_points": 96000 * 127,
}


def finite(value):
    return isinstance(value, (int, float)) and not isinstance(value, bool) and math.isfinite(value)


def counter(row, name, reduction="counter_sum"):
    return (row.get("novelty") or {}).get(reduction, {}).get(name)


def observed_local(row):
    n = row.get("novelty") or {}
    return (n.get("route_rows", 0) == n.get("expected_route_rows", -1)
            and n.get("distinct_partial_counter_frames", 0) >= CRITERIA["minimum_distinct_partial_samples"]
            and (n.get("counter_coverage_of_partial") or 0) >= CRITERIA["minimum_partial_counter_coverage"])


def guide_quality(row):
    n = row.get("novelty") or {}
    q = n.get("quality_cumulative") or {}
    if n.get("actual_controls", {}).get("same_follower_reference"):
        return None
    if (not q.get("samples") or not q.get("static_samples") or
            not finite(q.get("max_mm")) or not finite(q.get("false_static")) or
            not finite(q.get("invalid_samples")) or not reference_covered(n)):
        return None
    return q["invalid_samples"] == 0 and q["false_static"] == 0 and q["max_mm"] <= CRITERIA["reference_max_mm"]


def reference_covered(n):
    issued, resolved = n.get("reference_issued_frames"), n.get("reference_resolved_frames")
    return (finite(issued) and finite(resolved) and issued > 0 and
            CRITERIA["minimum_reference_frame_coverage"] <= resolved / issued <= 1)


def runtime_controls(row):
    ignored = {"HAIRGPU_N01_GROUND_TRUTH", "HAIRGPU_N01_GROUND_TRUTH_INTERVAL",
               "HAIRGPU_N01_APPLIED_INPUT_AUDIT"}
    controls = row.get("runtime_controls")
    return ({k: v for k, v in controls.items() if k not in ignored}
            if isinstance(controls, dict) and controls else None)


def seed_ci(observations):
    clusters = defaultdict(list)
    for seed, value in observations:
        if finite(value):
            clusters[seed].append(value)
    means = [statistics.mean(v) for _, v in sorted(clusters.items())]
    if len(means) < CRITERIA["minimum_paired_runs"]:
        return None
    rng = random.Random(20261205)
    draws = sorted(statistics.mean(rng.choices(means, k=len(means))) for _ in range(4000))
    return [draws[99], draws[3899]]


def result(status, detail, **extra):
    return {"status": status, "detail": detail, **extra}


def aggregate(findings, missing):
    statuses = {item["status"] for item in findings}
    if statuses == {"SUPPORTED"} and not missing:
        status = "SUPPORTED"
    elif statuses == {"NOT_SUPPORTED"}:
        status = "NOT_SUPPORTED"
    else:
        status = "INCONCLUSIVE"
    return {"status": status, "scope": "evaluated conditions only; not universal or an award claim",
            "conditions": findings, "unresolved": missing}


def evaluate(rows, pairs):
    valid = [r for r in rows if r.get("status") == "OBSERVED"]
    index = {(r["arm"], r["profile"], r["scenario"], r["seed"], r["repetition"], r["variant"]): r
             for r in valid}
    groups = defaultdict(list)
    quality_pairs = defaultdict(list)
    for p in pairs:
        key = (p["scenario"], p["control"], p["seed"], p["repetition"])
        if p["profile"] in {"formal", "smoke", "pilot"}:
            quality_pairs[key].append(p)
        if p["profile"] == "performance":
            groups[(p["arm"], p["scenario"], p["control"])].append(p)

    out = {h: [] for h in ("H1", "H2", "H3", "H4", "H5")}
    missing = {h: [] for h in out}
    for (arm, scenario, control), comparisons in groups.items():
        hypothesis = {"B0": "H1", "A1": "H2", "A8": "H4", "A12": "H5"}.get(control)
        if hypothesis is None:
            continue
        key = f"{arm}/{scenario}/{control}"
        if len({p["seed"] for p in comparisons}) < CRITERIA["minimum_paired_runs"]:
            missing[hypothesis].append(key + ": too few independent paired runs")
            continue
        conditions, timing, eligible_seeds = [], [], set()
        for p in comparisons:
            identity = (arm, "performance", scenario, p["seed"], p["repetition"])
            proposal = index.get((*identity, "P"))
            baseline = index.get((*identity, control))
            if not proposal or not baseline:
                continue
            # Quality may be in a separate arm/profile. Require observed CPU
            # input parity for the same scenario, seed, repetition and control.
            candidates = quality_pairs[(scenario, control, p["seed"], p["repetition"])]
            q_matches = []
            for q in candidates:
                qp = index.get((q["arm"], q["profile"], scenario, q["seed"], q["repetition"], "P"))
                qb = index.get((q["arm"], q["profile"], scenario, q["seed"], q["repetition"], control))
                if not qp or not qb or q.get("actual_input_mismatch_frames") != 0:
                    continue
                if (not p.get("source_identity") or p["source_identity"] != q.get("source_identity") or
                        not runtime_controls(proposal) or not runtime_controls(baseline) or
                        runtime_controls(qp) != runtime_controls(proposal) or
                        runtime_controls(qb) != runtime_controls(baseline)):
                    continue
                # Compare actual recorded configuration across quality/performance.
                def controls(r):
                    return (r.get("novelty") or {}).get("actual_controls", {})
                keys = ("group_count", "groups_per_block", "payload_capacity", "compact_follower_points", "dynamic_ratio_threshold", "gpu_only_timing")
                if any(controls(qp).get(k) != controls(proposal).get(k) for k in keys):
                    continue
                q_matches.append(qp)
            if not q_matches:
                continue
            count_before = len(conditions)
            timing_delta = None
            if hypothesis == "H1":
                if not observed_local(proposal) or not counter(proposal, "static_reuse"):
                    continue
                quality = [guide_quality(q) for q in q_matches]
                if all(v is None for v in quality):
                    continue
                timing_delta = p["delta_p95_ms_P_minus_control"]
                conditions.append(all(v is True for v in quality if v is not None)
                                  and timing_delta < 0)
            elif hypothesis == "H2":
                pa, ba = proposal.get("allocation_inventory"), baseline.get("allocation_inventory")
                pm, bm = proposal.get("memory"), baseline.get("memory")
                if not pa or not ba or not pm or not bm or not observed_local(proposal):
                    continue
                if not all(finite(m.get(k)) for m in (pm, bm)
                           for k in ("peakProcessPrivateMiB", "peakDxgiLocalUsageMiB")):
                    continue
                conditions.append(pa["payload_bytes"] < ba["payload_bytes"]
                                  and pa["requested_bytes"] < ba["requested_bytes"]
                                  and pm["peakProcessPrivateMiB"] < bm["peakProcessPrivateMiB"]
                                  and pm["peakDxgiLocalUsageMiB"] < bm["peakDxgiLocalUsageMiB"])
            elif hypothesis == "H4":
                if not observed_local(proposal) or not observed_local(baseline) or not counter(proposal, "block_skipped"):
                    continue
                delta = p.get("gpu_pass_p95_delta_ms", {}).get("blockClassificationGpuMilliseconds")
                if not finite(delta):
                    continue
                passes = "blockClassificationGpuMilliseconds"
                if any(r["performance"]["gpu_passes"][passes]["coverage"] < 0.25 for r in (proposal, baseline)):
                    continue
                quality = [guide_quality(q) for q in q_matches]
                if all(v is None for v in quality):
                    continue
                timing_delta = delta
                conditions.append(delta < 0 and all(v is True for v in quality if v is not None))
            elif hypothesis == "H5":
                n = proposal.get("novelty") or {}
                nb = baseline.get("novelty") or {}
                if not n.get("full_dynamic_frames") or not observed_local(baseline):
                    continue
                if n.get("route_rows") != n.get("expected_route_rows"):
                    continue
                timing_delta = p["delta_p95_ms_P_minus_control"]
                conditions.append(timing_delta < 0)
            if len(conditions) > count_before:
                eligible_seeds.add(p["seed"])
                if timing_delta is not None:
                    timing.append((p["seed"], timing_delta))
        if len(eligible_seeds) < CRITERIA["minimum_paired_runs"] or len(conditions) != len(comparisons):
            missing[hypothesis].append(key + ": incomplete path, quality, input or metric coverage")
        else:
            ci = seed_ci(timing)
            status = "NOT_SUPPORTED" if not all(conditions) else (
                "SUPPORTED" if hypothesis == "H2" or (ci is not None and ci[1] < 0) else "INCONCLUSIVE")
            out[hypothesis].append(result(status, key, paired_runs=len(conditions),
                independent_seeds=len(eligible_seeds), passed_pairs=sum(conditions),
                timing_delta_ci95=ci,
                rule="complete matched seed pairs, quality gates and negative timing CI for timing hypotheses"))

    for row in valid:
        n = row.get("novelty") or {}
        if not n.get("actual_controls", {}).get("same_follower_reference"):
            continue
        key = row["arm"] + "/" + row["case"]
        render = row.get("render_cache") or {}
        count = n.get("follower_reference_samples_cumulative")
        invalid = n.get("invalid_follower_reference_samples_cumulative")
        error = n.get("follower_max_error_mm_cumulative")
        writes = counter(row, "follower_written")
        source_count = n.get("distinct_partial_counter_frames", 0)
        if not (observed_local(row) and n.get("actual_controls", {}).get("compact_follower_points")
                and reference_covered(n) and finite(count) and count > 0 and finite(invalid) and finite(error)
                and finite(writes) and render.get("validation_available") is True
                and render.get("checked_points", 0) > 0 and render.get("partial_frames", 0) > 0):
            missing["H3"].append(key + ": compact path/reference/cache validation not fully observed")
            continue
        passed = (invalid == 0 and error <= CRITERIA["reference_max_mm"]
                  and render.get("mismatched_points") == 0 and render.get("nonfinite_points") == 0
                  and writes < source_count * CRITERIA["frozen_follower_nonroot_points"])
        out["H3"].append(result("SUPPORTED" if passed else "NOT_SUPPORTED", key,
            follower_samples=count, max_error_mm=error, checked_cache_points=render["checked_points"],
            actual_nonroot_writes=writes, observed_source_frames=source_count,
            scope="one-step same-equation Follower and render cache, not independent Guide trajectory"))

    result_map = {}
    for hypothesis in out:
        if not out[hypothesis] and not missing[hypothesis]:
            missing[hypothesis].append("No eligible measurement pairs or reference runs")
        result_map[hypothesis] = aggregate(out[hypothesis], missing[hypothesis])
    result_map["criteria"] = dict(CRITERIA)
    return result_map
