"""Audit CPU route decisions independently of delayed GPU counters."""
import argparse
from collections import Counter
import json
from pathlib import Path

REASONS = (
    "optimized_full_dynamic", "warmup", "hold", "missing_warmup_counters",
    "topology", "edit", "dependency", "dynamic_ratio", "payload_overflow",
    "gpu_request", "repair_failure", "false_static", "ewma", "pre_solve_admission",
)
COUNTER_BITS = sum(1 << i for i in range(7, 12))


def audit(path, start=0, stop=None):
    """Frame bounds are inclusive start/exclusive stop, in logged frame IDs."""
    counts, issues, seen, sources = Counter(), [], set(), set()
    full = partial = unavailable = rows = 0
    with Path(path).open(encoding="utf-8-sig") as stream:
        for line_no, line in enumerate(stream, 1):
            try:
                row = json.loads(line)
                frame = row["frame"]
                if type(frame) is not int or frame < 0:
                    raise ValueError("invalid frame")
            except (ValueError, TypeError, KeyError) as exc:
                issues.append(f"line {line_no}: {exc}")
                continue
            if frame < start or (stop is not None and frame >= stop):
                continue
            if frame in seen:
                issues.append(f"duplicate frame {frame}")
                continue
            seen.add(frame)
            rows += 1
            mask = row.get("full_dynamic_reason_mask")
            used = row.get("used_full_dynamic")
            valid = row.get("decision_counter_valid")
            source = row.get("decision_counter_source_frame")
            if type(mask) is not int or mask < 0 or type(used) is not bool or type(valid) is not bool:
                unavailable += 1
                continue
            if mask >> len(REASONS) or bool(mask) != used:
                issues.append(f"frame {frame}: inconsistent decision mask")
                continue
            if valid:
                if type(source) is not int or not 0 <= source <= frame or source in sources:
                    issues.append(f"frame {frame}: invalid/repeated decision counter source")
                    continue
                sources.add(source)
            elif mask & COUNTER_BITS:
                issues.append(f"frame {frame}: counter reason without valid source")
                continue
            full += int(used)
            partial += int(not used)
            counts.update(reason for bit, reason in enumerate(REASONS) if mask & (1 << bit))
    expected = None if stop is None else stop - start
    missing = None if expected is None else expected - rows
    status = "INVALID" if issues else "INCONCLUSIVE" if not rows or unavailable or missing else "OBSERVED"
    return {"status": status, "rows": rows, "full_dynamic_frames": full,
            "partial_frames": partial, "unavailable_rows": unavailable,
            "unique_decision_counter_sources": len(sources), "reason_counts": dict(counts),
            "missing_frames": missing, "issues": issues,
            "scope": {"start_inclusive": start, "stop_exclusive": stop},
            "note": "Reasons may overlap; OBSERVED is not proof of hypothesis support or actual GPU dispatch."}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("telemetry", type=Path)
    parser.add_argument("--start", type=int, default=0)
    parser.add_argument("--stop", type=int)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if args.start < 0 or (args.stop is not None and args.stop <= args.start):
        parser.error("invalid frame range")
    if args.output.resolve() == args.telemetry.resolve():
        parser.error("output must not overwrite raw telemetry")
    result = audit(args.telemetry, args.start, args.stop)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    return 0 if result["status"] == "OBSERVED" else 2


if __name__ == "__main__":
    raise SystemExit(main())
