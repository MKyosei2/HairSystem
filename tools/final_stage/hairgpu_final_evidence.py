"""Re-audit real matrix outputs; never treat an unused path as a passing hypothesis."""
from __future__ import annotations

import argparse
import csv
import hashlib
import json
import math
import random
import statistics
import subprocess
import tempfile
from pathlib import Path

BUDGET = 1000.0 / 60.0
COUNTERS = {"dynamic": 0, "static_reuse": 1, "dirty_blocks": 8,
            "dirty_groups": 9, "payload_active": 13, "overflow": 14,
            "false_static": 15, "dirty_followers": 18, "block_skipped": 39,
            "follower_written": 43, "render_written": 44,
            "owner_mismatch": 35, "owner_duplicate": 37, "invalid_payload": 38,
            "version_mismatch": 36, "descriptor_violation": 62, "nan": 59, "inf": 60,
            "repair_failure": 22, "dirty_render_points": 19, "full_dynamic_requested": 23,
            "dispatch_mismatch": 48, "cache_hits": 10, "cache_misses": 11,
            "transitions": 6, "payload_allocated": 32, "payload_retired": 33,
            "payload_reused": 34, "guide_dirty_ranges": 40,
            "group_read_bytes": 53, "group_write_bytes": 54,
            "payload_read_bytes": 55, "payload_write_bytes": 56, "state_copy_bytes": 57}
GPU_PASSES = ("gpuHairMilliseconds", "gpuSimulationMilliseconds",
              "blockClassificationGpuMilliseconds", "groupClassificationGpuMilliseconds",
              "compactionGpuMilliseconds", "staticTransformGpuMilliseconds",
              "dynamicSolveGpuMilliseconds", "velocityRecoveryGpuMilliseconds",
              "repairSolveGpuMilliseconds", "boundaryRepairGpuMilliseconds",
              "cacheUpdateGpuMilliseconds", "watchdogGpuMilliseconds",
              "followerReconstructionGpuMilliseconds", "renderPreparationGpuMilliseconds",
              "hairDrawGpuMilliseconds", "telemetryReductionGpuMilliseconds")
COST_COVERAGE = 0.90


def _native_json(command, operation, payload):
    exe = Path(__file__).resolve().parents[2] / "bin/Release/HairSystemExperiment/HairSystemExperiment.exe"
    if not exe.is_file():
        raise ValueError("Build HairSystemExperiment.vcxproj Release x64 before native analysis")
    with tempfile.TemporaryDirectory() as temp:
        inp = Path(temp) / "input.json"
        inp.write_text(json.dumps(payload, ensure_ascii=False, allow_nan=False), encoding="utf-8")
        try:
            cp = subprocess.run([str(exe), command, operation, str(inp)], capture_output=True, text=True, encoding="utf-8", timeout=3600)
        except (OSError, subprocess.SubprocessError) as exc:
            raise ValueError(str(exc)) from exc
        if cp.returncode:
            raise ValueError(cp.stderr.strip() or "Native analysis failed")
        return json.loads(cp.stdout)


def power_summary(path, max_gap=5.0):
    return _native_json("--extended-analysis", "power", {"path":str(path), "max_gap":max_gap})


def fault_recovery(current, sources, submitted, detected, required=3):
    return _native_json("--extended-analysis", "fault", dict(current=current,sources=sources,submitted=submitted,detected=detected,required=required))


def crossover(rows, pairs):
    return _native_json("--extended-analysis", "crossover", dict(rows=rows,pairs=pairs))


def lod_summary(path, first, stop, stride, cycle=False):
    return _native_json("--extended-analysis", "lod", dict(path=str(path),first=first,stop=stop,stride=stride,cycle=cycle))


def soak_qualification(record, process, minimum_frames=108000):
    return _native_json("--extended-analysis", "soak", dict(record=record,process=process,minimum_frames=minimum_frames))


def evaluate_hypotheses(rows, pairs):
    exe = Path(__file__).resolve().parents[2] / "bin/Release/HairSystemExperiment/HairSystemExperiment.exe"
    with tempfile.TemporaryDirectory() as td:
        path = Path(td) / "hypothesis.json"
        path.write_text(json.dumps({"rows": rows, "pairs": pairs}, ensure_ascii=False, allow_nan=False), encoding="utf-8")
        cp = subprocess.run([str(exe), "--hypothesis-gate", str(path)], capture_output=True, text=True, encoding="utf-8", timeout=3600)
        if cp.returncode:
            raise ValueError(cp.stderr.strip() or "Native hypothesis gate failed")
        return json.loads(cp.stdout)


def _native_trajectory(*args):
    exe = Path(__file__).resolve().parents[2] / "bin/Release/HairSystemExperiment/HairSystemExperiment.exe"
    if not exe.is_file():
        raise ValueError("Build HairSystemExperiment.vcxproj Release x64 before trajectory analysis")
    try:
        cp = subprocess.run([str(exe), *map(str, args)], capture_output=True, text=True, encoding="utf-8", timeout=3600)
    except (OSError, subprocess.SubprocessError) as exc:
        raise ValueError(f"Native trajectory analysis failed: {exc}") from exc
    if cp.returncode:
        raise ValueError(cp.stderr.strip() or "Native trajectory validation failed")
    return json.loads(cp.stdout)


def compare_trajectory(left, reference, first, stop, dt=1/60):
    return _native_trajectory("--compare-trajectory", left, reference, first, stop, dt)


def audit_static_classification(left, reference, classification, first, stop, threshold_mm=0.5):
    return _native_trajectory("--audit-static-classification", left, reference, classification, first, stop, threshold_mm)


def load(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def number(value):
    try:
        x = float(value)
        return x if math.isfinite(x) else None
    except (ValueError, TypeError, OverflowError):
        return None


def quantile(values, p):
    ordered = sorted(values)
    if not ordered:
        return None
    pos = (len(ordered) - 1) * p
    lower, upper = math.floor(pos), math.ceil(pos)
    return ordered[lower] + (ordered[upper] - ordered[lower]) * (pos - lower)


def read_frames(path, expected, frame_times_out=None):
    ids, times = [], []
    pass_times = {key: [] for key in GPU_PASSES}
    with path.open(encoding="utf-8-sig", newline="") as stream:
        for row in csv.DictReader(stream):
            ids.append(int(row["sourceFrameIndex"]))
            value = number(row.get("frameMilliseconds"))
            if value is None or value <= 0:
                raise ValueError("invalid frame duration")
            times.append(value)
            for key in GPU_PASSES:
                gpu = number(row.get(key))
                if gpu is not None and gpu > 0:
                    pass_times[key].append(gpu)
    if expected <= 0 or len(ids) != expected or ids != list(range(ids[0], ids[0] + expected)):
        raise ValueError("frame count or continuity mismatch")
    if frame_times_out is not None:
        frame_times_out.update(zip(ids,times))
    return {"first": ids[0], "stop": ids[-1] + 1, "count": len(ids),
            "mean": statistics.mean(times), "median": statistics.median(times), "p95": quantile(times, .95),
            "p99": quantile(times, .99), "maximum": max(times),
            "fps": 1000 / statistics.mean(times),
            "budget_ratio": sum(x <= BUDGET for x in times) / len(times),
            "gpu_passes": {key: {"mean": statistics.mean(v) if v else None,
                                  "p95": quantile(v, .95), "count": len(v),
                                  "coverage": len(v) / len(times)} for key, v in pass_times.items()}}


def read_novelty(path, first, stop, frame_ms=None):
    current, sources, values = {}, {}, {name: [] for name in COUNTERS}
    seen_frames = set()
    last_quality = None
    admission = []
    guard_costs = []
    reference_bad = reference_rows = 0
    reasons = {}
    with path.open(encoding="utf-8-sig") as stream:
        for line in stream:
            row = json.loads(line)
            frame = row["frame"]
            if type(frame) is not int or frame < 0:
                raise ValueError("invalid novelty frame ID")
            if frame in seen_frames:
                raise ValueError(f"duplicate novelty row {frame}")
            seen_frames.add(frame)
            if 8 <= frame < stop:
                reference_rows += 1
                if (row.get("used_full_dynamic") is not False or row.get("pre_solve_counts_valid") is not True
                    or row.get("pre_solve_dynamic_count") != row.get("group_count")
                    or row.get("pre_solve_repair_count") != 0):
                    reference_bad += 1
            if first <= frame < stop:
                if row.get("pre_solve_counts_valid") is True:
                    count, total = row.get("pre_solve_dynamic_count"), row.get("group_count")
                    if type(count) is not int or type(total) is not int or not 0 <= count <= total or total <= 0:
                        raise ValueError("invalid pre-solve counts")
                    admission.append(count/total)
                    cost = number(row.get("capacity_guard_ms"))
                    if cost is not None and cost >= 0:
                        guard_costs.append(cost)
                mask = row.get("full_dynamic_reason_mask")
                if type(mask) is int and mask >= 0:
                    for bit in range(14):
                        if mask & (1 << bit):
                            reasons[str(bit)] = reasons.get(str(bit),0)+1
                current[frame] = row
                if type(row.get("used_full_dynamic")) is not bool:
                    raise ValueError("missing route evidence")
                last_quality = row
            # Delayed samples may be delivered after the measurement interval.
            source = row.get("source_frame")
            if row.get("counters_valid") is not True or type(source) is not int:
                continue
            if source > frame:
                raise ValueError("counter source is in the future")
            if first <= source < stop:
                counters = row.get("counters")
                if not isinstance(counters, list) or len(counters) <= max(COUNTERS.values()):
                    raise ValueError("invalid counter layout")
                previous = sources.setdefault(source, counters)
                if previous != counters:
                    raise ValueError("conflicting repeated source counters")
    partial = {frame for frame, row in current.items() if row["used_full_dynamic"] is False}
    observed = partial.intersection(sources)
    for source in sorted(observed):
        for name, index in COUNTERS.items():
            value = sources[source][index]
            if type(value) is not int or value < 0:
                raise ValueError(f"invalid counter: {name}")
            values[name].append(value)
    quality = last_quality or {}
    controls = {k: quality.get(k) for k in ("fault_kind", "fault_submitted_frame")}
    fault_source = controls["fault_submitted_frame"]
    fault_counter = sources.get(fault_source) if fault_source in observed else None
    fault_detected = None
    if controls["fault_kind"] in (64, 128) and fault_counter is not None:
        indices = [38] if controls["fault_kind"] == 64 else [35, 36]
        fault_detected = any(fault_counter[i] > 0 for i in indices)
    recovery = fault_recovery(current, sources, fault_source, fault_detected)
    # Join asynchronous counters to their actual source frame, not readback
    # delivery frame. Conditional observations are not causal interventions.
    def timing_summary(items):
        return {"count":len(items),"mean_ms":statistics.mean(items) if items else None,
                "p95_ms":quantile(items,.95)}
    frame_ms = frame_ms or {}
    route_times = {name:timing_summary([frame_ms[f] for f in current if f in frame_ms and
                    current[f]["used_full_dynamic"] is full])
                   for name,full in (("partial",False),("full_dynamic",True))}
    buckets = [[] for _ in range(10)]
    for f in observed:
        count = current[f].get("group_count")
        if type(count) is int and count>0 and f in frame_ms:
            dynamic = sources[f][COUNTERS["dynamic"]]
            if 0<=dynamic<=count:
                buckets[min(9,10*dynamic//count)].append(frame_ms[f])
    return {"route_rows": len(current), "expected_route_rows": stop - first,
            "route_frame_timing":route_times,
            "dynamic_ratio_timing_bins":[{"lower":i/10,"upper":(i+1)/10,
                "upper_inclusive":i==9,**timing_summary(v)} for i,v in enumerate(buckets)],
            "counter_mean_observed":{k:statistics.mean(v) if v else None for k,v in values.items()},
            "capacity_guard_mean_ms":statistics.mean(guard_costs) if guard_costs else None,
            "partial_frames": len(partial), "full_dynamic_frames": len(current) - len(partial),
            "distinct_partial_counter_frames": len(observed),
            "counter_coverage_of_partial": len(observed) / len(partial) if partial else None,
            "counter_max": {k: max(v) if v else None for k, v in values.items()},
            "counter_sum": {k: sum(v) if v else None for k, v in values.items()},
            "actual_controls": {k: quality.get(k) for k in (
                "group_count", "block_count", "payload_capacity", "groups_per_block",
                "dynamic_ratio_threshold", "gpu_only_timing", "initialization_count",
                "compact_follower_points", "same_follower_reference", "forced_dynamic_floor_percent")},
            "observed_dynamic_ratio_mean": (sum(values["dynamic"]) / len(values["dynamic"]) / quality["group_count"]
                                            if values["dynamic"] and quality.get("group_count", 0) > 0 else None),
            "admission_samples": len(admission),
            "admission_dynamic_ratio_mean": statistics.mean(admission) if admission else None,
            "capacity_guard_p95_ms": quantile(guard_costs,.95),
            "fallback_reason_counts": reasons,
            "reference_all_update_verified": reference_rows == max(stop-8,0) and reference_bad == 0,
            "reference_ineligible_frames": reference_bad,
            "fault": {**controls, "detector_observed": fault_detected, "recovery": recovery},
            "quality_cumulative": quality.get("ground_truth"),
            "reference_issued_frames": quality.get("reference_issued_frames"),
            "reference_resolved_frames": quality.get("reference_resolved_frames"),
            "follower_reference_samples_cumulative": quality.get("follower_reference_samples"),
            "invalid_follower_reference_samples_cumulative": quality.get("invalid_follower_reference_samples"),
            "follower_max_error_mm_cumulative": quality.get("follower_error_mm"),
            "quality_scope": ("same-equation full follower one-step reference; guide not independently evaluated"
                              if quality.get("same_follower_reference") else "one-step legacy reference") + "; cumulative including warm-up; not a trajectory oracle",
            "counter_scope": "sum/max of observed distinct partial source frames only; not extrapolated to missing frames"}


def pair_stats(deltas):
    if not deltas:
        return {"n": 0, "mean": None, "median": None, "bootstrap_ci95": None}
    rng = random.Random(20261204)
    draws = [statistics.mean(rng.choices(deltas, k=len(deltas))) for _ in range(2000)] if len(deltas) >= 3 else []
    return {"n": len(deltas), "mean": statistics.mean(deltas), "median": statistics.median(deltas),
            "bootstrap_ci95": [quantile(draws, .025), quantile(draws, .975)] if draws else None,
            "unit": "paired run; not individual frames"}


def seed_pair_stats(pairs, field="delta_p95_ms_P_minus_control"):
    """Bootstrap seed means; repetitions of a seed are not independent seeds."""
    clusters = {}
    seen = set()
    for p in pairs:
        identity = (p["seed"], p["repetition"])
        if identity in seen:
            raise ValueError("duplicate paired seed/repetition")
        seen.add(identity)
        v = p.get(field)
        if type(v) in (int, float) and math.isfinite(v):
            clusters.setdefault(p["seed"], []).append(v)
    stats = pair_stats([statistics.mean(v) for _, v in sorted(clusters.items())])
    return {**stats, "n_seeds": len(clusters), "n_runs": sum(map(len, clusters.values())),
            "unit": "independent seed; paired repetitions averaged within seed"}


def read_applied_inputs(path, first, stop):
    if not path.is_file():
        return None
    rows = {}
    with path.open(encoding="utf-8-sig", newline="") as stream:
        for row in csv.DictReader(stream):
            frame = int(row["frame"])
            if frame in rows:
                raise ValueError("duplicate actual input frame")
            rows[frame] = tuple(int(row[key]) for key in (
                "scalp_count", "scalp_hash", "force_hash", "collider_hash"))
    if not all(frame in rows for frame in range(first, stop)):
        raise ValueError("actual input audit does not cover measured frame range")
    return {frame - first: rows[frame] for frame in range(first, stop)}


def difference(left, right, key):
    a, b = left.get(key), right.get(key)
    return a - b if a is not None and b is not None else None


def read_buffer_inventory(path):
    if not path.is_file():
        return None
    buffers = {}
    with path.open(encoding="utf-8-sig", newline="") as stream:
        for row in csv.DictReader(stream):
            name = row["buffer"]
            size = int(row["byte_width"])
            if not name or name in buffers or size <= 0:
                raise ValueError("invalid allocation inventory")
            buffers[name] = size
    if not buffers:
        raise ValueError("empty allocation inventory")
    return {"requested_bytes": sum(buffers.values()), "buffers": buffers,
            "payload_bytes": sum(v for k, v in buffers.items() if k.startswith("payload_") and not k.startswith("payload_owner_")),
            "owner_bytes": sum(v for k, v in buffers.items() if k.startswith("payload_owner_")),
            "scope": "SG-APT buffers at shutdown; descriptor ByteWidth, not residency; external performance staging excluded"}


def read_fault_case(directory, case_id):
    path = directory / (case_id + "_novelty01.jsonl")
    if not path.is_file():
        return None
    case = load(directory / (case_id + "_case.json"))
    first = int(case["warmup_frames"])
    stop = first + int(case["measurement_frames"])
    return read_novelty(path, first, stop).get("fault")


def canonical_hash(payload):
    return hashlib.sha256(json.dumps(payload,ensure_ascii=False,sort_keys=True,
                          separators=(",",":"),allow_nan=False).encode("utf-8")).hexdigest()

def file_hash(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for data in iter(lambda: stream.read(1024*1024), b""):
            h.update(data)
    return h.hexdigest()

def verify_manifest(case_dir,case_id,result):
    manifest = load(case_dir/(case_id+"_artifact_manifest.json"))
    if manifest.pop("manifestSha256",None) != canonical_hash(manifest):
        raise ValueError("artifact manifest digest mismatch")
    if not manifest.get("executionFingerprint") or manifest["executionFingerprint"] != (result.get("result") or {}).get("executionFingerprint"):
        raise ValueError("execution fingerprint mismatch")
    seen = set()
    for entry in manifest.get("artifacts",[]):
        name = entry["path"]
        if Path(name).name != name or name in seen or not name:
            raise ValueError("invalid manifest member")
        seen.add(name)
        path = case_dir/name
        if not path.is_file() or path.stat().st_size != entry["sizeBytes"] or file_hash(path) != entry["sha256"]:
            raise ValueError("artifact integrity failure: "+name)
    if not {case_id+"_case.json",case_id+"_frames.csv",case_id+"_validation.json"} <= seen:
        raise ValueError("required evidence absent from manifest")
    identity = manifest.get("sourceIdentity")
    if identity is not None:
        for key in ("commit","viewer_sha256","asset_sha256","shader_sha256"):
            value = identity.get(key)
            if not isinstance(value,str) or len(value)!=(40 if key=="commit" else 64) or any(c not in "0123456789abcdef" for c in value.lower()):
                raise ValueError("invalid source identity: "+key)
        for name in (case_id+"_novelty01.jsonl",case_id+"_n01_buffers.csv",case_id+"_render_cache_stats.json","guide_trajectory.bin","follower_trajectory.bin","certificate_classification.bin","applied_input_audit.csv","final_runtime_controls.json","render_lod.csv"):
            if (case_dir/name).is_file() and name not in seen:
                raise ValueError("unbound primary evidence: "+name)
    return identity

def cost_attribution(proposal, control):
    """Observed stage costs, never an additive decomposition of frame p95."""
    p,b = proposal["performance"],control["performance"]
    stages = {}
    for key in GPU_PASSES:
        a,z = p["gpu_passes"].get(key,{}),b["gpu_passes"].get(key,{})
        comparable = (a.get("coverage",0)>=COST_COVERAGE and z.get("coverage",0)>=COST_COVERAGE
                      and a.get("mean") is not None and z.get("mean") is not None)
        stages[key] = {"proposal":a,"control":z,"mean_delta_ms":a["mean"]-z["mean"] if comparable else None,
                       "status":"COMPARABLE" if comparable else "INSUFFICIENT_COVERAGE"}
    n = proposal.get("novelty") or {}
    workload = proposal.get("workload") or {}
    followers, particles = workload.get("follower_strand_count"),workload.get("particles_per_guide")
    written = (n.get("counter_mean_observed") or {}).get("follower_written")
    denominator = followers*(particles-1) if type(followers) is int and type(particles) is int and followers>0 and particles>1 else None
    return {"mean_frame_delta_ms":p["mean"]-b["mean"],
            "frame_p95_delta_ms":p["p95"]-b["p95"],
            "stages":stages,"proposal_route_timing":n.get("route_frame_timing"),
            "proposal_dynamic_ratio_timing_bins":n.get("dynamic_ratio_timing_bins"),
            "proposal_counter_coverage":n.get("counter_coverage_of_partial"),
            "proposal_workload_counters":n.get("counter_mean_observed"),
            "proposal_follower_write_ratio_observed":written/denominator if denominator and written is not None else None,
            "proposal_capacity_guard_mean_cpu_ms":n.get("capacity_guard_mean_ms"),
            "scope":"positive observed GPU timestamps only; missing is not zero; stage deltas are descriptive, not additive; CPU guard wall time overlaps GPU work; ratio bins are conditional, not causal; counter bytes are algorithmic estimates, not hardware bandwidth"}


def diagnostic_arm_comparisons(pairs):
    """Difference of paired P-B0 gaps, matched by seed, source and inputs."""
    order = ("cause_optimized","cause_strict","cause_dense","cause_rebase")
    grouped = {}
    for p in pairs:
        if p.get("arm") not in order or p.get("profile")!="performance" or p.get("control")!="B0":
            continue
        if not p.get("physical_input_sha256") or not p.get("timeline_sha256") or not p.get("source_identity"):
            continue
        key=(p["scenario"],p["seed"],p["repetition"],canonical_hash(p["source_identity"]),
             p["physical_input_sha256"],p["timeline_sha256"])
        grouped.setdefault(key,{})[p["arm"]]=p
    out=[]
    for before,after in zip(order,order[1:]):
        for key,arms in grouped.items():
            if before not in arms or after not in arms: continue
            a,b=arms[before],arms[after]
            out.append({"scenario":key[0],"seed":key[1],"repetition":key[2],
                        "before":before,"after":after,
                        "change_in_paired_p95_gap_ms":b["delta_p95_ms_P_minus_control"]-a["delta_p95_ms_P_minus_control"],
                        "scope":"matched configured intervention; verify quality separately; not a universal effect"})
    return out


def separate_mixed_identity_pairs(pairs):
    """Reject an entire statistical comparison group if sources differ.

    Pairwise matching alone does not prevent mixing old and new binaries
    across seeds. Keep the original raw runs; only reject pooled inference.
    """
    groups = {}
    for pair in pairs:
        key = (pair["arm"], pair["profile"], pair["scenario"], pair["control"])
        groups.setdefault(key, []).append(pair)
    accepted, rejected = [], []
    for key, group in groups.items():
        identities = {canonical_hash(p["source_identity"]) for p in group
                      if p.get("source_identity")}
        if len(identities) != 1 or any(not p.get("source_identity") for p in group):
            rejected.append("/".join(str(x) for x in key) + ": mixed or absent source identity across seeds")
        else:
            accepted.extend(group)
    return accepted, rejected


def analyze(root):
    rows, errors, pairs, trajectories = [], [], [], []
    for summary_path in sorted(root.rglob("novelty01_matrix_summary.json")):
        summary = load(summary_path)
        if summary.get("dryRun"):
            continue
        if summary.get("profile") == "determinism":
            from hairgpu_novelty01_matrix import validate_determinism
            issues = validate_determinism(summary.get("results", []))
            if issues or summary.get("passed") is not True:
                errors.append(str(summary_path.relative_to(root)) + ": determinism qualification failed or incomplete: " + json.dumps(issues))
        group = {}
        for result in summary.get("results", []):
            case_id = str(result.get("caseId", ""))
            record = {"arm": str(summary_path.parent.relative_to(root)),
                      "profile": summary.get("profile"), "case": case_id,
                      "variant": result.get("variant"), "scenario": result.get("scenario"),
                      "seed": result.get("seed"), "repetition": result.get("repetition")}
            rows.append(record)
            if Path(case_id).name != case_id or not case_id:
                record["status"] = "INVALID"
                continue
            case_dir = summary_path.parent / case_id
            if result.get("ok") is not True:
                record["status"] = "INVALID"
                record["reason"] = result.get("error", "runner failed")
                # Intentional fault tests may fail the unchanged formal integrity gate.
                # Preserve and inspect their raw detector evidence, without treating failure as success.
                try:
                    record["fault_evidence"] = read_fault_case(case_dir, case_id)
                except (OSError, ValueError, KeyError, TypeError) as exc:
                    record["fault_evidence_error"] = str(exc)
                continue
            try:
                record["source_identity"] = verify_manifest(case_dir,case_id,result)
                case = load(case_dir / (case_id + "_case.json"))
                record["runtime_controls"] = case.get("n01_runtime_controls")
                record["quality_gate_passed"] = (result.get("result") or {}).get("qualityGatePassed")
                record["trajectory_path"] = str(case_dir/"guide_trajectory.bin") if (case_dir/"guide_trajectory.bin").is_file() else None
                record["certificate_path"] = str(case_dir/"certificate_classification.bin") if (case_dir/"certificate_classification.bin").is_file() else None
                record["follower_trajectory_path"] = str(case_dir/"follower_trajectory.bin") if (case_dir/"follower_trajectory.bin").is_file() else None
                record["workload"] = {k:case.get(k) for k in ("guide_strand_count","follower_strand_count","display_strand_count","particles_per_guide","exploratory_generation")}
                frame_ms = {}
                frames = read_frames(case_dir / (case_id + "_frames.csv"), int(case["measurement_frames"]), frame_ms)
                record["performance"] = frames
                actual_inputs = read_applied_inputs(case_dir / "applied_input_audit.csv", frames["first"], frames["stop"])
                record["applied_input_audit_frames"] = len(actual_inputs) if actual_inputs is not None else None
                novelty = case_dir / (case_id + "_novelty01.jsonl")
                if novelty.is_file():
                    record["novelty"] = read_novelty(novelty, frames["first"], frames["stop"], frame_ms)
                record["allocation_inventory"] = read_buffer_inventory(case_dir / (case_id + "_n01_buffers.csv"))
                render = case_dir / (case_id + "_render_cache_stats.json")
                record["render_cache"] = load(render) if render.is_file() else None
                payload = result.get("result") or {}
                process = payload.get("processMemory") or {}
                record["memory"] = {k: number(process.get(k)) for k in (
                    "peakProcessPrivateMiB", "peakDxgiLocalUsageMiB")}
                if record["profile"] == "soak":
                    record["soak_qualification"] = soak_qualification(record, process)
                record["board_power"] = power_summary(case_dir / (case_id + "_process_memory.jsonl"))
                controls=case.get("n01_runtime_controls") or {}
                lod_stride=int(controls.get("HAIRGPU_N01_RENDER_LOD_STRIDE",0))
                if lod_stride:
                    record["render_lod"]=lod_summary(case_dir/"render_lod.csv",frames["first"],frames["stop"],lod_stride,controls.get("HAIRGPU_N01_RENDER_LOD_CYCLE")=="1")
                record["status"] = "OBSERVED"
                key = (record["scenario"], record["seed"], record["repetition"])
                bucket = group.setdefault(key, {})
                if record["variant"] in bucket:
                    raise ValueError("duplicate comparison variant")
                bucket[record["variant"]] = (record, result.get("physicalScenarioInputSha256"),
                                              result.get("scenarioInputSha256"), actual_inputs)
            except (OSError, ValueError, KeyError, TypeError) as exc:
                record["status"] = "INVALID"
                record["reason"] = str(exc)
                errors.append(f"{case_id}: {exc}")
        for key, bucket in group.items():
            if "P" not in bucket:
                continue
            p, ph, th, pa = bucket["P"]
            for variant, (other, oh, ot, oa) in bucket.items():
                if variant == "P" or other["status"] != "OBSERVED" or p["status"] != "OBSERVED":
                    continue
                if not ph or not th or ph != oh or th != ot:
                    errors.append(f"{p['case']} vs {other['case']}: input contract mismatch")
                    continue
                if p.get("source_identity") is None or p["source_identity"] != other.get("source_identity"):
                    errors.append(f"{p['case']} vs {other['case']}: source identity absent or mismatch")
                    continue
                applied_mismatches = (sum(pa.get(i) != oa.get(i) for i in set(pa) | set(oa))
                                      if pa is not None and oa is not None else None)
                if applied_mismatches is not None and applied_mismatches != 0:
                    errors.append(f"{p['case']} vs {other['case']}: applied input audit mismatch")
                    continue
                if variant == "A12" and p.get("trajectory_path") and other.get("trajectory_path"):
                    try:
                        if applied_mismatches != 0 or not (other.get("novelty") or {}).get("reference_all_update_verified"):
                            raise ValueError("reference route or actual input parity not qualified")
                        traj = compare_trajectory(p["trajectory_path"],other["trajectory_path"],p["performance"]["first"],p["performance"]["stop"])
                        trajectory={"proposal":p["case"],"reference":other["case"],"arm":p["arm"],"seed":key[1],"scenario":key[0],"status":"INCONCLUSIVE" if traj["invalid_points"] else "OBSERVED",**traj}
                        if p.get("certificate_path"):
                            try:
                                trajectory["certificate_audit"] = audit_static_classification(
                                    p["trajectory_path"], other["trajectory_path"], p["certificate_path"],
                                    p["performance"]["first"], p["performance"]["stop"])
                            except (ValueError, OSError, KeyError, TypeError) as exc:
                                trajectory["certificate_audit"] = {"status":"INCONCLUSIVE","reason":str(exc)}
                        else:
                            trajectory["certificate_audit"] = {"status":"INCONCLUSIVE","reason":"classification evidence absent"}
                        if p.get("follower_trajectory_path") and other.get("follower_trajectory_path"):
                            try:
                                n=other["novelty"]
                                followers=int(other["workload"]["follower_strand_count"])
                                particles=int(other["workload"]["particles_per_guide"])
                                observed=n["distinct_partial_counter_frames"]
                                writes=(n.get("counter_sum") or {}).get("follower_written")
                                if observed<5 or (n.get("counter_coverage_of_partial") or 0)<.25 or writes!=observed*followers*(particles-1):
                                    raise ValueError("full follower writes not verified on observed reference frames")
                                ftraj=compare_trajectory(p["follower_trajectory_path"],other["follower_trajectory_path"],p["performance"]["first"],p["performance"]["stop"])
                                for sample in ftraj["samples"]:
                                    if sample["guides"]!=min(128,followers) or sample["particles_per_guide"]!=particles:
                                        raise ValueError("follower sampling layout mismatch")
                                    sample_index=sample.pop("worst_guide")
                                    sample["worst_follower_index"]=sample_index*followers//sample["guides"] if sample_index is not None else None
                                    sample["sampled_strands"]=sample.pop("guides")
                                trajectory["follower_trajectory"]={"status":"INCONCLUSIVE" if ftraj["invalid_points"] else "OBSERVED",**ftraj,"population":followers,
                                    "scope":"128 stratified follower strands (or all when fewer); positions and velocities; independent reference, observed write coverage only"}
                            except (ValueError,OSError,KeyError,TypeError) as exc:
                                trajectory["follower_trajectory"]={"status":"INCONCLUSIVE","reason":str(exc)}
                        trajectories.append(trajectory)
                    except (ValueError,OSError,KeyError) as exc:
                        trajectories.append({"proposal":p["case"],"reference":other["case"],"status":"INCONCLUSIVE","reason":str(exc)})
                pairs.append({"arm": p["arm"], "profile": p["profile"], "scenario": key[0],
                              "seed": key[1], "repetition": key[2], "control": variant,
                              "delta_p95_ms_P_minus_control": p["performance"]["p95"] - other["performance"]["p95"],
                              "delta_median_ms_P_minus_control": p["performance"]["median"] - other["performance"]["median"],
                              "delta_peak_private_mib_P_minus_control": difference(p["memory"], other["memory"], "peakProcessPrivateMiB"),
                              "delta_peak_dxgi_mib_P_minus_control": difference(p["memory"], other["memory"], "peakDxgiLocalUsageMiB"),
                              "actual_input_mismatch_frames": applied_mismatches,
                              "source_identity": p["source_identity"],
                              "physical_input_sha256":ph,"timeline_sha256":th,
                              "cost_attribution":cost_attribution(p,other),
                              "gpu_pass_p95_delta_ms": {key: difference(
                                  {"value": p["performance"]["gpu_passes"][key]["p95"]},
                                  {"value": other["performance"]["gpu_passes"][key]["p95"]}, "value")
                                  for key in GPU_PASSES},
                              "input_scope": "timeline hash plus optional selected CPU solver-entry signatures; not a full GPU input capture"})
    pairs, identity_errors = separate_mixed_identity_pairs(pairs)
    errors.extend(identity_errors)
    groups = {}
    for pair in pairs:
        key = (pair["arm"], pair["profile"], pair["scenario"], pair["control"])
        groups.setdefault(key, []).append(pair)
    statistics_rows = [{"arm": k[0], "profile": k[1], "scenario": k[2], "control": k[3],
                        **seed_pair_stats(v)} for k, v in sorted(groups.items())]
    return {"schema": "sgapt-final-evidence-v2", "runs": rows, "paired_runs": pairs,
            "paired_p95_statistics": statistics_rows, "errors": errors,
            "guide_trajectory_comparisons": trajectories,
            "measured_crossover_brackets": crossover(rows,pairs),
            "diagnostic_arm_comparisons":diagnostic_arm_comparisons(pairs),
            "hypotheses": evaluate_hypotheses(rows, pairs),
            "note": "Raw observations do not automatically prove a hypothesis."}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--session", required=True, type=Path)
    ap.add_argument("--output", required=True, type=Path)
    args = ap.parse_args()
    if args.output.exists():
        ap.error("output exists; preserve previous report")
    report = analyze(args.session.resolve())
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2, allow_nan=False) + "\n", encoding="utf-8")
    return 0 if report["runs"] and not report["errors"] and all(r["status"] == "OBSERVED" for r in report["runs"]) else 2


if __name__ == "__main__":
    raise SystemExit(main())
