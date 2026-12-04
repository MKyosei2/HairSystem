from __future__ import annotations

import importlib.util
import sys
import tempfile
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def load_module(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"Cannot load module: {path}")
    module = importlib.util.module_from_spec(spec)
    sys.modules[name] = module
    spec.loader.exec_module(module)
    return module


class Novelty01RuntimeContractTests(unittest.TestCase):
    def test_formal_100k_render_dispatch_is_within_d3d11_limit(self) -> None:
        follower_count = 4000 * 24
        threads_per_group = 256
        groups = (
            follower_count + threads_per_group - 1
        ) // threads_per_group
        self.assertEqual(groups, 375)
        self.assertLessEqual(groups, 65535)

        consumer = (
            ROOT
            / "apps/dx11_viewer/src/GpuHairViewer_parts/18_novelty01_render_dirty_range_consumer.inl"
        ).read_text(encoding="utf-8")
        shader = (
            ROOT / "apps/dx11_viewer/shaders/HairNovelty01RenderDirtyCache.hlsl"
        ).read_text(encoding="utf-8")
        self.assertIn("N01DispatchGroups(m_asset.followerStrandCount, 256u)", consumer)
        self.assertIn("D3D11_CS_DISPATCH_MAX_THREAD_GROUPS_PER_DIMENSION", consumer)
        self.assertIn("const uint followerIndex = dispatchThreadId.x;", shader)
        self.assertNotIn("const uint followerIndex = groupId.x;", shader)

    def test_readiness_fails_closed_on_sgapt_invariants(self) -> None:
        readiness = (
            ROOT / "tools/final_stage/hairgpu_novelty01_readiness_smoke.py"
        ).read_text(encoding="utf-8")
        for counter_index in (35, 36, 37, 38, 47, 48, 49, 58, 59, 60, 62, 63):
            self.assertIn(f"{counter_index}:", readiness)
        for marker in (
            "payloadActiveMax",
            "payloadOverflowMax",
            "renderRegeneratedVerticesMax",
            "groundTruthSamplesMax",
            "fullCpuGroupUploadCount",
            "sameFrameReadbackCount",
        ):
            self.assertIn(marker, readiness)

    def test_formal_telemetry_output_is_configured_before_shutdown(self) -> None:
        consumer = (
            ROOT
            / "apps/dx11_viewer/src/GpuHairViewer_parts/18_novelty01_render_dirty_range_consumer.inl"
        ).read_text(encoding="utf-8")
        for marker in (
            "ConfigureNovelty01FormalTelemetryOutput();",
            "HAIRGPU_N01_TELEMETRY_DIR",
            "HAIRGPU_TELEMETRY_DIR",
            "HAIRGPU_TELEMETRY_RUN_NAME",
        ):
            self.assertIn(marker, consumer)

    def test_render_cache_is_gpu_resident_and_has_no_cpu_readback(self) -> None:
        consumer = (
            ROOT
            / "apps/dx11_viewer/src/GpuHairViewer_parts/18_novelty01_render_dirty_range_consumer.inl"
        ).read_text(encoding="utf-8")
        for marker in (
            "D3D11_USAGE_STAGING",
            "D3D11_MAP_READ",
            "ReadBackCurrentParticlePositions",
            "Map(cache->renderPositions",
        ):
            self.assertNotIn(marker, consumer)
        for marker in (
            "CreateStructuredBuffer",
            "CSSetShaderResources",
            "CSSetUnorderedAccessViews",
            "Dispatch(",
        ):
            self.assertIn(marker, consumer)

    def test_readiness_runner_is_bounded_and_does_not_patch_sources(self) -> None:
        source = (
            ROOT / "tools/final_stage/Run_Novelty01_Readiness_Smoke.ps1"
        ).read_text(encoding="utf-8")
        self.assertIn(
            '$BranchAllowed = ($Branch -in @("Novelty01", "main")) -or $Branch.StartsWith("integration/novelty01-safe")',
            source,
        )
        self.assertIn("if (-not $BranchAllowed)", source)
        self.assertIn("--measurement-frames", source)
        self.assertIn('"600"', source)
        self.assertIn("--timeout-seconds", source)
        self.assertIn("NOVELTY01_READINESS_RESULT.json", source)
        self.assertIn("--require-fxc", source)
        self.assertIn("Direct formal runner self-test", source)
        self.assertIn("4f4c6210d7be40a0b5d522789d2684ade86d3de9", source)
        self.assertNotIn("$FormalAssetPatcher", source)
        self.assertNotIn("Apply/verify formal asset binding", source)
        self.assertNotIn("git push", source.lower())
        self.assertNotIn("git commit", source.lower())

    def test_render_checklist_matches_current_shader_and_consumer(self) -> None:
        module = load_module("n01_preflight_render_checklist", ROOT / "tools/final_stage/hairgpu_novelty01_preflight.py")
        header = (ROOT / "include/hairgpu/SegmentGroupAdaptivePayload.h").read_text(encoding="utf-8")
        consumer = (ROOT / "apps/dx11_viewer/src/GpuHairViewer_parts/18_novelty01_render_dirty_range_consumer.inl").read_text(encoding="utf-8")
        shader = (ROOT / "apps/dx11_viewer/shaders/HairNovelty01RenderDirtyCache.hlsl").read_text(encoding="utf-8")
        for marker in module.CHECKLIST["render_dirty_range"]:
            self.assertIn(marker, header + consumer + shader)

    def test_preflight_records_real_git_identity(self) -> None:
        module = load_module(
            "n01_preflight_runtime",
            ROOT / "tools/final_stage/hairgpu_novelty01_preflight.py",
        )
        self.assertEqual(
            module.SOURCE_BASELINE_COMMIT,
            "4f4c6210d7be40a0b5d522789d2684ade86d3de9",
        )
        source = (
            ROOT / "tools/final_stage/hairgpu_novelty01_preflight.py"
        ).read_text(encoding="utf-8")
        for marker in (
            "git_output",
            "merge-base",
            "sourceBaselineIsAncestor",
            "worktreeDirty",
            "--require-clean-git",
        ):
            self.assertIn(marker, source)
        self.assertNotIn('NOVELTY_SOURCE_COMMIT = "4ad791c6', source)



    def test_payload_owner_lifecycle_has_no_counter_alias_or_stale_list_dependency(
        self,
    ) -> None:
        lifecycle = (
            ROOT
            / "apps/dx11_viewer/src/GpuHairViewer_parts/17_novelty01_formal_evidence.inl"
        ).read_text(encoding="utf-8")
        shader = (
            ROOT
            / "apps/dx11_viewer/shaders/HairSegmentGroupAdaptivePayloadRuntime.hlsl"
        ).read_text(encoding="utf-8")

        pre_begin = lifecycle.index(
            "void GpuHairViewer::ExecuteNovelty01PreClassificationValidation()"
        )
        post_begin = lifecycle.index(
            "void GpuHairViewer::ExecuteNovelty01PostCompactionLifecycle()"
        )
        next_begin = lifecycle.index(
            "void GpuHairViewer::ExecuteNovelty01DirtyRangePropagation()"
        )
        pre_body = lifecycle[pre_begin:post_begin]
        post_body = lifecycle[post_begin:next_begin]

        self.assertNotIn("runtime.counters.srv.Get()", pre_body)
        self.assertNotIn("runtime.counters.srv.Get()", post_body)

        writer_begin = shader.index("void N01WritePayloadOwnersCS")
        writer_end = shader.index("void N01RetirePayloadOwnersCS")
        writer = shader[writer_begin:writer_end]

        self.assertIn(
            "const uint groupIndex = dispatchThreadId.x;",
            writer,
        )
        self.assertIn(
            "const uint targetPayloadIndex = extension.payloadIndex;",
            writer,
        )
        self.assertIn("const bool dynamicState", writer)
        self.assertIn("const bool payloadValid", writer)
        self.assertNotIn(
            "N01LifecycleCountersIn[N01_COUNTER_DYNAMIC]",
            writer,
        )
        self.assertNotIn("N01LifecycleDynamicList[", writer)

    def test_optional_payload_uses_stable_slots_and_checks_owner_before_write(
        self,
    ) -> None:
        shader = (
            ROOT
            / "apps/dx11_viewer/shaders/HairSegmentGroupAdaptivePayloadRuntime.hlsl"
        ).read_text(encoding="utf-8")

        runtime = (
            ROOT
            / "apps/dx11_viewer/src/GpuHairViewer_parts/16_segment_group_adaptive_payload_complete.inl"
        ).read_text(encoding="utf-8")

        remap_begin = shader.index("void N01RemapPayloadCS")
        remap_end = shader.index(
            "void N01ApplyStaticCS",
            remap_begin,
        )
        remap = shader[remap_begin:remap_end]

        self.assertIn(
            "const uint targetPayloadIndex = groupIndex;",
            remap,
        )
        self.assertNotIn(
            "? compactedIndex",
            remap,
        )
        self.assertIn(
            "N01OldPayloadOwnersForRemap[targetPayloadIndex]",
            remap,
        )
        self.assertIn(
            "if (!ownerFree && !ownerReusable && !sameActiveOwner)",
            remap,
        )
        self.assertIn(
            "N01_COUNTER_DUPLICATE_PAYLOAD_OWNER",
            remap,
        )
        self.assertLess(
            remap.index(
                "N01OldPayloadOwnersForRemap[targetPayloadIndex]"
            ),
            remap.index(
                "N01NewPayloads[targetPayloadIndex] = payload;"
            ),
        )

        helper_begin = shader.index(
            "uint N01DynamicPayloadIndex"
        )
        helper_end = shader.index(
            "bool N01GuideRangeValid",
            helper_begin,
        )
        helper = shader[helper_begin:helper_end]

        self.assertIn(
            "return groupIndex;",
            helper,
        )
        self.assertNotIn(
            "? compactedIndex",
            helper,
        )

        bind_begin = runtime.index(
            "const auto bindMode2 ="
        )
        bind_end = runtime.index(
            "updateConstants(0u, 0u, 0u);",
            bind_begin,
        )
        binding = runtime[bind_begin:bind_end]

        self.assertIn(
            "ID3D11ShaderResourceView* srvs[12]",
            binding,
        )
        self.assertIn(
            "runtime.payloadOwners[oldPayloadIndex].srv.Get()",
            binding,
        )
        self.assertIn(
            "CSSetShaderResources(0u, 12u, srvs)",
            binding,
        )


    def test_python_readiness_accepts_safe_integration_branches(
        self,
    ) -> None:
        readiness = (
            ROOT
            / "tools/final_stage/hairgpu_novelty01_readiness_smoke.py"
        ).read_text(encoding="utf-8")

        self.assertIn(
            'allowed_branch_prefixes = ("integration/novelty01-safe-",)',
            readiness,
        )
        self.assertIn(
            "branch.startswith(allowed_branch_prefixes)",
            readiness,
        )


    def test_repair_and_invalid_payload_retirement_is_not_a_descriptor_violation(
        self,
    ) -> None:
        shader = (
            ROOT
            / "apps/dx11_viewer/shaders/"
            / "HairSegmentGroupAdaptivePayloadRuntime.hlsl"
        ).read_text(encoding="utf-8")

        begin = shader.index(
            "void N01ValidatePayloadOwnersCS"
        )
        end = shader.index(
            "void N01WritePayloadOwnersCS",
            begin,
        )
        lifecycle = shader[begin:end]

        self.assertIn(
            "const bool expectedLifecycleRetirement",
            lifecycle,
        )
        self.assertIn(
            "core.state == N01_STATE_REPAIR",
            lifecycle,
        )
        self.assertIn(
            "core.state == N01_STATE_INVALID",
            lifecycle,
        )
        self.assertIn(
            "extension.lastPayloadRetireFrame = gFrameIndex;",
            lifecycle,
        )
        self.assertIn(
            """if (!expectedLifecycleRetirement)
            {
                N01LifecycleCounter(
                    N01_COUNTER_DESCRIPTOR_VIOLATION,
                    1u);
            }""",
            lifecycle,
        )



    def test_paired_seed_uncertainty_does_not_count_frames_or_duplicate_seeds(self):
        report = load_module("sgapt_thesis_report_test", ROOT / "tools/final_stage/hairgpu_thesis_report.py")
        rows = [{"seed": 1, "eligible": True, "delta": -2.0},
                {"seed": 1, "eligible": True, "delta": -4.0},
                {"seed": 2, "eligible": True, "delta": 1.0},
                {"seed": 3, "eligible": False, "delta": 100.0}]
        result = report.paired_seed_bootstrap(rows, "delta")
        self.assertEqual(result["independentSeedCount"], 2)
        self.assertEqual(result["meanDelta"], -1.0)
        self.assertIsNone(result["bootstrap95"])
        rows = [{"seed": i, "eligible": True, "delta": -2.0} for i in range(5)]
        self.assertEqual(report.paired_seed_bootstrap(rows, "delta")["bootstrap95"], [-2.0, -2.0])

    def test_mechanism_report_deduplicates_readbacks_and_rejects_incomplete_reference(self):
        report = load_module("sgapt_thesis_mechanism_test", ROOT / "tools/final_stage/hairgpu_thesis_report.py")
        with tempfile.TemporaryDirectory() as temp:
            case = Path(temp)
            (case / "test_novelty01_summary.json").write_text(json.dumps({
                "reference_complete": False, "position_rmse_mm": 0.0,
                "reference_scheduled": 2, "reference_resolved": 1}), encoding="utf-8")
            (case / "test_novelty01.csv").write_text(
                "used_full_dynamic,fallback_reason_mask,counter_source_valid,source_frame\n"
                "0,0,1,1\n1,32,1,1\n1,4,0,2\n", encoding="utf-8")
            evidence = report.mechanism_evidence(case)
            self.assertEqual(evidence["uniqueCounterSourceFrames"], 1)
            self.assertEqual(evidence["fallbackReasonFrameCounts"]["payload_overflow"], 1)
            self.assertEqual(evidence["fullDynamicFrameCount"], 2)
            self.assertIsNone(evidence["referencePositionRmseMm"])


if __name__ == "__main__":
    unittest.main()
