import sys
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"tools/final_stage"))
from hairgpu_exploratory_suite import generation,validate_generation,expected_settings
from hairgpu_exploratory_suite import plan

class ExploratoryAssetTests(unittest.TestCase):
    def test_layout(self):
        g=generation(1000,24,64,500,3)
        self.assertEqual(g["displayStrandCount"],25000)
        self.assertEqual(validate_generation(g),g)
        self.assertEqual(expected_settings(g)["shape"],3)
        g["displayStrandCount"]=1
        with self.assertRaises(ValueError): validate_generation(g)
    def test_bounds(self):
        for args in ((4001,24,128,500,0),(4000,25,128,500,0),(1000,24,8,500,3)):
            with self.assertRaises(ValueError): generation(*args)
    def test_independent_workloads(self):
        for phase in ("scale","shape","multi-scalp","fiber-patch"):
            for name,g in plan(phase): self.assertEqual(validate_generation(g),g)
