"""Compare independent GPU Guide trajectories; never synthesize a reference."""
from __future__ import annotations
import array
import math
import struct
import sys
from itertools import zip_longest
from pathlib import Path

HEADER = struct.Struct("<5I")
MAGIC = 0x47545231
INTERVAL = 120

def snapshots(path):
    with Path(path).open("rb") as stream:
        last = -1
        while True:
            data = stream.read(HEADER.size)
            if not data:
                return
            if len(data) != HEADER.size:
                raise ValueError("truncated Guide trajectory header")
            magic, frame, count, particles, guides = HEADER.unpack(data)
            if magic != MAGIC or frame <= last or particles < 2 or guides < 1 or count != guides * particles or count > 16_000_000:
                raise ValueError("invalid Guide snapshot identity")
            last = frame
            vectors = []
            for _ in range(2):
                raw = stream.read(count * 16)
                if len(raw) != count * 16:
                    raise ValueError("truncated Guide trajectory positions")
                vec = array.array("f")
                vec.frombytes(raw)
                if sys.byteorder != "little":
                    vec.byteswap()
                if vec.itemsize != 4:
                    raise ValueError("unsupported float representation")
                vectors.append(vec)
            yield (frame, count, particles, guides), vectors

def compare(left, reference, first, stop, dt=1/60):
    if not (0 <= first < stop and math.isfinite(dt) and dt > 0):
        raise ValueError("invalid measurement window")
    expected = [f for f in range(first, stop) if f % INTERVAL == 0]
    rows = []
    for a, b in zip_longest(snapshots(left), snapshots(reference)):
        if a is None or b is None or a[0] != b[0]:
            raise ValueError("mismatched Guide snapshot identities")
        frame, count, particles, guides = a[0]
        if not first <= frame < stop:
            continue
        (p, pp), (q, qp) = a[1], b[1]
        squared = velocity_squared = max_sq = max_v2 = max_length_mm = 0.0
        invalid = valid = 0
        worst = None
        for index in range(count):
            i = index*4
            xyz, ref, old, old_ref = (tuple(v[i+j] for j in range(3)) for v in (p,q,pp,qp))
            if not all(math.isfinite(x) for x in xyz+ref+old+old_ref):
                invalid += 1
                continue
            d2 = sum((x-y)**2 for x,y in zip(xyz,ref))
            v2 = sum(((xyz[j]-old[j])-(ref[j]-old_ref[j]))**2 for j in range(3))/(dt*dt)
            squared += d2
            velocity_squared += v2
            valid += 1
            if d2 >= max_sq:
                max_sq, worst = d2, index
            max_v2 = max(max_v2,v2)
            if index%particles:
                prev, rprev = (tuple(v[i-4+j] for j in range(3)) for v in (p,q))
                if all(math.isfinite(x) for x in prev+rprev):
                    max_length_mm = max(max_length_mm,abs(math.dist(xyz,prev)-math.dist(ref,rprev))*1000)
        rows.append({"frame":frame,"points":count,"guides":guides,"particles_per_guide":particles,
                     "invalid_points":invalid,"valid_points":valid,
                     "position_rmse_mm":math.sqrt(squared/valid)*1000 if valid else None,
                     "position_max_mm":math.sqrt(max_sq)*1000 if valid else None,
                     "velocity_rmse_mm_per_s":math.sqrt(velocity_squared/valid)*1000 if valid else None,
                     "velocity_max_mm_per_s":math.sqrt(max_v2)*1000 if valid else None,
                     "segment_length_difference_max_mm":max_length_mm if valid else None,
                     "worst_guide":worst//particles if worst is not None else None,
                     "worst_local_point":worst%particles if worst is not None else None})
    if not expected or [r["frame"] for r in rows] != expected:
        raise ValueError("Guide snapshot coverage mismatch")
    valid_series = [(r["frame"], r["position_rmse_mm"]) for r in rows
                    if r["invalid_points"] == 0 and r["position_rmse_mm"] is not None]
    trend = None
    if len(valid_series) >= 2 and len(valid_series) == len(rows):
        # Descriptive least-squares slope, not a statistical independence claim.
        xmean = sum(x for x, _ in valid_series) / len(valid_series)
        ymean = sum(y for _, y in valid_series) / len(valid_series)
        denominator = sum((x-xmean)**2 for x, _ in valid_series)
        trend = sum((x-xmean)*(y-ymean) for x, y in valid_series) / denominator
    return {"samples":rows,"sample_frames":len(rows),
            "position_rmse_trend_mm_per_1000_frames": trend*1000 if trend is not None else None,
            "position_rmse_first_mm": rows[0]["position_rmse_mm"] if rows[0]["invalid_points"] == 0 else None,
            "position_rmse_last_mm": rows[-1]["position_rmse_mm"] if rows[-1]["invalid_points"] == 0 else None,
            "invalid_points":sum(r["invalid_points"] for r in rows),
            "position_max_mm":max((r["position_max_mm"] for r in rows if r["position_max_mm"] is not None),default=None),
            "velocity_max_mm_per_s":max((r["velocity_max_mm_per_s"] for r in rows if r["velocity_max_mm_per_s"] is not None),default=None),
            "scope":"Independent trajectories sampled every 120 frames; not analytic ground truth."}


CERT_HEADER = struct.Struct("<4I")

def classification_snapshots(path):
    with Path(path).open("rb") as stream:
        last = -1
        while True:
            data = stream.read(CERT_HEADER.size)
            if not data:
                return
            if len(data) != CERT_HEADER.size:
                raise ValueError("truncated certificate header")
            magic, frame, groups, partial = CERT_HEADER.unpack(data)
            if magic != 0x43455231 or frame <= last or not 0 < groups <= 16_000_000 or partial not in (0,1):
                raise ValueError("invalid classification identity")
            last = frame
            flags = array.array("I")
            if partial:
                raw = stream.read(groups * 16)
                if len(raw) != groups * 16:
                    raise ValueError("truncated group flags")
                flags.frombytes(raw)
                if sys.byteorder != "little":
                    flags.byteswap()
                if flags.itemsize != 4:
                    raise ValueError("unsupported uint representation")
            yield frame, groups, partial, flags

def audit_static_classification(left, reference, classification, first, stop, threshold_mm=0.5):
    """Independent sampled trajectory disagreement, not a one-step oracle.
    Each flag belongs to the actual pre-solve classification. A mismatch
    may reflect accumulated differences, not a causal missed update.
    """
    if not 0 <= first < stop or not math.isfinite(threshold_mm) or threshold_mm <= 0:
        raise ValueError("invalid certificate audit criteria")
    frames, partial_frames, static, invalid, excessive = [], 0, 0, 0, 0
    maximum = None
    for a,b,c in zip_longest(snapshots(left), snapshots(reference), classification_snapshots(classification)):
        if a is None or b is None or c is None or a[0] != b[0] or a[0][0] != c[0]:
            raise ValueError("classification/trajectory frame mismatch")
        frame,count,particles,guides = a[0]
        if c[1] != guides*(particles-1):
            raise ValueError("classification group count mismatch")
        if not first <= frame < stop:
            continue
        frames.append(frame)
        if not c[2]:
            continue
        partial_frames += 1
        p,q = a[1][0],b[1][0]
        for i in range(c[1]):
            dyn,reuse,repair,bad = c[3][4*i:4*i+4]
            if any(v not in (0,1) for v in (dyn,reuse,repair,bad)) or dyn+reuse+repair != 1 or bad > repair:
                raise ValueError("invalid classification flags")
            if not reuse:
                continue
            static += 1
            guide,segment = divmod(i,particles-1)
            start = guide*particles+segment
            indices = (4*start,4*(start+1))
            if not all(math.isfinite(v[k+j]) for v in (p,q) for k in indices for j in range(3)):
                invalid += 1
                continue
            error = max(math.dist(p[k:k+3],q[k:k+3])*1000 for k in indices)
            maximum = error if maximum is None else max(maximum,error)
            excessive += error > threshold_mm
    if not frames or frames != [f for f in range(first,stop) if f%INTERVAL==0]:
        raise ValueError("classification coverage mismatch")
    valid = static-invalid
    return {"status":"INCONCLUSIVE" if invalid or not valid else ("NOT_SUPPORTED" if excessive else "SUPPORTED"),
            "sample_frames":len(frames),"partial_sample_frames":partial_frames,
            "static_group_samples":static,"invalid_static_samples":invalid,
            "static_error_exceedances":excessive,"static_error_exceedance_ratio":excessive/valid if valid else None,
            "max_static_endpoint_error_mm":maximum,"threshold_mm":threshold_mm,
            "scope":"sampled pre-solve static classifications joined to independent full-update trajectory; not causal false-negative rate or all-frame proof"}
