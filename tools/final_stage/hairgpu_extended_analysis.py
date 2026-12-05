"""Analyze measured board power, fault recovery and route crossover without fabricating data."""
import json
import math
import statistics
from collections import defaultdict
from pathlib import Path

def finite(v):
    return type(v) in (float,int) and math.isfinite(v)

def power_summary(path, max_gap=5.0):
    """Integrate only adjacent observed samples of one board; exclude gaps."""
    path=Path(path)
    if not path.is_file():
        return None
    rows=[json.loads(line) for line in path.read_text(encoding="utf-8-sig").splitlines() if line.strip()]
    times=[r.get("elapsedSeconds") for r in rows]
    if len(times)<2 or not all(finite(x) for x in times) or any(b<=a for a,b in zip(times,times[1:])):
        return {"status":"INCONCLUSIVE","reason":"insufficient or nonmonotonic samples"}
    span=times[-1]-times[0]
    energy=duration=0.0
    count=0
    for a,b,t,u in zip(rows,rows[1:],times,times[1:]):
        p,q=a.get("gpuPowerDrawW"),b.get("gpuPowerDrawW")
        if u-t<=max_gap and finite(p) and finite(q) and p>=0 and q>=0 and a.get("gpuPowerSingleBoard") is True and b.get("gpuPowerSingleBoard") is True:
            energy+=(p+q)*.5*(u-t)
            duration+=u-t
            count+=1
    coverage=duration/span
    return {"status":"OBSERVED" if count>=3 and coverage>=.8 else "INCONCLUSIVE",
            "board_energy_j_observed":energy if count else None,"board_mean_w":energy/duration if duration else None,
            "covered_seconds":duration,"sample_span_seconds":span,"coverage":coverage,"intervals":count,
            "scope":"single GPU board, sampled process lifetime including warmup; not process energy or exact measured-frame energy"}

def fault_recovery(current,sources,submitted,detected,required=3):
    if detected is not True or type(submitted) is not int:
        return {"status":"INCONCLUSIVE","reason":"fault detector not observed"}
    hard=(15,22,35,36,37,38,59,60,62,63)
    streak=0
    for frame in sorted(k for k in current if k>submitted):
        counters=sources.get(frame)
        clean=(current[frame].get("used_full_dynamic") is False and isinstance(counters,list)
               and len(counters)>max(hard) and all(type(counters[i]) is int and counters[i]==0 for i in hard))
        if clean:
            if streak and frame!=previous+1: streak=0
            streak+=1
            previous=frame
            if streak>=required:
                # Recovery is not durable if a later observed partial frame
                # reports a hard error. Missing frames do not prove stability.
                later = [k for k in current if k > frame and current[k].get("used_full_dynamic") is False]
                valid_later = [k for k in later if isinstance(sources.get(k),list) and
                               len(sources[k])>max(hard) and
                               all(type(sources[k][i]) is int and sources[k][i]>=0 for i in hard)]
                relapse = [k for k in valid_later if any(sources[k][i]>0 for i in hard)]
                coverage = len(valid_later)/len(later) if later else None
                return {"status":"OBSERVED","first_clean_frame":frame-required+1,
                        "confirmed_frame":frame,"frames_to_confirmation":frame-submitted,
                        "post_confirmation_partial_frames":len(later),
                        "post_confirmation_counter_coverage":coverage,
                        "observed_relapse_frames":relapse,
                        "qualification_status":("NOT_SUPPORTED" if relapse or frame-submitted>120 else
                                                "SUPPORTED" if len(valid_later)>=5 and coverage>=.9 else "INCONCLUSIVE"),
                        "scope":"sampled counter recovery; provisional 120-frame deadline and 90% post-recovery coverage; not proof of geometry recovery"}
        else:
            streak=0
    return {"status":"INCONCLUSIVE","reason":"no consecutive clean observed partial frames after fault"}

def crossover(rows,pairs):
    """Measured P local-versus-B0 full comparisons, not nominal load floors."""
    index={(r["arm"],r["scenario"],r["seed"],r["repetition"],r["variant"]):r
           for r in rows if r.get("status")=="OBSERVED"}
    buckets=defaultdict(list)
    for pair in pairs:
        if pair.get("control")!="B0" or pair.get("profile")!="performance":
            continue
        key=(pair["arm"],pair["scenario"],pair["seed"],pair["repetition"])
        p=index.get((*key,"P"))
        if not p: continue
        n=p.get("novelty") or {}
        floor=(n.get("actual_controls") or {}).get("forced_dynamic_floor_percent")
        ratio=n.get("observed_dynamic_ratio_mean")
        if (not finite(floor) or not finite(ratio) or not 0<=ratio<=1
                or n.get("partial_frames",0)!=n.get("expected_route_rows",-1)
                or (n.get("counter_coverage_of_partial") or 0)<.25
                or not finite(pair.get("delta_p95_ms_P_minus_control"))):
            continue
        controls=p.get("runtime_controls") or {}
        signature=json.dumps({"source":p.get("source_identity"),"workload":p.get("workload"),"controls":{k:v for k,v in controls.items() if k!="HAIRGPU_N01_DYNAMIC_FLOOR_PERCENT"}},sort_keys=True)
        buckets[(pair["scenario"],signature,floor)].append((pair["seed"],ratio,pair["delta_p95_ms_P_minus_control"]))
    data=defaultdict(list)
    for (scenario,signature,floor),items in sorted(buckets.items()):
        by_seed=defaultdict(list)
        for seed,r,d in items: by_seed[seed].append((r,d))
        if len(by_seed)<3: continue
        means=[(statistics.mean(r for r,d in v),statistics.mean(d for r,d in v)) for v in by_seed.values()]
        data[(scenario,signature)].append({"floor_percent":floor,"actual_ratio":statistics.mean(r for r,d in means),
                               "delta_p95_ms":statistics.mean(d for r,d in means),"independent_seeds":len(means)})
    result={}
    for (scenario,signature),points in data.items():
        points.sort(key=lambda r:r["actual_ratio"])
        brackets=[]
        for a,b in zip(points,points[1:]):
            if a["actual_ratio"]<b["actual_ratio"] and a["delta_p95_ms"]<0<b["delta_p95_ms"]:
                brackets.append([a["actual_ratio"],b["actual_ratio"]])
        result.setdefault(scenario,[]).append({"status":"OBSERVED" if brackets else "INCONCLUSIVE","configuration":json.loads(signature),"points":points,
                          "brackets":brackets,"scope":"descriptive P local-route vs B0 full p95 crossover bracket; no extrapolation or automatic threshold change"})
    return result

def lod_summary(path, first, stop, stride, cycle=False):
    import csv
    observed=[]
    with Path(path).open(encoding="utf-8-sig",newline="") as stream:
        for row in csv.DictReader(stream):
            f,s,g,n,instances,v=(int(row[k]) for k in ("frame","stride","guide_count","follower_count","submitted_instances","vertices_per_strand"))
            expected=(1,2,4,2)[((f-first)//120)%4] if cycle else stride
            if not first<=f<stop or s!=expected or g<1 or n<0 or v<2 or instances!=g+(n+s-1)//s:
                raise ValueError("invalid observed LOD draw")
            observed.append((f,s,instances,g+n))
    if [r[0] for r in observed]!=list(range(first,stop)):
        raise ValueError("LOD draw evidence missing or repeated")
    return {"status":"OBSERVED","frames":len(observed),"min_instances":min(r[2] for r in observed),
            "max_instances":max(r[2] for r in observed),"draw_ratio_mean":statistics.mean(r[2]/r[3] for r in observed),
            "switches":sum(a[1]!=b[1] for a,b in zip(observed,observed[1:])),
            "scope":"actual ribbon DrawInstanced submission; full simulation topology remains unchanged"}


def soak_qualification(record, process, minimum_frames=108000):
    """Additional conservative sampled-soak gate, not a leak-free proof."""
    n = record.get("novelty") or {}
    p = record.get("performance") or {}
    hard = ("overflow","owner_mismatch","owner_duplicate","version_mismatch",
            "invalid_payload","descriptor_violation","nan","inf","repair_failure","dispatch_mismatch")
    problems = [name for name in hard if finite((n.get("counter_sum") or {}).get(name))
                and n["counter_sum"][name]>0]
    slopes = {k:process.get(k) for k in ("processPrivateSlopeMiBPerMin","dxgiLocalUsageSlopeMiBPerMin")}
    coverage = {k:process.get(k) for k in ("sampleCoverage","gpuSampleCoverage")}
    problems.extend(k for k,v in slopes.items() if finite(v) and v>1.0)
    missing = []
    if p.get("count",0)<minimum_frames: missing.append("frame_count")
    if record.get("quality_gate_passed") is not True: missing.append("quality_gate")
    if not all(finite(v) and .9<=v<=1 for v in coverage.values()): missing.append("memory_coverage")
    if not all(finite(v) for v in slopes.values()): missing.append("memory_slopes")
    if record.get("variant") != "B0":
        if n.get("route_rows") != p.get("count"): missing.append("route_coverage")
        if not n.get("partial_frames") or (n.get("counter_coverage_of_partial") or 0)<.9:
            missing.append("partial_counter_coverage")
        if not all(finite((n.get("counter_sum") or {}).get(k)) for k in hard):
            missing.append("hard_counters")
    return {"status":"NOT_SUPPORTED" if problems else "INCONCLUSIVE" if missing else "SUPPORTED",
            "observed_problems":problems,"missing":missing,"memory_slopes":slopes,"memory_coverage":coverage,
            "criteria":{"minimum_frames":minimum_frames,"maximum_growth_mib_per_min":1.0,"minimum_coverage":.9},
            "scope":"provisional sampled robustness criteria; not proof of absence of leaks or errors"}
