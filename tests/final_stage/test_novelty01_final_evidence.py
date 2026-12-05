"""Synthetic regression fixtures for final evidence; not GPU experiment results."""
import importlib.util
import json
import tempfile
import unittest
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/final_stage"))


def module(name):
    spec = importlib.util.spec_from_file_location(name, ROOT / "tools/final_stage" / (name + ".py"))
    result = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(result)
    return result


evidence = module("hairgpu_final_evidence")
class NativePlan:
    @staticmethod
    def plan(phase, selected_arm="optimized"):
        import subprocess
        exe = ROOT / "bin/Release/HairSystemExperiment/HairSystemExperiment.exe"
        return json.loads(subprocess.check_output([str(exe), "--diagnostic-plan", phase, selected_arm], encoding="utf-8"))

runner = NativePlan()


class FinalEvidenceTests(unittest.TestCase):
    def test_frame_continuity(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "frames.csv"
            p.write_text("sourceFrameIndex,frameMilliseconds\n5,10\n6,20\n", encoding="utf-8")
            result = evidence.read_frames(p, 2)
            self.assertEqual(result["median"], 15)
            self.assertEqual(result["budget_ratio"], 0.5)
            p.write_text("sourceFrameIndex,frameMilliseconds\n5,10\n7,20\n", encoding="utf-8")
            with self.assertRaises(ValueError):
                evidence.read_frames(p, 2)

    def test_delayed_partial_counter_deduplication(self):
        counters = [0] * 64
        counters[1] = 42
        rows = [
            dict(frame=5, used_full_dynamic=False, counters_valid=False),
            dict(frame=6, used_full_dynamic=True, counters_valid=True, source_frame=5, counters=counters),
            dict(frame=7, used_full_dynamic=True, counters_valid=True, source_frame=5, counters=counters),
        ]
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "novelty.jsonl"
            p.write_text("\n".join(map(json.dumps, rows)), encoding="utf-8")
            result = evidence.read_novelty(p, 5, 8)
            self.assertEqual(result["partial_frames"], 1)
            self.assertEqual(result["distinct_partial_counter_frames"], 1)
            self.assertEqual(result["counter_sum"]["static_reuse"], 42)
            self.assertEqual(result["counter_coverage_of_partial"], 1)

    def test_full_dynamic_is_not_zero_reuse_evidence(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "novelty.jsonl"
            p.write_text(json.dumps(dict(frame=5, used_full_dynamic=True, counters_valid=False)), encoding="utf-8")
            result = evidence.read_novelty(p, 5, 6)
            self.assertIsNone(result["counter_sum"]["static_reuse"])
            self.assertIsNone(result["counter_coverage_of_partial"])

    def test_bootstrap_does_not_treat_frames_as_runs(self):
        result = evidence.pair_stats([-2.0, -2.0, -2.0])
        self.assertEqual(result["bootstrap_ci95"], [-2.0, -2.0])
        self.assertIsNone(evidence.pair_stats([-2.0])["bootstrap_ci95"])

    def test_seed_clusters_and_trajectory(self):
        import struct
        rows = [{"seed": 1, "repetition": i, "delta_p95_ms_P_minus_control": -2}
                for i in range(3)]
        self.assertIsNone(evidence.seed_pair_stats(rows)["bootstrap_ci95"])
        rows.extend({"seed": i, "repetition": 0, "delta_p95_ms_P_minus_control": -2}
                    for i in (2, 3))
        self.assertEqual(evidence.seed_pair_stats(rows)["bootstrap_ci95"], [-2, -2])
        with tempfile.TemporaryDirectory() as d:
            a, b = Path(d)/"a.bin", Path(d)/"b.bin"
            header = struct.pack("<5I",0x47545231, 120, 2, 2, 1)
            vectors = struct.pack("<8f", 0,0,0,1, .001,0,0,1)
            zero = struct.pack("<8f", *([0]*8))
            a.write_bytes(header+vectors+zero)
            b.write_bytes(header+zero+zero)
            result = evidence.compare_trajectory(a,b,120,121)
            self.assertAlmostEqual(result["position_max_mm"],1,places=5)
            self.assertAlmostEqual(result["velocity_max_mm_per_s"],60,places=4)
            b.write_bytes(header+zero)
            with self.assertRaises(ValueError):
                evidence.compare_trajectory(a,b,120,121)

    def test_cost_attribution_does_not_impute_missing_gpu_passes(self):
        p={"performance":{"mean":20,"p95":24,"gpu_passes":{
            "compactionGpuMilliseconds":{"mean":2,"coverage":1}}},
            "novelty":{"capacity_guard_mean_ms":1}}
        b={"performance":{"mean":15,"p95":16,"gpu_passes":{}}}
        result=evidence.cost_attribution(p,b)
        self.assertEqual(result["mean_frame_delta_ms"],5)
        self.assertEqual(result["frame_p95_delta_ms"],8)
        self.assertIsNone(result["stages"]["compactionGpuMilliseconds"]["mean_delta_ms"])
        b["performance"]["gpu_passes"]["compactionGpuMilliseconds"]={"mean":1,"coverage":1}
        self.assertEqual(evidence.cost_attribution(p,b)["stages"]["compactionGpuMilliseconds"]["mean_delta_ms"],1)

    def test_performance_causes_are_single_factor_arms(self):
        arms=[row for row in runner.plan("performance-causes") if row[1]=="performance"]
        self.assertEqual(len(arms),4)
        for before,after in zip(arms,arms[1:]):
            self.assertEqual(set(after[-1])-set(before[-1]),
                             {{"cause_strict":"--strict-capacity","cause_dense":"--dense-payload","cause_rebase":"--rebase-history"}[after[0]]})
            self.assertEqual(before[2:6],after[2:6])

    def test_determinism_requires_hashes_and_three_repetitions(self):
        matrix = module("hairgpu_novelty01_matrix")
        rows = [dict(ok=True,variant="P",scenario="S14",seed=1,repetition=i,
                     result={"aggregate":{k:"abc" for k in matrix.DETERMINISM_FIELDS}})
                for i in range(3)]
        self.assertEqual(matrix.validate_determinism(rows), [])
        self.assertTrue(matrix.validate_determinism(rows[:1]))
        rows[1]["result"]["aggregate"].pop("finalPositionHash")
        self.assertTrue(matrix.validate_determinism(rows))

    def test_independent_static_classification_audit(self):
        import struct
        with tempfile.TemporaryDirectory() as tmp:
            a,b,c = [Path(tmp)/name for name in ("p.bin","q.bin","flags.bin")]
            header = struct.pack("<5I",0x47545231,120,2,2,1)
            p = struct.pack("<8f",0,0,0,1,.001,0,0,1)
            q = struct.pack("<8f",0,0,0,1,0,0,0,1)
            a.write_bytes(header+p+p)
            b.write_bytes(header+q+q)
            c.write_bytes(struct.pack("<4I",0x43455231,120,1,1)+struct.pack("<4I",0,1,0,0))
            result = evidence.audit_static_classification(a,b,c,120,121)
            self.assertEqual(result["status"], "NOT_SUPPORTED")
            self.assertEqual(result["static_error_exceedances"], 1)
            c.write_bytes(struct.pack("<4I",0x43455231,120,1,0))
            self.assertEqual(evidence.audit_static_classification(a,b,c,120,121)["status"], "INCONCLUSIVE")

    def test_mixed_source_seeds_are_not_pooled(self):
        common = dict(arm="a", profile="performance", scenario="S01", control="B0")
        a = dict(common, seed=1, source_identity={"commit":"old"})
        b = dict(common, seed=2, source_identity={"commit":"new"})
        self.assertEqual(evidence.separate_mixed_identity_pairs([a,b])[0], [])
        self.assertEqual(len(evidence.separate_mixed_identity_pairs([a,b])[1]), 1)
        b["source_identity"] = a["source_identity"]
        self.assertEqual(evidence.separate_mixed_identity_pairs([a,b]), ([a,b], []))

    def test_inventory_and_zero_evidence(self):
        self.assertTrue(all(evidence.evaluate_hypotheses([], [])[h]["status"] == "INCONCLUSIVE"
                            for h in ("H1", "H2", "H3", "H4", "H5")))
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "buffers.csv"
            p.write_text("buffer,byte_width,usage,bind_flags\ncores,64,0,0\npayload_0,128,0,0\npayload_owner_0,32,0,0\n", encoding="utf-8")
            r = evidence.read_buffer_inventory(p)
            self.assertEqual(r["requested_bytes"], 224)
            self.assertEqual(r["payload_bytes"], 128)
            self.assertEqual(r["owner_bytes"], 32)

    def test_fault_counter_is_joined_to_submission_source(self):
        counters = [0] * 64
        counters[38] = 1
        rows = [
            dict(frame=5, used_full_dynamic=False, counters_valid=False, fault_kind=64, fault_submitted_frame=5),
            dict(frame=6, used_full_dynamic=True, counters_valid=True, source_frame=5,
                 counters=counters, fault_kind=64, fault_submitted_frame=5),
        ]
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "novelty.jsonl"
            p.write_text("\n".join(map(json.dumps, rows)), encoding="utf-8")
            self.assertIs(evidence.read_novelty(p, 5, 7)["fault"]["detector_observed"], True)

    def test_plan_controls_are_independent(self):
        self.assertEqual(len(runner.plan("diagnostic")), 4)
        self.assertEqual(len(runner.plan("sensitivity")), 10)
        for arm in runner.plan("sensitivity"):
            self.assertEqual(arm[-1].count("--payload-percent"), 1)
        self.assertNotIn("--async-counters", runner.plan("feedback")[0][-1])
        self.assertIn("--async-counters", runner.plan("feedback")[1][-1])


if __name__ == "__main__":
    unittest.main()
