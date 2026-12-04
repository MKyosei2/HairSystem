"""Re-audit real matrix outputs; never treat an unused path as a passing hypothesis."""
from __future__ import annotations

import argparse
import csv
import json
import math
import random
import statistics
from pathlib import Path

BUDGET = 1000.0 / 60.0
COUNTERS = {"dynamic": 0, "static_reuse": 1, "dirty_blocks": 8,
            "dirty_groups": 9, "payload_active": 13, "overflow": 14,
            "false_static": 15, "dirty_followers": 18, "block_skipped": 39,
            "follower_written": 43, "render_written": 44,
            "owner_mismatch": 35, "owner_duplicate": 37, "invalid_payload": 38,
            "version_mismatch": 36, "descriptor_violation": 62, "nan": 59, "inf": 60,
            "repair_failure": 22, "dirty_render_points": 19, "full_dynamic_requested": 23}
GPU_PASSES = ("gpuHairMilliseconds", "blockClassificationGpuMilliseconds",
              "groupClassificationGpuMilliseconds", "compactionGpuMilliseconds",
              "dynamicSolveGpuMilliseconds", "followerReconstructionGpuMilliseconds",
              "renderPreparationGpuMilliseconds")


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


def read_frames(path, expected):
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
    return {"first": ids[0], "stop": ids[-1] + 1, "count": len(ids),
            "median": statistics.median(times), "p95": quantile(times, .95),
            "p99": quantile(times, .99), "maximum": max(times),
            "fps": 1000 / statistics.mean(times),
            "budget_ratio": sum(x <= BUDGET for x in times) / len(times),
            "gpu_passes": {key: {"p95": quantile(v, .95), "count": len(v),
                                  "coverage": len(v) / len(times)} for key, v in pass_times.items()}}


def read_novelty(path, first, stop):
    current, sources, values = {}, {}, {name: [] for name in COUNTERS}
    seen_frames = set()
    last_quality = None
    with path.open(encoding="utf-8-sig") as stream:
        for line in stream:
            row = json.loads(line)
            frame = row["frame"]
            if type(frame) is not int or frame < 0:
                raise ValueError("invalid novelty frame ID")
            if frame in seen_frames:
                raise ValueError(f"duplicate novelty row {frame}")
            seen_frames.add(frame)
            if first <= frame < stop:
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
    return {"route_rows": len(current), "expected_route_rows": stop - first,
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
            "fault": {**controls, "detector_observed": fault_detected},
            "quality_cumulative": quality.get("ground_truth"),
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


def analyze(root):
    rows, errors, pairs = [], [], []
    for summary_path in sorted(root.rglob("novelty01_matrix_summary.json")):
        summary = load(summary_path)
        if summary.get("dryRun"):
            continue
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
                case = load(case_dir / (case_id + "_case.json"))
                frames = read_frames(case_dir / (case_id + "_frames.csv"), int(case["measurement_frames"]))
                record["performance"] = frames
                actual_inputs = read_applied_inputs(case_dir / "applied_input_audit.csv", frames["first"], frames["stop"])
                record["applied_input_audit_frames"] = len(actual_inputs) if actual_inputs is not None else None
                novelty = case_dir / (case_id + "_novelty01.jsonl")
                if novelty.is_file():
                    record["novelty"] = read_novelty(novelty, frames["first"], frames["stop"])
                record["allocation_inventory"] = read_buffer_inventory(case_dir / (case_id + "_n01_buffers.csv"))
                render = case_dir / (case_id + "_render_cache_stats.json")
                record["render_cache"] = load(render) if render.is_file() else None
                payload = result.get("result") or {}
                process = payload.get("processMemory") or {}
                record["memory"] = {k: number(process.get(k)) for k in (
                    "peakProcessPrivateMiB", "peakDxgiLocalUsageMiB")}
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
                applied_mismatches = (sum(pa.get(i) != oa.get(i) for i in set(pa) | set(oa))
                                      if pa is not None and oa is not None else None)
                pairs.append({"arm": p["arm"], "profile": p["profile"], "scenario": key[0],
                              "seed": key[1], "repetition": key[2], "control": variant,
                              "delta_p95_ms_P_minus_control": p["performance"]["p95"] - other["performance"]["p95"],
                              "delta_median_ms_P_minus_control": p["performance"]["median"] - other["performance"]["median"],
                              "delta_peak_private_mib_P_minus_control": difference(p["memory"], other["memory"], "peakProcessPrivateMiB"),
                              "delta_peak_dxgi_mib_P_minus_control": difference(p["memory"], other["memory"], "peakDxgiLocalUsageMiB"),
                              "actual_input_mismatch_frames": applied_mismatches,
                              "gpu_pass_p95_delta_ms": {key: difference(
                                  {"value": p["performance"]["gpu_passes"][key]["p95"]},
                                  {"value": other["performance"]["gpu_passes"][key]["p95"]}, "value")
                                  for key in GPU_PASSES},
                              "input_scope": "timeline hash plus optional selected CPU solver-entry signatures; not a full GPU input capture"})
    groups = {}
    for pair in pairs:
        key = (pair["arm"], pair["profile"], pair["scenario"], pair["control"])
        groups.setdefault(key, []).append(pair["delta_p95_ms_P_minus_control"])
    statistics_rows = [{"arm": k[0], "profile": k[1], "scenario": k[2], "control": k[3],
                        **pair_stats(v)} for k, v in sorted(groups.items())]
    from hairgpu_hypothesis_gate import evaluate
    return {"schema": "sgapt-final-evidence-v2", "runs": rows, "paired_runs": pairs,
            "paired_p95_statistics": statistics_rows, "errors": errors,
            "hypotheses": evaluate(rows, pairs),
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
