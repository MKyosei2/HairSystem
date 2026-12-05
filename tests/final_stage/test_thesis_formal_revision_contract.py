from __future__ import annotations

import importlib
import json
import math
import re
import sys
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
FINAL_STAGE_DIR = ROOT / "tools" / "final_stage"
if str(FINAL_STAGE_DIR) not in sys.path:
    sys.path.insert(0, str(FINAL_STAGE_DIR))

RUNNER = FINAL_STAGE_DIR / "Run_Thesis_B0_P_Formal_7030.ps1"
LEGACY_RUNNER = FINAL_STAGE_DIR / "Run_Thesis_B0_P_Formal.ps1"
MATRIX = FINAL_STAGE_DIR / "hairgpu_formal_revision.py"
REPORT = FINAL_STAGE_DIR / "native/DevelopmentReport.cpp"
FINAL_GATE = FINAL_STAGE_DIR / "native/FormalFinalGate.cpp"
CONTRACT = ROOT / "docs" / "experiments" / "NOVELTY01_FORMAL_CONTRACT_7030.json"


class ThesisFormalExperiment7030Tests(unittest.TestCase):
    def test_7030_contract_is_exactly_90_paired_runs_without_smoke(self) -> None:
        contract = json.loads(CONTRACT.read_text(encoding="utf-8"))
        design = contract["comparisonDesign"]
        budget = design["runBudget"]
        self.assertEqual(design["samplingPolicy"], "paired-thesis-90-v1")
        self.assertIs(design["formalSmokeIncluded"], False)
        self.assertIs(design["qualificationRequiredForFormalEvidence"], False)
        self.assertEqual(budget["formalTotalRuns"], 90)
        self.assertEqual(budget["expectedRunsPerMethod"], 45)
        self.assertEqual(
            budget["profileRunCounts"],
            {
                "pilot": 10,
                "formal": 36,
                "performance": 36,
                "determinism": 4,
                "soak": 4,
            },
        )
        self.assertNotIn("smoke", budget["profileRunCounts"])

    def test_7030_result_policy_records_threshold_misses(self) -> None:
        policy = json.loads(CONTRACT.read_text(encoding="utf-8"))["resultPolicy"]
        self.assertEqual(
            policy["fatalIssuePolicy"],
            "nan-inf-crash-input-mismatch-corruption-v1",
        )
        self.assertIs(policy["performanceThresholdMissIsFatal"], False)
        self.assertIs(policy["qualityThresholdMissIsFatal"], False)
        self.assertIs(policy["hardwareThermalOrClockThresholdMissIsFatal"], False)
        self.assertIs(policy["recordNonFatalOutcomes"], True)

    def test_7030_runner_detaches_qualification_and_removes_formal_smoke(self) -> None:
        source = RUNNER.read_text(encoding="utf-8")
        self.assertIn('"Qualification",', source)
        self.assertNotIn('\n        "Smoke",\n', source)
        self.assertIn('detach-qualification-from-asset', source)
        self.assertIn('smoke-to-qualification', source)
        self.assertIn('pilot-dependency', source)
        self.assertIn('Assert-CompletedStages -Session $session -Required @("Asset")', source)
        self.assertIn('paired-thesis-90-v1', source)
        self.assertIn('expectedFormalRunCount = 90', source)
        self.assertIn('expectedMethodRunCount = 45', source)
        self.assertIn('90 total / 45 B0 / 45 P', source)

    def test_7030_replace_regex_once_accepts_empty_replacement(self) -> None:
        source = RUNNER.read_text(encoding="utf-8")
        self.assertIn(
            '[Parameter(Mandatory = $true)][AllowEmptyString()][string]$Replacement,',
            source,
        )
        self.assertGreaterEqual(source.count("-Replacement ''"), 2)

    def test_7030_runtime_transform_patterns_match_7029_exactly_once(self) -> None:
        source = LEGACY_RUNNER.read_text(encoding="utf-8")
        patterns = {
            "stage-set": r'"Asset",\s*"Smoke",\s*"Pilot",',
            "sampling-policy": r'\$ReducedSamplingPolicy\s*=\s*"paired-thesis-100-v1"',
            "matrix-runtime-path": r'\$matrix\s*=\s*Join-Path \$Repo "tools\\final_stage\\hairgpu_novelty01_matrix\.py"',
            "report-runtime-path": r'"--formal-report",\s*\$session\.Directory,\s*"70\.29"',
            "final-gate-runtime-path": r'"--formal-final-gate",\s*\$session\.Directory,\s*"70\.29"',
            "detach-qualification-from-asset": r'(?m)^[ \t]*Invoke-PreFormalQualificationSuite -Session \$session[ \t]*\r?$',
            "smoke-to-qualification": r'(?ms)^[ \t]*"Smoke"\s*\{.*?^[ \t]*"Pilot"\s*\{',
            "pilot-dependency": r'Assert-CompletedStages -Session \$session -Required @\("Smoke"\)',
            "remove-smoke-directory": r'"environment", "integrity", "logs", "smoke", "pilot",',
            "session-90-run-metadata": r'samplingPolicy = \$ReducedSamplingPolicy\s*expectedFormalRunCount = 100\s*expectedMethodRunCount = 50',
            "report-remove-smoke-profile": r'(?m)^[ \t]*smoke = 10[ \t]*\r?$',
            "report-summary-count-condition": r'\$summaries\.Count -ne 6',
            "report-summary-count-message": r'requires exactly 6 formal matrix summaries',
            "report-total-count-condition": r'\$total -ne 100 -or \$b0Total -ne 50 -or \$pTotal -ne 50',
            "report-total-count-message": r'Expected=100/50/50',
            "report-pass-message": r'Pre-Report evidence gate: PASS \(100 total / 50 B0 / 50 P\)',
            "thermal-conditioning-7030": r'(?ms)function Invoke-SoakThermalConditioning \{.*?^function Invoke-PreFormalQualificationSuite \{',
        }
        for label, pattern in patterns.items():
            with self.subTest(label=label):
                self.assertEqual(
                    len(re.findall(pattern, source, flags=re.DOTALL)),
                    1,
                    f"70.30 runtime transform {label!r} no longer has exactly one 70.29 target",
                )

    def test_7030_runner_uses_7030_matrix_report_and_final_gate(self) -> None:
        source = RUNNER.read_text(encoding="utf-8")
        self.assertIn("hairgpu_formal_revision.py", source)
        self.assertIn("--formal-report", source)
        self.assertIn("--formal-final-gate", source)
        self.assertIn("NOVELTY01_FORMAL_CONTRACT_7030.json", source)

    def test_7030_thermal_guard_rejects_idle_p8_and_is_nonfatal(self) -> None:
        source = RUNNER.read_text(encoding="utf-8")
        for marker in (
            '[string]$gpu.pstate -ne "P8"',
            '$minimumLoadedUtilizationPercent',
            '$minimumLoadedClockMHz',
            'p8IdleRejected = $true',
            'nonFatal = $true',
            'DIAGNOSTIC_ONLY_NOT_LOADED',
            'formal Soak continues',
        ):
            self.assertIn(marker, source)

    def test_7030_matrix_binds_policy_to_production_execute_case(self) -> None:
        module = importlib.import_module("hairgpu_formal_revision")
        bound = module.legacy.final_run.execute_case.__globals__.get("validate_outputs")
        self.assertIs(bound, module._validate_outputs_7030)

    def test_7030_matrix_demotes_only_finite_thermal_clock_outcomes(self) -> None:
        module = importlib.import_module("hairgpu_formal_revision")
        payload = {
            "valid": False,
            "qualityGatePassed": False,
            "issues": [
                {
                    "severity": "error",
                    "code": "E_HARDWARE_GPU_TEMPERATURE_SPREAD",
                    "expected": 12.0,
                    "observed": 23.0,
                },
                {
                    "severity": "error",
                    "code": "E_HARDWARE_GPU_CLOCK_DROP",
                    "expected": 0.15,
                    "observed": 0.9226519337016574,
                },
            ],
        }
        result = module._demote_nonfatal_outcomes(payload)
        self.assertTrue(result["valid"])
        self.assertFalse(result["qualityGatePassed"])
        self.assertEqual(len(result["nonFatalOutcomeIssues"]), 2)
        self.assertTrue(all(item["severity"] == "quality" for item in result["issues"]))

        for observed in (None, math.nan, math.inf, -math.inf):
            with self.subTest(observed=observed):
                fatal = module._demote_nonfatal_outcomes(
                    {
                        "valid": False,
                        "qualityGatePassed": False,
                        "issues": [
                            {
                                "severity": "error",
                                "code": "E_HARDWARE_GPU_CLOCK_DROP",
                                "observed": observed,
                            }
                        ],
                    }
                )
                self.assertFalse(fatal["valid"])
                self.assertEqual(fatal["issues"][0]["severity"], "error")

    def test_7030_production_binding_applies_demotion_not_just_helper(self) -> None:
        module = importlib.import_module("hairgpu_formal_revision")
        payload = {
            "valid": False,
            "qualityGatePassed": False,
            "issues": [
                {
                    "severity": "error",
                    "code": "E_HARDWARE_GPU_TEMPERATURE_SPREAD",
                    "expected": 12.0,
                    "observed": 23.0,
                }
            ],
        }
        original = module._original_validate_outputs
        try:
            module._original_validate_outputs = lambda *args, **kwargs: payload
            bound = module.legacy.final_run.execute_case.__globals__["validate_outputs"]
            result = bound(object(), object(), object(), object())
        finally:
            module._original_validate_outputs = original
        self.assertTrue(result["valid"])
        self.assertEqual(result["issues"][0]["severity"], "quality")

    def test_7030_hardware_identity_and_integrity_failures_stay_fatal(self) -> None:
        module = importlib.import_module("hairgpu_formal_revision")
        for code, observed in (
            ("E_HARDWARE_GPU_NAME", "Wrong GPU"),
            ("E_HARDWARE_AC_POWER", False),
            ("E_HARDWARE_POWER_SCHEME", "balanced"),
            ("E_HARDWARE_GPU_CLOCK_SAMPLES", 0),
            ("E_HARDWARE_GPU_STABILITY_WINDOW", "wrong-policy"),
            ("E_NAN_STATE", 1),
        ):
            with self.subTest(code=code):
                result = module._demote_nonfatal_outcomes(
                    {
                        "valid": False,
                        "qualityGatePassed": False,
                        "issues": [
                            {"severity": "error", "code": code, "observed": observed}
                        ],
                    }
                )
                self.assertFalse(result["valid"])
                self.assertEqual(result["issues"][0]["severity"], "error")

    def test_7030_matrix_source_keeps_integrity_validator_and_binding_guard(self) -> None:
        source = MATRIX.read_text(encoding="utf-8")
        self.assertIn("NON_FATAL_HARDWARE_OUTCOME_CODES", source)
        self.assertIn('"E_HARDWARE_GPU_TEMPERATURE_SPREAD"', source)
        self.assertIn('"E_HARDWARE_GPU_CLOCK_DROP"', source)
        policy = (ROOT / "tools/final_stage/native/FormalOutcomePolicy.cpp").read_text(encoding="utf-8")
        self.assertIn('--formal-outcome-policy', source)
        self.assertIn('item.object["severity"]=Json::string("quality")', policy)
        self.assertIn('result.object["valid"]=Json::boolean(valid)', policy)
        self.assertIn('legacy.final_run.execute_case.__globals__', source)
        self.assertIn('_RUNTIME_GLOBALS["validate_outputs"] = _validate_outputs_7030', source)
        self.assertIn('determinismOutcomeIssues', source)
        self.assertIn('payload["determinismIssues"] = []', source)
        self.assertIn('scenarioInputParityIssues', source)

    def test_7030_final_gate_requires_90_45_45_without_smoke(self) -> None:
        source = FINAL_GATE.read_text(encoding="utf-8")
        self.assertIn('old?100:90', source)
        self.assertIn('each=total/2', source)
        self.assertIn('if(old)expected["smoke"]=10', source)
        self.assertIn('paired-thesis-90-v1', source)


    def test_7030_report_exposes_nonfatal_outcomes(self) -> None:
        source = REPORT.read_text(encoding="utf-8")
        for marker in ('r["expectedTotalRunCount"]=Json::number(90)', 'r["expectedMethodRunCount"]=Json::number(45)', 'r["formalSmokeIncluded"]=Json::boolean(false)', 'qualityOutcomeIssues', 'determinismOutcomeIssues', 'fatalIntegrityIssues'):
            self.assertIn(marker, source)




class NativeFormalWindowContractTests(unittest.TestCase):
    def test_all_revisions_keep_fixed_design_and_guard_policy(self):
        for rev in ("7030", "7031", "7032"):
            contract = json.loads((ROOT / "docs/experiments" / f"NOVELTY01_FORMAL_CONTRACT_{rev}.json").read_text(encoding="utf-8"))
            design = contract["comparisonDesign"]
            self.assertEqual(design["runBudget"]["formalTotalRuns"], 90)
            self.assertEqual(design["runBudget"]["expectedRunsPerMethod"], 45)
            self.assertEqual(design["runBudget"]["profileRunCounts"], {"pilot":10,"formal":36,"performance":36,"determinism":4,"soak":4})
            self.assertFalse(design["formalSmokeIncluded"])
            self.assertFalse(design["qualificationRequiredForFormalEvidence"])
            policy = contract["resultPolicy"]
            for key in ("performanceThresholdMissIsFatal","qualityThresholdMissIsFatal","hardwareThermalOrClockThresholdMissIsFatal","determinismMismatchIsFatal"):
                self.assertFalse(policy[key])
            if rev == "7030":
                continue
            fixed = contract["fixedWorkload"]
            for key, value in {"displayStrandCount":100000,"guideStrandCount":4000,"followersPerGuide":24,"particlesPerStrand":128,"solverIterations":6,"groupsPerBlock":32,"renderWidth":1920,"renderHeight":1080,"presentSyncInterval":0}.items():
                self.assertEqual(fixed[key], value)
            self.assertFalse(fixed["vsync"])
            guard = contract["formalWindowGuard"]
            self.assertEqual(guard["revision"], "fixed-client-window-guard-v2" if rev == "7032" else "fixed-client-window-guard-v1")
            for key,value in {"required":True,"expectedClientWidth":1920,"expectedClientHeight":1080,"expectedGuardRecords":90,"disableResizeFrame":True,"disableMaximize":True,"autoRecoverAfterActualResize":False,"viewerExit92RemainsFatal":True,"guardFailureExitCode":96}.items():
                self.assertEqual(guard[key],value)
            if rev == "7032":
                self.assertEqual(guard["normalShutdownWindowGraceSeconds"], 2.0)
                self.assertFalse(guard["normalShutdownWindowLossIsViolation"])
                self.assertTrue(guard["guardFailureAfterNativeSuccessIsFatal"])

    def test_revision_binding_is_exact_and_restorable(self):
        module = importlib.import_module("hairgpu_formal_revision")
        try:
            for revision in ("70.30","70.31","70.32"):
                module.configure_revision(revision)
                self.assertEqual(module.FORMAL_REVISION, revision)
                self.assertEqual(module.legacy.FORMAL_CONTRACT_RELATIVE, Path("docs/experiments/NOVELTY01_FORMAL_CONTRACT_" + revision.replace(".","") + ".json"))
                bound = module.legacy.final_run.execute_case.__globals__
                self.assertIs(bound["validate_outputs"], module._validate_outputs_7030)
                self.assertIs(bound["run_process"], module._original_run_process if revision == "70.30" else module._run_process_guarded)
        finally:
            module.configure_revision("70.30")

    def test_native_error_preservation_and_guard_filter(self):
        module = importlib.import_module("hairgpu_formal_revision")
        self.assertTrue(module._is_formal_viewer_command([r"C:\x\HairSystem.exe","--formal-run"]))
        self.assertFalse(module._is_formal_viewer_command([r"C:\x\HairSystem.exe","--native-self-test"]))
        self.assertFalse(module._is_formal_viewer_command(["other.exe","--formal-run"]))
        self.assertFalse(module._is_formal_viewer_command([]))
        for status in (None, {"status":"FAIL","violations":[]},{"status":"PASS","violations":[{}]}):
            self.assertEqual(module._guard_result_return_code(92,status),92)
            self.assertEqual(module._guard_result_return_code(7,status),7)
            self.assertEqual(module._guard_result_return_code(0,status),96)
        self.assertEqual(module._guard_result_return_code(0,{"status":"PASS","violations":[]}),0)

    def test_native_source_and_guard_final_gate(self):
        source = (FINAL_STAGE_DIR / "native/WindowGuard.cpp").read_text(encoding="utf-8")
        for marker in ("WS_THICKFRAME","WS_MAXIMIZEBOX","SetWindowLongPtrW","AdjustWindowRectEx","SetWindowPos","SC_SIZE","SC_MAXIMIZE","GetClientRect","window-lost-before-process-exit","client-area-changed","primary-display-changed","graceMs=2000","formalWindowGuardSelfTest"):
            self.assertIn(marker,source)
        gate = FINAL_GATE.read_text(encoding="utf-8")
        for marker in ('valid==90&&passed==90&&revisionCount==90','formal_window_guard_7031.json','formal_window_guard_7032.json','E_FORMAL_WINDOW_GUARD','expectedTotalRunCount','expectedMethodRunCount'):
            self.assertIn(marker,gate)
        self.assertLess(gate.index("if(guarded){auto audit=formalGuardAudit"),gate.index('auto m=read(session/L"formal_session.json")'))
        self.assertIn('r["formalWindowGuard"]=audit', REPORT.read_text(encoding="utf-8"))

    def test_transformed_runners_bind_shared_adapter(self):
        for rev,base in (("7031","7030"),("7032","7031")):
            source = (FINAL_STAGE_DIR / f"Run_Thesis_B0_P_Formal_{rev}.ps1").read_text(encoding="utf-8")
            for marker in (f"Run_Thesis_B0_P_Formal_{base}.ps1","hairgpu_formal_revision.py","test_thesis_formal_revision_contract.py",f"NOVELTY01_FORMAL_CONTRACT_{rev}.json","--formal-report","--formal-final-gate"):
                self.assertIn(marker,source)

if __name__ == "__main__":
    unittest.main()
