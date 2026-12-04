"""Regression tests for the decision audit (synthetic telemetry only)."""
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location(
    "hairgpu_decision_audit", ROOT / "tools/final_stage/hairgpu_decision_audit.py"
)
audit_module = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(audit_module)


class DecisionAuditTest(unittest.TestCase):
    def run_audit(self, rows, start=0, stop=None):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "telemetry.jsonl"
            path.write_text("\n".join(json.dumps(row) for row in rows) + "\n", encoding="utf-8")
            return audit_module.audit(path, start, stop)

    @staticmethod
    def row(frame, mask=0, valid=False, source=0):
        return dict(frame=frame, full_dynamic_reason_mask=mask,
                    used_full_dynamic=bool(mask), decision_counter_valid=valid,
                    decision_counter_source_frame=source)

    def test_overlapping_reasons(self):
        result = self.run_audit([self.row(1, 384, True, 0), self.row(2)], 1, 3)
        self.assertEqual(result["status"], "OBSERVED")
        self.assertEqual(result["reason_counts"], {"dynamic_ratio": 1, "payload_overflow": 1})

    def test_duplicate_frame(self):
        self.assertEqual(self.run_audit([self.row(1), self.row(1)])["status"], "INVALID")

    def test_legacy_log(self):
        self.assertEqual(self.run_audit([{"frame": 1, "used_full_dynamic": True}])["status"], "INCONCLUSIVE")

    def test_counter_without_source(self):
        self.assertEqual(self.run_audit([self.row(1, 256)])["status"], "INVALID")

    def test_missing_frame(self):
        result = self.run_audit([self.row(1), self.row(3)], 1, 4)
        self.assertEqual(result["status"], "INCONCLUSIVE")
        self.assertEqual(result["missing_frames"], 1)

    def test_repeated_counter_decision(self):
        self.assertEqual(self.run_audit([self.row(1, 256, True, 0), self.row(2, 256, True, 0)])["status"], "INVALID")


if __name__ == "__main__":
    unittest.main()
