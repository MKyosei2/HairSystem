from __future__ import annotations

"""HairSystem Novelty01 formal matrix policy shim for thesis revision 70.30.

The 70.29 matrix remains the implementation owner for case construction,
B0/P counterbalancing, deterministic inputs, telemetry, frozen-asset checks and
execution. 70.30 changes only evidence policy:

* use the 90-run/no-Smoke formal contract;
* performance/thermal/hardware threshold misses are outcomes, not execution
  failures;
* determinism mismatches are preserved as outcomes;
* NaN/Inf, crash/runtime failure, input mismatch and corrupted/incomplete
  evidence remain fail-closed through the unchanged 70.29 integrity validator.

Important import detail:
``hairgpu_final_run`` is a compatibility package which re-exports functions from
its sibling ``hairgpu_final_run.py`` implementation module. ``execute_case``
therefore resolves globals from that hidden implementation module, not from the
facade module. Any validation-policy override must patch the exact module globals
owned by ``execute_case``. Merely assigning ``hairgpu_final_run.validate_outputs``
on the facade does not affect the production execution path.
"""

import copy
import os
import json
import math
import subprocess
import tempfile
import sys
from pathlib import Path
from typing import Any, Mapping

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

import hairgpu_final_run as final_run  # type: ignore
import hairgpu_novelty01_matrix as legacy  # type: ignore

FORMAL_REVISION = "70.30"
SAMPLING_POLICY = "paired-thesis-90-v1"
FATAL_POLICY = "nan-inf-crash-input-mismatch-corruption-v1"
CONTRACT_RELATIVE = Path("docs/experiments/NOVELTY01_FORMAL_CONTRACT_7030.json")

# Only measured thermal/clock *outcomes* are non-fatal. Hardware identity,
# power-plan/AC requirements, missing telemetry, malformed stability windows and
# other environment/integrity failures remain fatal. An unavailable observation
# (None/NaN/Inf) is never demoted.
NON_FATAL_HARDWARE_OUTCOME_CODES = frozenset(
    {
        "E_HARDWARE_GPU_TEMPERATURE",
        "E_HARDWARE_GPU_TEMPERATURE_SPREAD",
        "E_HARDWARE_GPU_CLOCK_DROP",
        "E_HARDWARE_GPU_TEMPERATURE_ENDPOINT",
    }
)


def _demote_nonfatal_outcomes(validation: Mapping[str, Any]) -> dict[str, Any]:
    """Native classification; the old runner still owns case execution and binding."""
    native = SCRIPT_DIR.parents[1] / "bin/Release/HairSystemExperiment/HairSystemExperiment.exe"
    if not native.is_file():
        raise RuntimeError("Build HairSystemExperiment Release x64 before legacy formal execution")
    # Strict JSON has no NaN or Inf. Preserve these as non-numeric text so they
    # cannot be misclassified as a measured thermal outcome.
    def safe(value):
        if isinstance(value, float) and not math.isfinite(value):
            return str(value)
        if isinstance(value, Mapping):
            return {k: safe(v) for k, v in value.items()}
        if isinstance(value, (list, tuple)):
            return [safe(v) for v in value]
        return value
    with tempfile.TemporaryDirectory(prefix="hairgpu-outcome-") as temp:
        source = Path(temp) / "validation.json"
        source.write_text(json.dumps(safe(validation), ensure_ascii=False, allow_nan=False), encoding="utf-8")
        result = subprocess.check_output([str(native), "--formal-outcome-policy", str(source), FORMAL_REVISION], encoding="utf-8")
    return json.loads(result)


# ``final_run`` can be the compatibility facade. The production ``execute_case``
# function was defined in a hidden implementation module, so patch the module
# dictionary that actually owns execute_case.__globals__. This removes the
# facade/implementation split which previously let Soak re-enter the strict
# 70.29 hardware validator and abort on a non-fatal thermal observation.
_RUNTIME_GLOBALS = legacy.final_run.execute_case.__globals__
_original_validate_outputs = _RUNTIME_GLOBALS.get("validate_outputs")
if not callable(_original_validate_outputs):
    raise RuntimeError(
        "70.30 could not resolve the production validate_outputs binding used by execute_case"
    )


def _validate_outputs_7030(*args: Any, **kwargs: Any) -> dict[str, Any]:
    validation = _original_validate_outputs(*args, **kwargs)
    return _demote_nonfatal_outcomes(validation)


# Patch every public alias for consistency, but the execute_case globals binding
# below is the authoritative fix and is verified fail-closed immediately.
_RUNTIME_GLOBALS["validate_outputs"] = _validate_outputs_7030
legacy.final_run.validate_outputs = _validate_outputs_7030
final_run.validate_outputs = _validate_outputs_7030

if legacy.final_run.execute_case.__globals__.get("validate_outputs") is not _validate_outputs_7030:
    raise RuntimeError(
        "70.30 validation policy is not bound to the production execute_case path"
    )


_original_build_matrix_summary = legacy.build_matrix_summary


def _build_matrix_summary_7030(*args: Any, **kwargs: Any) -> dict[str, Any]:
    payload = _original_build_matrix_summary(*args, **kwargs)

    # Determinism is an experimental outcome in 70.30. Preserve the observed
    # mismatches explicitly, but do not classify them as an integrity failure.
    determinism = list(payload.get("determinismIssues", []) or [])
    payload["determinismOutcomeIssues"] = determinism
    payload["determinismIssues"] = []
    payload["formalRevision"] = FORMAL_REVISION
    payload["samplingPolicy"] = SAMPLING_POLICY
    payload["fatalIssuePolicy"] = FATAL_POLICY

    rows = payload.get("results", [])
    payload["passed"] = (
        payload.get("aborted") is not True
        and isinstance(rows, list)
        and all(isinstance(row, Mapping) and row.get("ok") is True for row in rows)
        and not payload.get("scenarioInputParityIssues")
        and not payload.get("seedVariationIssues")
    )
    return payload


legacy.FORMAL_CONTRACT_RELATIVE = CONTRACT_RELATIVE
legacy.build_matrix_summary = _build_matrix_summary_7030



# One revision dispatcher replaces the 70.31/70.32 Python Win32 implementations.
# Process creation and the remaining legacy resource sampler stay with final_run.
_original_run_process = _RUNTIME_GLOBALS["run_process"]

def _is_formal_viewer_command(command):
    return bool(command) and Path(str(command[0])).name.lower() == "hairsystem.exe" and any(
        str(a).strip().lower() == "--formal-run" for a in command[1:])

def _guard_result_return_code(native, evidence):
    if int(native) != 0:
        return int(native)
    if not isinstance(evidence, Mapping) or evidence.get("status") != "PASS" or evidence.get("violations") != []:
        return 96
    return 0

def _run_process_guarded(command, cwd, environment, timeout_seconds, on_started=None):
    if not _is_formal_viewer_command(command):
        return _original_run_process(command, cwd, environment, timeout_seconds, on_started=on_started)
    revision = FORMAL_REVISION
    target = Path(environment.get("HAIRGPU_N01_TELEMETRY_DIR") or cwd).resolve() / (
        "formal_window_guard_" + revision.replace(".", "") + ".json")
    target.parent.mkdir(parents=True, exist_ok=True)
    if target.exists():
        raise RuntimeError("Refusing to overwrite formal window guard evidence")
    exe = SCRIPT_DIR.parents[1] / "bin/Release/HairSystemExperiment/HairSystemExperiment.exe"
    if not exe.is_file():
        raise RuntimeError("Native window guard executable missing")
    monitor = None
    errors = []
    def started(process):
        nonlocal monitor
        try:
            monitor = subprocess.Popen([str(exe), "--monitor-formal-window", str(process.pid),
                                        str(Path(command[0]).resolve()), str(target), revision],
                                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        except OSError as exc:
            errors.append(str(exc))
        if on_started is not None:
            on_started(process)
    try:
        native, stdout, stderr, timed_out = _original_run_process(
            command, cwd, environment, timeout_seconds, on_started=started)
    finally:
        if monitor is not None:
            try:
                if monitor.wait(timeout=10) != 0:
                    errors.append("Native monitor exited unsuccessfully")
            except subprocess.TimeoutExpired:
                monitor.kill()
                monitor.wait()
                errors.append("Native monitor failed to finish")
    evidence = None
    try:
        evidence = json.loads(target.read_text(encoding="utf-8"))
        expected_guard = "fixed-client-window-guard-v2" if revision == "70.32" else "fixed-client-window-guard-v1"
        if (not isinstance(evidence, dict) or evidence.get("formalRevision") != revision
                or evidence.get("guardRevision") != expected_guard
                or evidence.get("viewerExitCode") != (int(native) & 0xffffffff)
                or evidence.get("viewerExit92RemainsFatal") is not True
                or evidence.get("autoRecoveryAfterActualResize") is not False):
            errors.append("Native guard evidence identity mismatch")
    except (OSError, ValueError) as exc:
        errors.append(str(exc))
    if errors:
        # Do not replace a malformed/failed native record with a synthetic PASS.
        if not target.exists():
            with target.open("x", encoding="utf-8") as stream:
                json.dump({"formalRevision": revision,
                           "guardRevision": "fixed-client-window-guard-v2" if revision == "70.32" else "fixed-client-window-guard-v1",
                           "status": "FAIL", "failureReason": "; ".join(errors), "violations": [],
                           "viewerExitCode": int(native), "viewerExit92RemainsFatal": True,
                           "autoRecoveryAfterActualResize": False,
                           "normalShutdownWindowGraceSeconds": 2 if revision == "70.32" else 0}, stream)
        evidence = None
    guarded = _guard_result_return_code(native, evidence)
    if guarded != native or errors:
        stderr += "\nNative formal window guard: " + ("; ".join(errors) or "failed closed") + "\n"
    return guarded, stdout, stderr, timed_out

def _build_guarded_matrix_summary(*args, **kwargs):
    payload = _build_matrix_summary_7030(*args, **kwargs)
    payload["formalWindowGuardRevision"] = "fixed-client-window-guard-v2" if FORMAL_REVISION == "70.32" else "fixed-client-window-guard-v1"
    payload["viewerExit92RemainsFatal"] = True
    return payload

def configure_revision(revision):
    global FORMAL_REVISION, CONTRACT_RELATIVE
    if revision not in ("70.30", "70.31", "70.32"):
        raise ValueError("Unsupported formal revision")
    FORMAL_REVISION = revision
    CONTRACT_RELATIVE = Path("docs/experiments/NOVELTY01_FORMAL_CONTRACT_" + revision.replace(".", "") + ".json")
    legacy.FORMAL_CONTRACT_RELATIVE = CONTRACT_RELATIVE
    proc = _original_run_process if revision == "70.30" else _run_process_guarded
    _RUNTIME_GLOBALS["run_process"] = proc
    final_run.run_process = proc
    legacy.final_run.run_process = proc
    legacy.build_matrix_summary = _build_matrix_summary_7030 if revision == "70.30" else _build_guarded_matrix_summary
    if _RUNTIME_GLOBALS.get("run_process") is not proc or _RUNTIME_GLOBALS.get("validate_outputs") is not _validate_outputs_7030:
        raise RuntimeError("Formal production binding mismatch")

if __name__ == "__main__":
    configure_revision(os.environ.get("HAIRGPU_FORMAL_REVISION", ""))
    raise SystemExit(legacy.main())
