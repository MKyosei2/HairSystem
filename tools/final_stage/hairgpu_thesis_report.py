from __future__ import annotations

import argparse
import csv
import json
import math
import statistics
import random
from collections import defaultdict
from pathlib import Path
from typing import Any, Iterable, Mapping

FRAME_BUDGET_MS = 1000.0 / 60.0
METRIC_ALIASES = {
    "frameMilliseconds": ("frameMilliseconds", "frame_ms", "frameTimeMs"),
    "gpuHairMilliseconds": (
        "gpuHairMilliseconds",
        "totalHairGpuMilliseconds",
        "gpu_hair_ms",
    ),
    "vramMegabytes": ("vramMegabytes", "vramMiB", "dxgiLocalUsageMiB"),
    "falseStaticRate": ("falseStaticRate",),
    "maxPenetrationMm": ("maxPenetrationMm",),
    "nanStateCount": ("nanStateCount",),
    "infiniteStateCount": ("infiniteStateCount",),
    "fatalFailure": ("fatalFailure",),
}


def read_json(path: Path) -> dict[str, Any]:
    value = json.loads(path.read_text(encoding="utf-8-sig"))
    if not isinstance(value, dict):
        raise ValueError(f"Expected JSON object: {path}")
    return value


def write_json(path: Path, value: Any) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(
        json.dumps(value, ensure_ascii=False, indent=2, allow_nan=False) + "\n",
        encoding="utf-8",
    )


def to_float(value: Any) -> float | None:
    try:
        number = float(value)
    except (TypeError, ValueError, OverflowError):
        return None
    return number if math.isfinite(number) else None


def percentile(values: list[float], fraction: float) -> float | None:
    if not values:
        return None
    ordered = sorted(values)
    if len(ordered) == 1:
        return ordered[0]
    position = (len(ordered) - 1) * fraction
    lower = int(math.floor(position))
    upper = int(math.ceil(position))
    if lower == upper:
        return ordered[lower]
    weight = position - lower
    return ordered[lower] * (1.0 - weight) + ordered[upper] * weight


def summarize(values: Iterable[float], *, budget: float | None = None) -> dict[str, Any]:
    clean = [float(value) for value in values if math.isfinite(float(value))]
    if not clean:
        return {"available": False, "count": 0}
    result: dict[str, Any] = {
        "available": True,
        "count": len(clean),
        "mean": statistics.fmean(clean),
        "median": statistics.median(clean),
        "p95": percentile(clean, 0.95),
        "p99": percentile(clean, 0.99),
        "minimum": min(clean),
        "maximum": max(clean),
    }
    if budget is not None:
        result["overBudgetRate"] = sum(value > budget for value in clean) / len(clean)
    return result


def choose_value(row: Mapping[str, Any], aliases: tuple[str, ...]) -> float | None:
    for name in aliases:
        if name in row:
            value = to_float(row.get(name))
            if value is not None:
                return value
    return None


def read_case_metrics(case_directory: Path) -> dict[str, list[float]]:
    values: dict[str, list[float]] = {name: [] for name in METRIC_ALIASES}
    for path in sorted(case_directory.rglob("*_frames.csv")):
        try:
            with path.open("r", encoding="utf-8-sig", newline="") as handle:
                reader = csv.DictReader(handle)
                if not reader.fieldnames:
                    continue
                for row in reader:
                    for metric, aliases in METRIC_ALIASES.items():
                        value = choose_value(row, aliases)
                        if value is not None:
                            values[metric].append(value)
        except (OSError, csv.Error, UnicodeError):
            continue
    return values


FALLBACK_REASONS = (
    "baseline_variant", "warmup", "hold", "input_version_change",
    "dynamic_ratio", "payload_overflow", "full_dynamic_requested",
    "repair_failure", "false_static", "cost_model", "strict_admission",
)


def mechanism_evidence(case_directory: Path) -> dict[str, Any]:
    summaries = sorted(case_directory.rglob("*_novelty01_summary.json"))
    files = sorted(case_directory.rglob("*_novelty01.csv"))
    if len(summaries) != 1 or len(files) != 1:
        return {"available": False, "reason": "missing_or_ambiguous_evidence"}
    summary = read_json(summaries[0])
    with files[0].open(encoding="utf-8-sig", newline="") as handle:
        rows = list(csv.DictReader(handle))
    if not rows or "fallback_reason_mask" not in rows[0]:
        return {"available": False, "reason": "legacy_schema"}
    # Unique source frames, not repeated delayed readbacks.
    snapshots = {}
    reasons = dict.fromkeys(FALLBACK_REASONS, 0)
    route_count = 0
    for row in rows:
        if row.get("used_full_dynamic") == "1":
            route_count += 1
            mask = int(row["fallback_reason_mask"])
            for i, name in enumerate(FALLBACK_REASONS):
                reasons[name] += bool(mask & (1 << i))
        if row.get("counter_source_valid") == "1":
            snapshots.setdefault(int(row["source_frame"]), row)
    return {
        "available": True,
        "sourceCommit": summary.get("source_commit"),
        "recordedFrameCount": len(rows),
        "fullDynamicFrameCount": route_count,
        "fullDynamicRate": route_count / len(rows),
        "fallbackReasonFrameCounts": reasons,
        "uniqueCounterSourceFrames": len(snapshots),
        "referenceMode": summary.get("reference_mode"),
        "referenceComplete": summary.get("reference_complete") is True,
        "referenceScheduled": summary.get("reference_scheduled"),
        "referenceResolved": summary.get("reference_resolved"),
        "referenceInvalidGroups": summary.get("reference_invalid_groups"),
        "referenceQueueMisses": summary.get("reference_queue_misses"),
        "referencePositionRmseMm": summary.get("position_rmse_mm") if summary.get("reference_complete") is True else None,
        "referencePositionMaxMm": summary.get("position_max_mm") if summary.get("reference_complete") is True else None,
    }


def paired_seed_bootstrap(rows: list[dict[str, Any]], field: str) -> dict[str, Any]:
    # Repetitions sharing a seed are averaged before resampling. Frames
    # are never treated as independent experimental units.
    by_seed: dict[int, list[float]] = defaultdict(list)
    for row in rows:
        value = to_float(row.get(field))
        if value is not None and row.get("eligible"):
            by_seed[int(row["seed"])].append(value)
    values = [statistics.fmean(v) for _, v in sorted(by_seed.items())]
    result = {"independentSeedCount": len(values), "meanDelta": statistics.fmean(values) if values else None,
              "bootstrap95": None, "method": "paired seed-cluster percentile bootstrap"}
    if len(values) >= 5:
        rng = random.Random(2026)
        draws = [statistics.fmean(rng.choices(values, k=len(values))) for _ in range(4000)]
        result["bootstrap95"] = [percentile(draws, 0.025), percentile(draws, 0.975)]
    return result


def collect_matrix_summaries(session: Path) -> list[tuple[Path, dict[str, Any]]]:
    summaries: list[tuple[Path, dict[str, Any]]] = []
    for path in sorted(session.rglob("novelty01_matrix_summary.json")):
        summaries.append((path, read_json(path)))
    return summaries


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--session", type=Path, required=True)
    args = parser.parse_args()

    session = args.session.resolve()
    session_manifest = read_json(session / "formal_session.json")
    summaries = collect_matrix_summaries(session)
    if not summaries:
        raise SystemExit("No matrix summaries were found in the formal session.")

    case_rows: list[dict[str, Any]] = []
    warnings: list[str] = []
    profile_status: dict[str, Any] = {}

    for summary_path, summary in summaries:
        profile = str(summary.get("profile", summary_path.parent.name))
        profile_status[profile] = {
            "path": str(summary_path),
            "passed": bool(summary.get("passed")),
            "runCount": int(summary.get("runCount", len(summary.get("results", [])))),
            "scenarioInputParityIssues": summary.get("scenarioInputParityIssues", []),
            "seedVariationIssues": summary.get("seedVariationIssues", []),
            "determinismIssues": summary.get("determinismIssues", []),
        }
        for result in summary.get("results", []):
            if not isinstance(result, dict):
                continue
            case_id = str(result.get("caseId", ""))
            case_directory = summary_path.parent / case_id
            metrics = read_case_metrics(case_directory)
            row: dict[str, Any] = {
                "profile": profile,
                "caseId": case_id,
                "variant": str(result.get("variant", "")),
                "scenario": str(result.get("scenario", "")),
                "seed": int(result.get("seed", 0)),
                "repetition": int(result.get("repetition", 0)),
                "runOrder": int(result.get("runOrder", -1)),
                "ok": bool(result.get("ok")),
                "scenarioInputSha256": str(result.get("scenarioInputSha256", "")),
                "physicalScenarioInputSha256": str(
                    result.get("physicalScenarioInputSha256", "")
                ),
            }
            row["mechanismEvidence"] = mechanism_evidence(case_directory)
            for metric, metric_values in metrics.items():
                row[metric] = summarize(
                    metric_values,
                    budget=FRAME_BUDGET_MS if metric in {"frameMilliseconds", "gpuHairMilliseconds"} else None,
                )
            if not row["frameMilliseconds"]["available"]:
                warnings.append(f"{case_id}: frameMilliseconds unavailable")
            if profile in {"performance", "gtx1660"} and not row["gpuHairMilliseconds"]["available"]:
                warnings.append(f"{case_id}: gpuHairMilliseconds unavailable")
            case_rows.append(row)

    grouped_values: dict[tuple[str, str, str, str], list[float]] = defaultdict(list)
    for row in case_rows:
        for metric in ("frameMilliseconds", "gpuHairMilliseconds", "vramMegabytes", "falseStaticRate", "maxPenetrationMm"):
            metric_summary = row[metric]
            if metric_summary.get("available"):
                grouped_values[(row["profile"], row["variant"], row["scenario"], metric)].append(
                    float(metric_summary["median"])
                )

    aggregate_rows: list[dict[str, Any]] = []
    for (profile, variant, scenario, metric), values in sorted(grouped_values.items()):
        aggregate_rows.append(
            {
                "profile": profile,
                "variant": variant,
                "scenario": scenario,
                "metric": metric,
                **summarize(values, budget=FRAME_BUDGET_MS if metric in {"frameMilliseconds", "gpuHairMilliseconds"} else None),
            }
        )

    by_pair: dict[tuple[str, str, int, int], dict[str, dict[str, Any]]] = defaultdict(dict)
    for row in case_rows:
        key = (row["profile"], row["scenario"], row["seed"], row["repetition"])
        if row["variant"] in by_pair[key]:
            raise ValueError(f"Duplicate variant in paired experiment: {key}, {row['variant']}")
        by_pair[key][row["variant"]] = row

    paired_rows: list[dict[str, Any]] = []
    for key, variants in sorted(by_pair.items()):
        if "B0" not in variants or "P" not in variants:
            continue
        b0 = variants["B0"]
        proposal = variants["P"]
        input_match = (
            bool(b0["scenarioInputSha256"])
            and b0["scenarioInputSha256"] == proposal["scenarioInputSha256"]
        )
        physical_input_match = (
            bool(b0["physicalScenarioInputSha256"])
            and b0["physicalScenarioInputSha256"]
            == proposal["physicalScenarioInputSha256"]
        )
        pair: dict[str, Any] = {
            "profile": key[0],
            "scenario": key[1],
            "seed": key[2],
            "repetition": key[3],
            "scenarioInputHashMatch": input_match,
            "physicalScenarioInputHashMatch": physical_input_match,
            "scenarioInputSha256": b0["scenarioInputSha256"],
            "physicalScenarioInputSha256": b0["physicalScenarioInputSha256"],
            "eligible": input_match and physical_input_match and b0["ok"] and proposal["ok"],
        }
        for metric in ("frameMilliseconds", "gpuHairMilliseconds"):
            b0_metric = b0[metric]
            p_metric = proposal[metric]
            if b0_metric.get("available") and p_metric.get("available"):
                b0_value = float(b0_metric["median"])
                p_value = float(p_metric["median"])
                pair[f"{metric}B0Median"] = b0_value
                pair[f"{metric}PMedian"] = p_value
                pair[f"{metric}DeltaMs"] = p_value - b0_value
                pair[f"{metric}ImprovementRate"] = (
                    (b0_value - p_value) / b0_value if b0_value > 0.0 else None
                )
        if pair["eligible"]:
            for metric in ("frameMilliseconds", "gpuHairMilliseconds"):
                for stat in ("p95", "p99", "overBudgetRate"):
                    a = to_float(b0[metric].get(stat))
                    b = to_float(proposal[metric].get(stat))
                    if a is not None and b is not None:
                        pair[f"{metric}_{stat}_delta"] = b - a
        if not input_match or not physical_input_match:
            for metric in ("frameMilliseconds", "gpuHairMilliseconds"):
                pair.pop(f"{metric}ImprovementRate", None)
                pair.pop(f"{metric}DeltaMs", None)
        paired_rows.append(pair)

    paired_groups: dict[tuple[str, str], list[dict[str, Any]]] = defaultdict(list)
    for row in paired_rows:
        paired_groups[(row["profile"], row["scenario"])].append(row)
    paired_uncertainty = [
        {"profile": key[0], "scenario": key[1], "metrics": {
            field: paired_seed_bootstrap(rows, field) for field in (
                "frameMillisecondsDeltaMs", "frameMilliseconds_p95_delta",
                "frameMilliseconds_p99_delta", "frameMilliseconds_overBudgetRate_delta",
                "gpuHairMillisecondsDeltaMs")}}
        for key, rows in sorted(paired_groups.items())
    ]

    report = {
        "schema": "hairgpu-thesis-statistical-report-v2",
        "sessionId": session_manifest.get("sessionId"),
        "formalCommit": session_manifest.get("formalCommit"),
        "frameBudgetMilliseconds": FRAME_BUDGET_MS,
        "profileStatus": profile_status,
        "caseCount": len(case_rows),
        "pairedCaseCount": len(paired_rows),
        "warnings": sorted(set(warnings)),
        "caseRows": case_rows,
        "aggregateRows": aggregate_rows,
        "pairedRows": paired_rows,
        "pairedUncertainty": paired_uncertainty,
    }

    report_directory = session / "report"
    write_json(report_directory / "thesis_statistical_report.json", report)

    with (report_directory / "thesis_aggregate_table.csv").open(
        "w", encoding="utf-8-sig", newline=""
    ) as handle:
        fieldnames = [
            "profile", "variant", "scenario", "metric", "count", "mean", "median",
            "p95", "p99", "minimum", "maximum", "overBudgetRate",
        ]
        writer = csv.DictWriter(handle, fieldnames=fieldnames, extrasaction="ignore")
        writer.writeheader()
        writer.writerows(aggregate_rows)

    with (report_directory / "thesis_paired_b0_p.csv").open(
        "w", encoding="utf-8-sig", newline=""
    ) as handle:
        fieldnames = [
            "profile", "scenario", "seed", "repetition", "scenarioInputHashMatch",
            "physicalScenarioInputHashMatch", "scenarioInputSha256",
            "physicalScenarioInputSha256",
            "frameMillisecondsB0Median", "frameMillisecondsPMedian",
            "frameMillisecondsDeltaMs", "frameMillisecondsImprovementRate",
            "gpuHairMillisecondsB0Median", "gpuHairMillisecondsPMedian",
            "gpuHairMillisecondsDeltaMs", "gpuHairMillisecondsImprovementRate",
        ]
        writer = csv.DictWriter(handle, fieldnames=fieldnames, extrasaction="ignore")
        writer.writeheader()
        writer.writerows(paired_rows)

    print(json.dumps({
        "status": "PASS",
        "report": str(report_directory / "thesis_statistical_report.json"),
        "caseCount": len(case_rows),
        "pairedCaseCount": len(paired_rows),
        "warningCount": len(set(warnings)),
    }, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
