from __future__ import annotations

import csv
import importlib.util
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch


MODULE_PATH = Path(__file__).with_name("hairgpu_novelty01_preflight.py")
SPEC = importlib.util.spec_from_file_location("hairgpu_novelty01_preflight", MODULE_PATH)
assert SPEC and SPEC.loader
preflight = importlib.util.module_from_spec(SPEC)
# Register before exec_module: dataclasses resolve postponed annotations via sys.modules.
sys.modules[SPEC.name] = preflight
SPEC.loader.exec_module(preflight)


FORMAL_COLUMNS = [
    "schema_version", "frame", "source_frame", "variant", "feature_mask",
    "proposal_ms_ewma", "full_dynamic_ms_ewma", "used_full_dynamic",
    "ground_truth_samples", "false_static_samples", "false_dynamic_samples",
    "position_rmse_mm", "position_max_mm", "follower_error_mm", "render_error_mm",
] + [f"counter_{i}" for i in range(64)]


class Novelty01PreflightTests(unittest.TestCase):
    """Exercise the current source/runtime preflight, not the retired matrix API."""

    def test_missing_formal_csv_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            findings = []
            preflight.validate_formal_csv(Path(tmp) / "missing.csv", findings)
            self.assertEqual([(f.severity, f.code) for f in findings],
                             [("error", "E_TELEMETRY_MISSING")])

    def test_complete_formal_csv_schema_is_accepted(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "formal.csv"
            with path.open("w", encoding="utf-8", newline="") as handle:
                writer = csv.DictWriter(handle, fieldnames=FORMAL_COLUMNS)
                writer.writeheader()
                writer.writerow({key: 0 for key in FORMAL_COLUMNS})
            findings = []
            preflight.validate_formal_csv(path, findings)
            self.assertEqual(findings, [])
            # Schema/row-presence validation only; not proof of real measurements.

    def test_empty_formal_csv_and_missing_counter_are_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "formal.csv"
            with path.open("w", encoding="utf-8", newline="") as handle:
                csv.writer(handle).writerow(FORMAL_COLUMNS[:-1])
            findings = []
            preflight.validate_formal_csv(path, findings)
            self.assertEqual({f.code for f in findings if f.severity == "error"},
                             {"E_TELEMETRY_COLUMNS", "E_TELEMETRY_EMPTY"})
            self.assertTrue(any("counter_63" in f.message for f in findings))

    def test_obsolete_layout_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "overlay").mkdir()
            findings = []
            preflight.validate_repository_layout(root, findings)
            self.assertTrue(any(f.code == "E_OBSOLETE_DUPLICATE_TREE"
                                and f.severity == "error" for f in findings))

    def test_non_git_directory_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            findings = []
            with patch.object(preflight, "git_output", return_value=(1, "")):
                identity = preflight.collect_git_identity(Path(tmp), findings, True)
            self.assertFalse(identity["available"])
            self.assertEqual([f.code for f in findings], ["E_GIT_REPOSITORY"])

    def test_fxc_unavailable_is_fail_closed_when_required(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            for required, severity, code in (
                (True, "error", "E_FXC_UNAVAILABLE"),
                (False, "warning", "W_FXC_UNAVAILABLE"),
            ):
                with self.subTest(required=required):
                    findings = []
                    with patch.object(preflight, "find_fxc", return_value=None):
                        preflight.compile_hlsl(Path(tmp), findings, required)
                    self.assertEqual([(f.severity, f.code) for f in findings],
                                     [(severity, code)])

    def test_compile_covers_every_shader_entry_and_preserves_failure(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            findings = []
            def compile_stub(command):
                entry = command[command.index("/E") + 1]
                return subprocess.CompletedProcess(
                    command, 1 if entry == "N01BuildRootFramesCS" else 0,
                    stdout="synthetic shader compiler failure",
                )
            with patch.object(preflight, "find_fxc", return_value="fxc.exe"):
                with patch.object(preflight, "run", side_effect=compile_stub) as runner:
                    preflight.compile_hlsl(Path(tmp), findings, True)
            commands = [call.args[0] for call in runner.call_args_list]
            observed = [cmd[cmd.index("/E") + 1] for cmd in commands]
            expected = list(preflight.ENTRY_POINTS) + list(preflight.RENDER_CACHE_ENTRY_POINTS)
            self.assertEqual(observed, expected)
            self.assertEqual(len(observed), len(set(observed)))
            for cmd in commands:
                entry = cmd[cmd.index("/E") + 1]
                if entry in preflight.ENTRY_POINTS:
                    self.assertIn(f"N01_BINDING_MODE={preflight.ENTRY_POINTS[entry]}", cmd)
            self.assertEqual([f.code for f in findings], ["E_HLSL_COMPILE"])
            self.assertIn("N01BuildRootFramesCS", findings[0].message)


if __name__ == "__main__":
    unittest.main()
