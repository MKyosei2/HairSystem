"""Run the final SG-APT diagnostic and confirmation matrix on the Windows host.

The frozen runner owns real execution and validation. Each arm has a distinct
output directory; failed runs are never overwritten. A plan is not evidence.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import subprocess
import sys
from pathlib import Path

ARMS = {
    "original": [],
    "capacity100": ["--payload-percent", "100"],
    "recovery": ["--payload-percent", "100", "--gpu-only-timing", "--recovery-frames", "32"],
    "optimized": ["--payload-percent", "100", "--gpu-only-timing", "--recovery-frames", "32",
                  "--sparse-render", "--direct-full-render", "--compact-follower-points"],
    "qualified": ["--payload-percent", "100", "--gpu-only-timing", "--recovery-frames", "32",
                  "--sparse-render", "--direct-full-render", "--compact-follower-points",
                  "--dense-payload", "--strict-capacity", "--rebase-history"],
}
ABLATIONS = "B0,P,A1,A7,A8,A10,A11,A12"
DIAGNOSTIC_SCENARIOS = "S01,S08,S11,S12,S14,S15,S16,S17"


def digest(path):
    h = hashlib.sha256()
    with Path(path).open("rb") as f:
        for block in iter(lambda: f.read(1048576), b""):
            h.update(block)
    return h.hexdigest()


def write_json(path, value):
    tmp = path.with_suffix(".tmp")
    tmp.write_text(json.dumps(value, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    tmp.replace(path)


def plan(phase, selected_arm="optimized"):
    if phase == "performance-causes":
        # Single-factor successive controls on the same workload and seeds.
        # Quality and performance remain separate, with no reference timing.
        common = ARMS["optimized"]
        arms = (("cause_optimized",common),
                ("cause_strict",[*common,"--strict-capacity"]),
                ("cause_dense",[*common,"--strict-capacity","--dense-payload"]),
                ("cause_rebase",[*common,"--strict-capacity","--dense-payload","--rebase-history"]))
        return [(name if profile=="performance" else name+"_quality",profile,"B0,P",
                 "S01,S11,S15","1,2,3",1,controls)
                for name,controls in arms for profile in ("formal","performance")]
    if phase == "dense-qualification":
        return [(name, "smoke", "B0,P", "S01,S11,S15,S17", "1", 1, ARMS[name])
                for name in ("optimized", "qualified")]
    if phase == "follower-trajectory":
        return [("follower_trajectory", "smoke", "P,A12", "S01,S11,S15", "1,2,3", 1,
                 [*ARMS["qualified"], "--guide-trajectory", "--follower-trajectory"])]
    if phase == "guide-reference":
        return [("trajectory", "smoke", "P,A12", "S01,S08,S11,S14,S15,S16", "1,2,3", 1,
                 [*ARMS["qualified"], "--guide-trajectory"])]
    if phase == "mechanisms":
        return [(p, p, "B0,B2,B3,B5,B6,B7,P," + ",".join(f"A{i}" for i in range(1,16)),
                 "S01,S11,S15", "1,2,3", 1, ARMS["qualified"])
                for p in ("formal", "performance")]
    if phase == "low-spec":
        return [("gtx1660", "gtx1660", "B0,P", "S01,S11,S15,S17", "1,2,3", 1, ARMS[selected_arm])]
    if phase == "qualification":
        return [("qualify", "smoke", "B0,P", "S01,S15", "1", 1, ARMS[selected_arm])]
    if phase == "memory":
        # A1 always reserves the full payload; P receives the reduced pool.
        return [(f"{profile}_pool{p}", profile, "P,A1", "S01,S15", "1,2,3", 1,
                 ["--payload-percent", str(p), *ARMS["optimized"][2:]])
                for profile in ("formal", "performance") for p in (25, 50)]
    if phase == "diagnostic":
        return [(name, "smoke", "B0,P", DIAGNOSTIC_SCENARIOS, "1", 1, controls)
                for name, controls in ARMS.items() if name != "qualified"]
    if phase == "crossover":
        return [(f"crossover{p:03}", "performance", "B0,P", "S11,S15", "1,2,3", 1,
                 [*ARMS[selected_arm], "--dynamic-floor-percent", str(p), "--dynamic-ratio-percent", "100"])
                for p in (0,10,25,50,75,90,100)]
    if phase == "ratio":
        return [(f"floor{p:03}", "smoke", "P,A12", "S11,S15", "1", 1,
                 [*ARMS["optimized"], "--dynamic-floor-percent", str(p)])
                for p in (0, 1, 5, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100)]
    if phase == "lod":
        return [(f"lod{s}", "performance", "B0,P", "S01,S15", "1,2,3", 1,
                 [*ARMS[selected_arm],"--render-lod-stride",str(s)]) for s in (1,2,4)] + [
                 ("lod_cycle","performance","B0,P","S01,S15","1,2,3",1,
                  [*ARMS[selected_arm],"--render-lod-stride","1","--render-lod-cycle"])]
    if phase == "power":
        return [("power", "performance", "B0,P", "S01,S11,S15", "1,2,3", 1, ARMS[selected_arm])]
    if phase == "reference":
        return [(name, "smoke", "P", "S01,S08,S11,S12,S14,S15", "1", 1, controls)
                for name, controls in (("range", [*ARMS["recovery"], "--same-follower-reference"]),
                    ("point", [*ARMS["optimized"], "--same-follower-reference"]))]
    if phase == "fault":
        return [(fault, "smoke", "P", "S01,S11,S15", "1", 1,
                 [*ARMS["optimized"], "--fault", fault]) for fault in ("invalid-index", "stale-version")]
    if phase == "feedback":
        return [(name, "performance", "B0,P", "S01,S14,S15", "1", 1, controls)
                for name, controls in (("serial", ARMS[selected_arm]),
                    ("async", [*ARMS[selected_arm], "--async-counters"]))]
    if phase == "sensitivity":
        common = ARMS["optimized"]
        return (
            [(f"payload{p}", "smoke", "P", "S01,S11,S14,S15", "1", 1,
              ["--payload-percent", str(p), *common[2:]]) for p in (25, 50, 75, 100)]
            + [(f"block{b}", "smoke", "P", "S01,S11,S14,S15", "1", 1,
                [*common, "--block-size", str(b)]) for b in (16, 32, 64)]
            + [(f"threshold{t}", "smoke", "P", "S01,S11,S14,S15", "1", 1,
                [*common, "--dynamic-ratio-percent", str(t)]) for t in (35, 65, 90)]
        )
    if phase == "ablation":
        # A12 removes adaptive fast-path selection; retain full capacity and
        # avoid recovery and timing-policy changes that would confound this arm.
        return [(p, p, ABLATIONS, "S01,S08,S11,S14,S15", "1,2,3", 2,
                 ["--payload-percent", "100", "--sparse-render", "--direct-full-render"])
                for p in ("formal", "performance")]
    if phase == "confirmation":
        return [(p, p, "B0,P", "all" if p in ("formal", "performance") else "S14,S15",
                 "1,2,3" if p in ("formal", "performance") else "1",
                 3 if p != "soak" else 1, ARMS[selected_arm])
                for p in ("formal", "performance", "determinism", "soak")]
    raise ValueError(phase)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--repo", type=Path, default=Path(__file__).resolve().parents[2])
    ap.add_argument("--viewer", type=Path)
    ap.add_argument("--template", type=Path)
    ap.add_argument("--asset-manifest", type=Path, help="Existing frozen 100k asset bundle manifest.")
    ap.add_argument("--output", required=True, type=Path)
    ap.add_argument("--phase", choices=("qualification", "dense-qualification", "performance-causes", "diagnostic", "sensitivity", "feedback", "ratio", "crossover", "power", "lod", "reference", "guide-reference", "follower-trajectory", "fault", "memory", "ablation", "mechanisms", "low-spec", "confirmation"), required=True)
    ap.add_argument("--arm", choices=tuple(ARMS), default="optimized",
                    help="Provisional confirmation/feedback arm; select using diagnostic results before measuring.")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--continue-on-error", action="store_true")
    ap.add_argument("--resume", action="store_true", help="Resume only untouched planned arms; preserve every failed/incomplete arm.")
    args = ap.parse_args()
    repo = args.repo.resolve()
    viewer = (args.viewer or repo / "bin/Release/HairSystem/HairSystem.exe").resolve()
    template = (args.template or repo / "docs/sample_assets/final_runtime_suite_template.json").resolve()
    matrix = repo / "tools/final_stage/hairgpu_novelty01_matrix.py"
    if not matrix.is_file() or not template.is_file() or not viewer.is_file():
        ap.error("matrix, template or built Release viewer is missing")
    root = args.output.resolve()
    root.mkdir(parents=True, exist_ok=args.resume)
    manifest_path = root / "final_plan.json"
    revision = subprocess.run(["git", "-C", str(repo), "rev-parse", "HEAD"],
                              capture_output=True, text=True, check=True).stdout.strip()
    dirty = subprocess.run(["git", "-C", str(repo), "status", "--porcelain",
                           "--untracked-files=no"], capture_output=True, text=True, check=True).stdout
    if dirty and not args.dry_run:
        ap.error("tracked source changes must be committed before measuring")
    manifest_value = args.asset_manifest or os.environ.get("HAIRGPU_FROZEN_ASSET_MANIFEST")
    if not manifest_value:
        configured = json.loads(template.read_text(encoding="utf-8-sig"))["source"]["asset_manifest"]
        manifest_value = template.parent / configured
    asset = Path(manifest_value).resolve()
    if not asset.is_file():
        ap.error("frozen asset manifest missing: " + str(asset) + "; use --asset-manifest")
    env = dict(os.environ, HAIRGPU_FROZEN_ASSET_MANIFEST=str(asset))
    manifest = {"schema": "sgapt-final-plan-v1", "phase": args.phase, "commit": revision, "asset_manifest": str(asset), "asset_sha256": digest(asset),
                "viewer_sha256": digest(viewer) if viewer.is_file() else None,
                "template_sha256": digest(template), "matrix_sha256": digest(matrix),
                "dry_run": args.dry_run, "arms": []}
    for name, profile, variants, scenarios, seeds, repetitions, controls in plan(args.phase, args.arm):
        command = [sys.executable, str(matrix), "--repo", str(repo), "--viewer", str(viewer),
                   "--template", str(template), "--output", str(root / name),
                   "--profile", profile, "--variants", variants, "--scenarios", scenarios,
                   "--seeds", seeds, "--repetitions", str(repetitions), "--decision-audit",
                   "--applied-input-audit", *controls]
        if args.dry_run:
            command.append("--dry-run")
        if args.continue_on_error or args.phase == "fault":
            command.append("--continue-on-error")
        manifest["arms"].append({"name": name, "command": command, "status": "planned"})
    if args.resume:
        previous = json.loads(manifest_path.read_text(encoding="utf-8"))
        for key in ("schema", "phase", "commit", "viewer_sha256", "template_sha256", "matrix_sha256", "asset_sha256", "dry_run"):
            if manifest.get(key) != previous.get(key):
                ap.error("resume identity mismatch: " + key)
        if [a["command"] for a in previous["arms"]] != [a["command"] for a in manifest["arms"]]:
            ap.error("resume plan mismatch")
        manifest = previous
    write_json(manifest_path, manifest)
    failed = False
    for arm in manifest["arms"]:
        if arm["status"] != "planned":
            failed |= arm["status"] != "completed"
            continue
        if (root / arm["name"]).exists():
            arm["status"] = "incomplete"
            failed = True
            write_json(manifest_path, manifest)
            continue
        arm["status"] = "running"
        write_json(root / "final_plan.json", manifest)
        with (root / (arm["name"] + ".log")).open("w", encoding="utf-8") as log:
            result = subprocess.run(arm["command"], cwd=repo, env=env, stdout=log, stderr=subprocess.STDOUT)
        arm["exit_code"] = result.returncode
        arm["status"] = "completed" if result.returncode == 0 else "failed"
        failed |= result.returncode != 0
        write_json(root / "final_plan.json", manifest)
        if failed and not args.continue_on_error and args.phase != "fault":
            break
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
