"""Export independently frozen exploratory workloads using the native Viewer."""
import argparse
import json
import subprocess
from pathlib import Path
from hairgpu_final_run import sha256_file, canonical_json_sha256

VERSION = "sgapt-exploratory-v1"

SHAPES = {"canonical":0,"straight":1,"wave":2,"curly":3,"fiber-patch":4}

def generation(guides, followers, particles, length, shape=0, characters=1):
    if not all(type(x) is int for x in (guides,followers,particles,length,shape,characters)) or not (
            1 <= guides <= 4000 and 1 <= followers <= 64 and 8 <= particles <= 128
            and guides*(followers+1) <= 100000 and 50 <= length <= 1500 and 0 <= shape <= 4
            and (shape != 3 or particles >= 32) and characters in (1,2) and guides%characters==0 and (shape!=4 or characters==1)):
        raise ValueError("workload outside exploratory resource bounds")
    return {"primaryGuideStrandCount":guides,"followersPerGuide":followers,
            "displayStrandCount":guides*(followers+1),"particlesPerGuide":particles,
            "referenceLengthMm":length,"shape":shape,"characters":characters,"solverIterations":6,"groupsPerBlock":32}

def validate_generation(g):
    expected = generation(*(g[k] for k in ("primaryGuideStrandCount","followersPerGuide","particlesPerGuide","referenceLengthMm","shape","characters")))
    if any(type(g.get(k)) is not int or g[k]!=v for k,v in expected.items()):
        raise ValueError("exploratory generation mismatch")
    return expected

def expected_settings(g):
    return {"schemaVersion":"sgapt-exploratory-generator-v1","guideStrandCount":g["primaryGuideStrandCount"],
            "followersPerGuide":g["followersPerGuide"],"displayStrandCount":g["displayStrandCount"],
            "particlesPerStrand":g["particlesPerGuide"],"referenceLengthMm":g["referenceLengthMm"],"shape":g["shape"],"characters":g["characters"],
            "solverIterations":6,"groupsPerBlock":32}

def export(viewer, root, repo, g):
    validate_generation(g)
    if root.exists():
        raise FileExistsError(root)
    viewer,root = viewer.resolve(),root.resolve()
    root.parent.mkdir(parents=True,exist_ok=True)
    args = [str(g[k]) for k in ("primaryGuideStrandCount","followersPerGuide","particlesPerGuide","referenceLengthMm","shape","characters")]
    for command in ("--export-exploratory-source","--validate-exploratory-source"):
        subprocess.run([str(viewer),command,str(root),*args],cwd=viewer.parent,check=True,timeout=600)
    files = [("sourceAsset","exploratory.hairbin"),("generatedTopology","exploratory_topology.bin"),("generatorSettings","generator_settings.json")]
    settings=json.loads((root/"generator_settings.json").read_text())
    if settings != expected_settings(g): raise ValueError("native generator settings mismatch")
    git=lambda *a: subprocess.check_output(["git","-C",str(repo),*a],text=True).strip()
    manifest={"manifestVersion":VERSION,"freezeStatus":"FROZEN","generation":g,
              "sourceCommitSha":git("rev-parse","HEAD"),"sourceBranch":git("branch","--show-current"),
              "minimumCompatibleRuntimeVersion":5,"generationMode":"exploratory-native-export",
              "viewerSha256":sha256_file(viewer),"bundleFiles":[]}
    for key,name in files:
        p=root/name
        entry={"path":name,"sizeBytes":p.stat().st_size,"sha256":sha256_file(p)}
        manifest["bundleFiles"].append(entry)
        manifest[key+"Path"]=name
        manifest[key+"Sha256"]=entry["sha256"]
        if key=="sourceAsset": manifest["sourceAssetSizeBytes"]=entry["sizeBytes"]
    manifest["bundleFiles"].sort(key=lambda x:x["path"])
    manifest["bundleSha256"]=canonical_json_sha256(manifest["bundleFiles"])
    path=root/"frozen_asset_manifest.json"
    path.write_text(json.dumps(manifest,indent=2)+"\n",encoding="utf-8")
    return path

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--viewer",type=Path,required=True)
    p.add_argument("--repo",type=Path,default=Path(__file__).resolve().parents[2])
    p.add_argument("--output",type=Path,required=True)
    p.add_argument("--guides",type=int,required=True)
    p.add_argument("--followers",type=int,default=24)
    p.add_argument("--particles",type=int,default=128)
    p.add_argument("--length-mm",type=int,default=500)
    p.add_argument("--shape",choices=tuple(SHAPES),default="canonical")
    p.add_argument("--characters",type=int,choices=(1,2),default=1)
    a=p.parse_args()
    if subprocess.check_output(["git","-C",str(a.repo),"status","--porcelain","--untracked-files=no"],text=True).strip():
        p.error("commit tracked changes before freezing")
    print(export(a.viewer,a.output,a.repo,generation(a.guides,a.followers,a.particles,a.length_mm,SHAPES[a.shape],a.characters)))

if __name__=="__main__":
    main()
