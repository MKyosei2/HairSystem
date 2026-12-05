"""Generate native shape/scale bundles and run paired B0/P exploratory measurements."""
import argparse
import json
import os
import subprocess
import sys
from pathlib import Path
from hairgpu_final_run import exploratory_native, validate_generation, expected_settings
import shutil

SHAPES = {"canonical":0,"straight":1,"wave":2,"curly":3,"fiber-patch":4}

def generation(guides, followers, particles, length, shape=0, characters=1):
    return exploratory_native("generation", [guides, followers, particles, length, shape, characters])

def export(viewer, root, repo, g):
    git = shutil.which("git")
    if not git: raise ValueError("Git unavailable")
    return Path(exploratory_native("export", dict(viewer=str(viewer),root=str(root),repo=str(repo),git=git,generation=g)))

def plan(phase):
    if phase=="scale":
        return [(f"g{g}_p{p}",generation(g,24,p,500))
                for g,p in ((1000,128),(2000,128),(4000,128),(4000,32),(4000,64))]
    if phase=="fiber-patch":
        return [("fiber25k",generation(1000,24,64,300,4)),("fiber50k",generation(2000,24,64,300,4))]
    if phase=="multi-scalp":
        return [("one_50k",generation(2000,24,128,500,0,1)),
                ("one_100k",generation(4000,24,128,500,0,1)),
                ("two_50k",generation(4000,24,128,500,0,2))]
    if phase=="shape":
        return [(f"{name}_l{length}",generation(2000,24,128,length,SHAPES[name]))
                for name,length in (("canonical",100),("canonical",500),("canonical",1000),
                                    ("straight",500),("wave",500),("curly",500))]
    raise ValueError(phase)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--repo",type=Path,default=Path(__file__).resolve().parents[2])
    p.add_argument("--viewer",type=Path)
    p.add_argument("--output",type=Path,required=True)
    p.add_argument("--phase",choices=("scale","shape","multi-scalp","fiber-patch"),required=True)
    p.add_argument("--quality",action="store_true")
    p.add_argument("--plan-only",action="store_true")
    a=p.parse_args()
    workloads=plan(a.phase)
    if a.plan_only:
        print(json.dumps(workloads,indent=2))
        return 0
    repo=a.repo.resolve()
    viewer=(a.viewer or repo/"bin/Release/HairSystem/HairSystem.exe").resolve()
    if not viewer.is_file(): p.error("build Release x64 viewer first")
    if subprocess.check_output(["git","-C",str(repo),"status","--porcelain","--untracked-files=no"],text=True).strip():
        p.error("commit tracked changes before measurement")
    root=a.output.resolve()
    root.mkdir(parents=True,exist_ok=False)
    (root/"plan.json").write_text(json.dumps(workloads,indent=2))
    failed=False
    for name,g in workloads:
        try:
            manifest=export(viewer,root/name/"asset",repo,g)
            profiles=["exploratory"]+ (["exploratory-quality"] if a.quality else [])
            for profile in profiles:
                cmd=[sys.executable,str(repo/"tools/final_stage/hairgpu_novelty01_matrix.py"),
                     "--repo",str(repo),"--viewer",str(viewer),"--template",
                     str(repo/"docs/sample_assets/final_runtime_suite_template.json"),
                     "--output",str(root/name/profile),"--profile",profile,
                     "--variants","B0,P","--scenarios","S01" if a.phase in {"multi-scalp","fiber-patch"} else "S01,S11,S15","--seeds","1,2,3",
                     "--repetitions","1","--decision-audit","--applied-input-audit",
                     "--payload-percent","100","--gpu-only-timing","--recovery-frames","32",
                     "--sparse-render","--direct-full-render","--compact-follower-points",
                     "--dense-payload","--strict-capacity","--rebase-history","--continue-on-error"]
                with (root/name/(profile+".log")).open("w",encoding="utf-8") as log:
                    result=subprocess.run(cmd,cwd=repo,env=dict(os.environ,HAIRGPU_FROZEN_ASSET_MANIFEST=str(manifest)),
                                          stdout=log,stderr=subprocess.STDOUT)
                failed |= result.returncode!=0
        except (ValueError,OSError,subprocess.SubprocessError) as exc:
            failed=True
            folder=root/name
            folder.mkdir(exist_ok=True)
            (folder/"failure.json").write_text(json.dumps({"error":str(exc)}))
    return int(failed)

if __name__=="__main__":
    raise SystemExit(main())
