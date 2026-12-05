import json
import sys
import tempfile
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"tools/final_stage"))
from hairgpu_extended_analysis import power_summary,fault_recovery,crossover,lod_summary,soak_qualification

class ExtendedAnalysisTests(unittest.TestCase):
    def test_power(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"p.jsonl"
            p.write_text("\n".join(json.dumps({"elapsedSeconds":i,"gpuPowerDrawW":100,"gpuPowerSingleBoard":True}) for i in range(5)))
            result=power_summary(p)
            self.assertEqual(result["board_energy_j_observed"],400)
            self.assertEqual(result["status"],"OBSERVED")
            p.write_text("\n".join(json.dumps({"elapsedSeconds":i,"gpuPowerDrawW":100}) for i in range(5)))
            self.assertIsNone(power_summary(p)["board_energy_j_observed"])
    def test_fault(self):
        routes={i:{"used_full_dynamic":False} for i in range(2,6)}
        counters={i:[0]*64 for i in range(2,6)}
        self.assertEqual(fault_recovery(routes,counters,1,True)["confirmed_frame"],4)
        counters.pop(3)
        self.assertEqual(fault_recovery(routes,counters,1,True)["status"],"INCONCLUSIVE")
    def test_fault_relapse_is_not_supported(self):
        routes={i:{"used_full_dynamic":False} for i in range(2,12)}
        counters={i:[0]*64 for i in routes}
        counters[9][35]=1
        self.assertEqual(fault_recovery(routes,counters,1,True)["qualification_status"],"NOT_SUPPORTED")

    def test_soak_missing_and_growth(self):
        record={"variant":"B0","performance":{"count":108000},"quality_gate_passed":True}
        process={"sampleCoverage":1.0,"gpuSampleCoverage":1.0,
                 "processPrivateSlopeMiBPerMin":0.1,"dxgiLocalUsageSlopeMiBPerMin":0.0}
        self.assertEqual(soak_qualification(record,process)["status"],"SUPPORTED")
        process["processPrivateSlopeMiBPerMin"]=2.0
        self.assertEqual(soak_qualification(record,process)["status"],"NOT_SUPPORTED")
        self.assertEqual(soak_qualification(record,{})["status"],"INCONCLUSIVE")

    def test_no_crossover_without_evidence(self):
        self.assertEqual(crossover([],[]),{})

    def test_lod(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"lod.csv"
            p.write_text("frame,stride,guide_count,follower_count,submitted_instances,vertices_per_strand\n120,4,4000,96000,28000,256\n")
            self.assertAlmostEqual(lod_summary(p,120,121,4)["draw_ratio_mean"],.28)
            with self.assertRaises(ValueError):
                lod_summary(p,120,122,4)
