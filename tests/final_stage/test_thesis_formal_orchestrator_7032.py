from __future__ import annotations

import base64
import json
import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
ORCHESTRATOR = ROOT / "tools" / "final_stage" / "Run_Thesis_B0_P_Formal_7032_All.ps1"
DOC = ROOT / "docs" / "experiments" / "NOVELTY01_FORMAL_7032_ORCHESTRATION.md"


class ThesisFormalOrchestrator7032Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.source = ORCHESTRATOR.read_text(encoding="utf-8")
        cls.doc = DOC.read_text(encoding="utf-8")

    def test_7032_is_orchestration_only_and_keeps_7031_evidence(self) -> None:
        self.assertIn('$OrchestrationRevision = "70.32"', self.source)
        self.assertIn('$FormalRevision = "70.31"', self.source)
        self.assertIn("Run_Thesis_B0_P_Formal_7031.ps1", self.source)
        self.assertNotIn("Run_Thesis_B0_P_Formal_7032.ps1", self.source)
        self.assertIn("formal revision 70.31", self.doc)

    def test_power_plan_is_authoritative_by_guid_not_localized_name(self) -> None:
        guid = "8c5e7fda-e8bf-4a96-9a85-a6e23a8c635c"
        self.assertGreaterEqual(self.source.count(guid), 1)
        self.assertIn("Get-ActivePowerSchemeGuid", self.source)
        self.assertIn("powerPlanGuid", self.source)
        self.assertIn(
            "localized power-plan name intentionally ignored",
            self.source.lower(),
        )
        self.assertNotIn("高パフォーマンス", self.source)
        self.assertNotRegex(
            self.source,
            r"powerPlan\s+-notmatch\s+.*High performance",
        )

    def test_complete_stage_order_is_fixed_and_excludes_smoke_and_qualification(self) -> None:
        expected = [
            "Prepare",
            "Asset",
            "Pilot",
            "Quality",
            "Performance",
            "Determinism",
            "Soak",
            "Report",
            "VerifyBranches",
            "FinalGate",
            "Archive",
        ]
        positions = []
        for stage in expected:
            token = f'Invoke-FormalStage -Stage "{stage}"'
            self.assertEqual(self.source.count(token), 1, token)
            positions.append(self.source.index(token))
        self.assertEqual(positions, sorted(positions))
        self.assertNotIn('Invoke-FormalStage -Stage "Smoke"', self.source)
        self.assertNotIn('Invoke-FormalStage -Stage "Qualification"', self.source)

    def test_cumulative_window_guard_checks_match_90_run_design(self) -> None:
        for count in (0, 10, 46, 82, 86, 90):
            self.assertIn(
                f"Assert-WindowGuardCount -ExpectedCount {count}",
                self.source,
            )
        self.assertIn('formal_window_guard_7031.json', self.source)
        self.assertIn('fixed-client-window-guard-v1', self.source)
        self.assertIn('viewerExit92RemainsFatal', self.source)

    def test_final_completion_requires_gate_session_archive_and_hash(self) -> None:
        self.assertIn('FORMAL_COMPLETE_VALID', self.source)
        self.assertIn('FinalGate did not PASS', self.source)
        self.assertIn('Get-FileHash -LiteralPath $archivePath -Algorithm SHA256', self.source)
        self.assertIn('Window Guard evidence: PASS', self.source)
        self.assertIn('Assert-FinalEvidence', self.source)

    def test_real_run_requires_exact_main_commit(self) -> None:
        self.assertIn('Real formal execution requires -ExpectedCommit', self.source)
        self.assertIn('origin/main does not match ExpectedCommit', self.source)
        self.assertIn('Local main does not match ExpectedCommit', self.source)
        self.assertRegex(self.source, r'ExpectedCommit.*40-character')

    def test_validate_only_path_is_hardware_free_and_exercises_7031_transform(self) -> None:
        self.assertIn('[switch]$ValidateOnly', self.source)
        validate_index = self.source.index('if ($ValidateOnly)')
        host_index = self.source.index('Assert-FormalHostPreflight\n', validate_index)
        self.assertLess(validate_index, host_index)
        validate_block = self.source[validate_index:host_index]
        self.assertIn('-ValidateTransformOnly', validate_block)
        self.assertIn('70.32 orchestrator parser/runtime validation: PASS', validate_block)

    def test_actual_runner_drains_native_gpu_queries_and_has_preparation_boundary(self) -> None:
        source = (ORCHESTRATOR.parent / "Run_Thesis_B0_P_Formal_7032_FIXED.ps1").read_text(encoding="utf-8")
        self.assertIn('$raw = @(& $exe "--query-gpu=$Query" "--format=csv,noheader,nounits" 2>&1)', source)
        self.assertIn('$code = $LASTEXITCODE', source)
        self.assertNotRegex(source, r'nvidiaSmi\.Source[^\n]*Select-Object -First')
        self.assertIn('[switch]$PrepareOnly', source)
        self.assertIn('[switch]$ResumePrepared', source)
        self.assertIn('Invoke-FormalStage -Stage "Qualification"', source)
        boundary = source.index('if ($PrepareOnly) {')
        pilot = source.index('Invoke-FormalStage -Stage "Pilot"', boundary)
        self.assertIn('return', source[boundary:pilot])
        self.assertIn('READY_FOR_FORMAL', source)
        self.assertIn('Prepare,Asset', source)
        self.assertIn('qualificationSha256', source)

    @unittest.skipUnless(sys.platform == "win32", "Windows PowerShell 5.1 native-process test")
    def test_native_gpu_query_drains_stdout_and_rejects_nonzero_or_empty(self) -> None:
        # Exercise the actual PowerShell functions with a harmless native command,
        # not a GPU or an inferred source-level success.
        with tempfile.TemporaryDirectory() as tmp:
            fixture = Path(tmp) / "fake-nvidia.cmd"
            fixture.write_text(
                '@echo off\n'
                'if "%HAIRGPU_TEST_GPU_MODE%"=="fail" (\n'
                '  echo synthetic failure 1>&2\n'
                '  exit /b 9\n'
                ')\n'
                'if "%HAIRGPU_TEST_GPU_MODE%"=="empty" exit /b 0\n'
                'echo NVIDIA GeForce RTX 4070 Ti SUPER, 16376\n'
                'echo second row, 1024\n'
                'exit /b 0\n',
                encoding="ascii",
            )
            script = r"""
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$tokens = $null
$errors = $null
# Match the actual 70.30 loader: explicit UTF-8, independent of the
# Windows ANSI code page (the legacy runner contains Japanese text).
$source = [IO.File]::ReadAllText($env:HAIRGPU_TEST_RUNNER, [Text.Encoding]::UTF8)
$ast = [System.Management.Automation.Language.Parser]::ParseInput(
    $source, [ref]$tokens, [ref]$errors)
if (@($errors).Count -ne 0) {
    throw ("Parser failed: " + (($errors | ForEach-Object { $_.Message }) -join ' | '))
}
$func = $ast.Find({
    param($node)
    $node -is [System.Management.Automation.Language.FunctionDefinitionAst] -and
        $node.Name -eq 'Get-NvidiaQueryRows'
}, $true)
if ($null -eq $func) { throw 'Native query function missing' }
. ([scriptblock]::Create($func.Extent.Text))
function Get-Command {
    param([string]$Name)
    if ($Name -ne 'nvidia-smi.exe') { throw 'Unexpected command lookup' }
    [pscustomobject]@{ Source = $env:HAIRGPU_TEST_GPU_CMD }
}
function Start-Sleep { param([int]$Seconds) }
$env:HAIRGPU_TEST_GPU_MODE = 'ok'
$rows = @(Get-NvidiaQueryRows -Query 'name,memory.total')
if ($rows.Count -ne 2 -or $rows[0] -ne 'NVIDIA GeForce RTX 4070 Ti SUPER, 16376') {
    throw 'Native output was not completely drained'
}
foreach ($mode in @('fail','empty')) {
    $env:HAIRGPU_TEST_GPU_MODE = $mode
    $caught = $false
    try { $null = @(Get-NvidiaQueryRows -Query 'name,memory.total') }
    catch {
        if ($_.Exception.Message -notmatch 'query failed after 3 attempts') { throw }
        if ($mode -eq 'fail' -and $_.Exception.Message -notmatch 'ExitCode=9') { throw }
        $caught = $true
    }
    if (-not $caught) { throw "Invalid native result accepted: $mode" }
}
Write-Output 'NATIVE_QUERY_TEST_PASS'
"""
            for name in ("Run_Thesis_B0_P_Formal_7032_FIXED.ps1",
                         "Run_Thesis_B0_P_Formal.ps1",
                         "Run_Thesis_B0_P_Formal_7032_All.ps1"):
                with self.subTest(runner=name):
                    env = dict(os.environ, HAIRGPU_TEST_GPU_CMD=str(fixture),
                               HAIRGPU_TEST_RUNNER=str(ORCHESTRATOR.parent / name))
                    cp = subprocess.run(
                        ["powershell.exe", "-NoProfile", "-NonInteractive", "-Command", script],
                        env=env, capture_output=True, text=True, errors="replace", timeout=30,
                    )
                    self.assertEqual(cp.returncode, 0, cp.stdout + cp.stderr)
                    self.assertIn("NATIVE_QUERY_TEST_PASS", cp.stdout)

    @unittest.skipUnless(sys.platform == "win32", "Windows native process integration")
    def test_native_process_runner_preserves_bytes_arguments_and_failure(self) -> None:
        helper = ORCHESTRATOR.parent / "Invoke-HairSystemNativeProcess.ps1"
        with tempfile.TemporaryDirectory(prefix="hair process ") as tmp:
            root = Path(tmp)
            child = root / "child script.py"
            child.write_text(
                "import json,sys,time\n"
                "mode=sys.argv[1]\n"
                "sys.stdout.buffer.write(json.dumps(sys.argv[2:],ensure_ascii=False).encode('utf-8'))\n"
                "sys.stdout.buffer.flush()\n"
                "sys.stderr.buffer.write(b'warning on stderr')\n"
                "sys.stderr.buffer.flush()\n"
                "if mode=='timeout': time.sleep(30)\n"
                "sys.exit(9 if mode=='fail' else 0)\n",
                encoding="utf-8",
            )
            env = dict(os.environ, HAIRGPU_TEST_NATIVE_HELPER=str(helper),
                       HAIRGPU_TEST_NATIVE_PYTHON=sys.executable,
                       HAIRGPU_TEST_NATIVE_CHILD=str(child),
                       HAIRGPU_TEST_NATIVE_ROOT=str(root / "evidence"))
            script = r"""
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
. $env:HAIRGPU_TEST_NATIVE_HELPER
foreach ($mode in @('ok','fail','timeout','missing')) {
    $exe = $env:HAIRGPU_TEST_NATIVE_PYTHON
    $timeout = 10
    if ($mode -eq 'timeout') { $timeout = 1 }
    if ($mode -eq 'missing') { $exe = 'missing-hairgpu-native-fixture.exe' }
    $caught = $false
    try {
        $r = Invoke-HairSystemNativeProcess -FilePath $exe -Label $mode -EvidenceRoot $env:HAIRGPU_TEST_NATIVE_ROOT -TimeoutSeconds $timeout -Arguments @(
            $env:HAIRGPU_TEST_NATIVE_CHILD, $mode, 'space here', 'quote"here', 'ends\', '')
        if ($r.exitCode -ne 0) { throw 'wrong success result' }
    }
    catch {
        if ($mode -eq 'ok') { throw }
        $caught = $true
        if ($mode -eq 'fail' -and $_.Exception.Message -notmatch 'ExitCode=9') { throw }
    }
    if ($mode -ne 'ok' -and -not $caught) { throw "Invalid success: $mode" }
}
"""
            encoded = base64.b64encode(script.encode("utf-16-le")).decode("ascii")
            cp = subprocess.run(
                ["powershell.exe", "-NoProfile", "-NonInteractive", "-EncodedCommand", encoded],
                env=env, capture_output=True, text=True, errors="replace", timeout=75,
            )
            self.assertEqual(cp.returncode, 0, cp.stdout + cp.stderr)
            records = {}
            for path in (root / "evidence").glob("*/process.json"):
                item = json.loads(path.read_text(encoding="utf-8"))
                records[item["label"]] = item
            self.assertEqual(set(records), {"ok", "fail", "timeout", "missing"})
            for mode in ("ok", "fail"):
                item = records[mode]
                self.assertEqual(item["status"], "PASS" if mode == "ok" else "FAIL")
                self.assertEqual(item["exitCode"], 0 if mode == "ok" else 9)
                self.assertEqual(json.loads(Path(item["stdout"]).read_bytes()),
                                 ["space here", 'quote"here', "ends\\", ""])
                self.assertEqual(Path(item["stderr"]).read_bytes(), b"warning on stderr")
            self.assertTrue(records["timeout"]["timedOut"])
            self.assertEqual(records["timeout"]["status"], "FAIL")
            self.assertEqual(records["missing"]["status"], "FAIL")
            self.assertIsNone(records["missing"]["exitCode"])

    def test_idle_admission_precedes_actual_measurements(self) -> None:
        source = (ORCHESTRATOR.parent / "Run_Thesis_B0_P_Formal_7032_FIXED.ps1").read_text(encoding="utf-8")
        self.assertIn('Assert-IdleMeasurementHost -Label "qualification"\n    Invoke-FormalStage -Stage "Qualification"', source)
        self.assertIn('Assert-IdleMeasurementHost -Label "formal"\nInvoke-FormalStage -Stage "Pilot"', source)
        self.assertIn("medianLimitPercent = 5; peakLimitPercent = 20", source)
        self.assertIn("formalEvidence = $false", source)

    def test_orchestrator_does_not_generate_another_dynamic_powershell_program(self) -> None:
        self.assertNotIn('[ScriptBlock]::Create', self.source)
        self.assertNotIn('$DriverScript', self.source)
        self.assertNotIn('$FullDriverSource', self.source)
        self.assertNotIn('[IO.File]::WriteAllText(\n        $Driver', self.source)


if __name__ == "__main__":
    unittest.main()
