"""SS source-contract regressions; execution evidence requires a real GPU."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
SHADER = (ROOT / "apps/dx11_viewer/shaders/HairSegmentGroupAdaptivePayloadRuntime.hlsl").read_text(encoding="utf-8")
HOST = (ROOT / "apps/dx11_viewer/src/GpuHairViewer_parts/16_segment_group_adaptive_payload_complete.inl").read_text(encoding="utf-8")


def section(begin, end):
    return SHADER.split("void " + begin + "(", 1)[1].split("void " + end + "(", 1)[0]


class SSCorrectness(unittest.TestCase):
    def test_cached_reuse_requires_current_certificate(self):
        body = section("N01DescribeClassifyCS", "N01FinalizeBlocksCS")
        guard = body.split("const bool shortcutEligible =", 1)[1].split("uint4 cachedFlags", 1)[0]
        for field in ("rootTransformVersion", "topologyVersion", "forceVersion",
                      "colliderVersion", "editVersion", "dependencyVersion"):
            self.assertIn("extension." + field, guard)
        for check in ("cache.valid != 0u", "cache.sourceFrame <= gFrameIndex",
                      "gFrameIndex - cache.sourceFrame <= gDescriptorMaximumAge",
                      "extension.lastValidatedFrame <= gFrameIndex",
                      "N01Finite3(cache.rootLocalEnd)", "N01Finite3(cache.previousRootLocalEnd)",
                      "cachedCertificateCurrent)", "(gRuntimeFlags & (1u << 7u)) == 0u"):
            self.assertIn(check, guard)
        self.assertIn("N01Finite3(previousStart)", body)

    def test_work_is_dispatched_only_for_compacted_lists(self):
        for name, offset in (("remapPayloadCS",0),("applyStaticCS",12),
                             ("repairCS",24),("velocityRecoveryCS",0),("shadowValidateCS",12)):
            self.assertIn(f"dispatchCompacted(runtime.{name}.Get(), {offset}u)", HOST)
        self.assertIn("dispatch(shader, runtime.groupCount, 64u)", HOST)
        self.assertIn("ExecuteNovelty01BuildGuideDirtyRanges();", HOST)
        self.assertEqual(HOST.count("ExecuteNovelty01DirtyRangePropagation();"), 1)
        lifecycle = (ROOT / "apps/dx11_viewer/src/GpuHairViewer_parts/17_novelty01_formal_evidence.inl").read_text(encoding="utf-8")
        guide_only = lifecycle.split("void GpuHairViewer::ExecuteNovelty01BuildGuideDirtyRanges(",1)[1].split("void GpuHairViewer::ExecuteNovelty01DirtyRangePropagation()",1)[0]
        self.assertNotIn("propagateFollowerRenderRangesCS", guide_only)
        self.assertIn("buildGuideDirtyRangesCS", guide_only)

    def test_cpu_readback_lists_are_debug_only(self):
        self.assertIn("const bool needDebugLists = !IsExperimentModeEnabled()", HOST)
        self.assertIn("slot.debugListsIssued = needDebugLists", HOST)
        self.assertIn("if (slot.debugListsIssued)", HOST)
        self.assertNotIn("runtime.activeFollowers", HOST)
        self.assertIn("get(hairgpu::novelty01::Counter_DirtyFollowers)", HOST)
        self.assertIn("if (formalResult != S_OK)", HOST)

    def test_fused_block_and_guide_reduction(self):
        block = section("N01BuildBlocksCS","N01InvalidateBlocksCS")
        self.assertIn("N01InvalidateBlock(block)",block)
        self.assertNotIn("dispatch(runtime.invalidateBlocksCS.Get()",HOST)
        reduction = section("N01ReduceGuideDirtyRangesCS","N01PropagateFollowerRenderRangesCS")
        self.assertIn("GroupMemoryBarrierWithGroupSync()",reduction)
        self.assertIn("N01GuideGroupChanged(core)",reduction)
        self.assertIn("N01GuideRangesOut[guide] = range",reduction)
        self.assertIn("gPassKind == 1u",reduction)
        self.assertIn("strand.pointCount == particlesPerStrand",HOST)

    def test_payload_owner_publication_and_arm_allocations(self):
        owner = section("N01WritePayloadOwnersCS","N01RetirePayloadOwnersCS")
        self.assertIn("N01LifecycleDynamicList[rank]",owner)
        self.assertIn("min(N01LifecycleCounters[N01_COUNTER_DYNAMIC], gGroupCount)",owner)
        self.assertIn("runtime->formalGroundTruthEnabled || runtime->sameFollowerReference",HOST)
        self.assertIn("writeBuffer(\"guideRootFrames\"",HOST)
        body = section("N01DescribeClassifyCS","N01FinalizeBlocksCS")
        self.assertIn("sqrt(max((1.0f - directionCosine) * 0.5f, 0.0f))",body)

    def test_root_frames_and_stable_parallel_scan(self):
        root = SHADER.split("void N01BuildRootFramesCS(",1)[1]
        self.assertIn("N01BuildFrame(a, b, c",root)
        self.assertIn("guide * 8u + previous * 4u",root)
        self.assertEqual(HOST.count("BuildNovelty01RootFrames();"),2)
        self.assertIn("runtime.guideRootFrames.srv.Get()",HOST)
        scan = section("N01ScanBlocksCS","N01ScatterListsCS")
        self.assertIn("N01ScanValues[lane] - subtotal",scan)
        self.assertIn("if (lane != 255u) return",scan)
        self.assertIn("GroupMemoryBarrierWithGroupSync()",scan)

    def test_cache_rebuild_and_expiration(self):
        classify = section("N01DescribeClassifyCS", "N01FinalizeBlocksCS")
        guard = classify.split("const bool cacheValid =", 1)[1].split("const bool stablePreconditions", 1)[0]
        self.assertIn("gFrameIndex - cache.sourceFrame <= gDescriptorMaximumAge", guard)
        update = section("N01UpdateCacheCS", "N01ShadowValidateCS")
        self.assertIn("cache.topologyVersion = gTopologyVersion", update.split("cache.previousRootLocalEnd =", 1)[-1])
        self.assertIn("cache.valid = N01Finite3(cache.rootLocalEnd)", update)
        self.assertIn("core.flags &= ~N01_CORE_CACHE_VALID", update)

    def test_shadow_validation_fails_closed(self):
        body = section("N01ShadowValidateCS", "N01ClearDynamicGuideLambdasCS")
        self.assertIn("!(shadowErrorMm <= gShadowErrorThresholdMm)", body)
        self.assertIn("!N01Finite3(predicted)", body)

    def test_baseline_fallback_marks_follower_dirty(self):
        body = SHADER.split("bool N01GuideGroupChanged(",1)[1].split("void N01BuildGuideDirtyRangesCS(",1)[0]
        self.assertIn("(core.flags & N01_CORE_BASELINE_FALLBACK) != 0u", body)

    def test_compacted_indices_checked_before_core_reads(self):
        import re
        for m in re.finditer(r"const uint groupIndex = N01(?:Dynamic|Static|Repair)ListIn\[compactedIndex\];", SHADER):
            self.assertIn("if (groupIndex >= gGroupCount)", SHADER[m.end():m.end()+100])
        self.assertIn("core.childGroupIndex >= gGroupCount", SHADER)
        self.assertIn("index >= min(count, gSdfValueCount)", SHADER)

    def test_static_boundary_drift_invalidates_certificate(self):
        body = section("N01UpdateCacheCS", "N01ShadowValidateCS")
        guard = body.split("const float boundaryDriftMm", 1)[1].split("if (core.state == N01_STATE_INVALID)", 1)[0]
        self.assertIn("boundaryDriftMm <= gStaticPositionThresholdMm", guard)
        self.assertIn("cache.valid = 0u", guard)
        self.assertIn("core.dirtyFlags |= N01_DIRTY_WATCHDOG", guard)

    def test_nonoptional_static_slots_are_retained(self):
        body = section("N01ApplyTransitionsFinalFlagsCS", "N01ScanLocalCS")
        self.assertIn("if (N01FeatureEnabled(N01_FEATURE_OPTIONAL_PAYLOAD))", body)

    def test_repair_dispatches_are_colored(self):
        body = section("N01RepairCS", "N01UpdateCacheCS")
        self.assertIn("(core.localGroupIndex & 1u) != (gSolverPhase & 1u)", body)
        self.assertIn("repairPhase < 2u", HOST)
        self.assertIn("updateConstants(0u, 0u, repairPhase)", HOST)

    def test_post_remap_guard_before_physics(self):
        begin = HOST.index("        ExecuteNovelty01PostCompactionLifecycle();")
        end = HOST.index("const auto bindMode4", begin)
        guard = HOST[begin:end]
        for check in ("Counter_Fallback", "Counter_PayloadOverflow",
                      "Counter_DuplicatePayloadOwner", "Counter_PayloadOwnerMismatch",
                      "Counter_PayloadVersionMismatch", "Counter_InvalidPayloadIndex",
                      "Counter_DispatchMismatch", "StepFullDynamic(dt)", "return;"):
            self.assertIn(check, guard)
        self.assertIn("runtime.capacityGuardMs =", guard)
        self.assertIn("runtime.preSolveDynamicCount > runtime.payloadCapacity", guard)
        self.assertIn("Counter_Invalid", guard)
        self.assertEqual(HOST.count("Map(runtime.capacityGuardStaging.Get()"), 1)
        self.assertIn("min(dynamicCount, gGroupCount)", section("N01RemapPayloadCS", "N01ApplyStaticCS"))
        self.assertIn("runtime.strictCapacityAdmission && runtime.faultKind == 0u", guard)

    def test_migration_counters_have_single_binding(self):
        body = SHADER.split("void N01MigrateCoreBuffersCS(",1)[1].split("#endif // mode 10",1)[0]
        self.assertNotIn("N01ArgumentCounters[",body)
        self.assertIn("N01ArgumentCountersOut[N01_COUNTER_DYNAMIC]",body)
        self.assertIn("groupIndex < gGroupCount",body)

    def test_static_transform_survives_application(self):
        body = section("N01ApplyStaticCS","N01RepairCS")
        self.assertNotIn("extension.rootTransformVersion != gRootTransformVersion",body)
        self.assertIn("core.dirtyFlags = 0u",body)

    def test_candidate_totals_and_retirement_are_not_double_counted(self):
        body = section("N01DescribeClassifyCS","N01FinalizeBlocksCS")
        self.assertNotIn("N01CounterAdd(N01_COUNTER_CANDIDATE_",body)
        scan = section("N01ScanBlocksCS","N01ScatterListsCS")
        self.assertIn("N01Counters[N01_COUNTER_CANDIDATE_DYNAMIC] = running.x",scan)
        owner = section("N01WritePayloadOwnersCS","N01RetirePayloadOwnersCS")
        self.assertIn("if (retainedOwner || oldSlot.state == 3u",owner)
        retire = SHADER.split("void N01RetirePayloadOwnersCS(",1)[1].split("#endif // mode 7",1)[0]
        self.assertIn("extension.payloadGeneration == gPayloadGeneration",retire)
        self.assertNotIn("extension.payloadGeneration == owner.generation",retire)

    def test_fixed_slot_payload_persists_without_srv_uav_alias(self):
        self.assertIn("return UsesDensePayloadStorage() ? generation : 0u;", HOST)
        self.assertIn("runtime.UsesDensePayloadStorage() ? runtime.payloads[oldPayloadIndex].srv.Get() : nullptr", HOST)
        self.assertIn("runtime.PayloadStorageIndex(newPayloadIndex)", HOST)
        self.assertIn("runtime.PayloadStorageIndex(nextPayloadIndex)", HOST)
        body = section("N01RemapPayloadCS", "N01ApplyStaticCS")
        fixed = body.split("const uint targetPayloadIndex = groupIndex;", 1)[1]
        self.assertNotIn("N01OldPayloads[", fixed)
        self.assertIn("if (!oldPayloadValid)", fixed)
        self.assertIn("N01NewPayloads[targetPayloadIndex] = payload", fixed)
        self.assertIn("extension.payloadGeneration = gPayloadGeneration", fixed)
        dense = body.split("const uint targetPayloadIndex = groupIndex;", 1)[0]
        self.assertIn("N01OldPayloads[extension.payloadIndex]", dense)
        self.assertIn("N01NewPayloads[compactedIndex]", dense)

    def test_generation_reset_and_fixed_slot_ablation(self):
        self.assertGreaterEqual(HOST.count("runtime.zeroPayloadOwners.data(), 0u, 0u"), 2)
        self.assertIn("constants.payloadGeneration = nextPayloadIndex", HOST)
        remap = section("N01RemapPayloadCS", "N01ApplyStaticCS")
        self.assertIn("extension.payloadIndex == targetPayloadIndex", remap)
        self.assertIn("sameActiveOwner;", remap)
        retire = SHADER.split("void N01RetirePayloadOwnersCS(", 1)[1].split("#endif // mode 7", 1)[0]
        self.assertNotIn("N01LifecycleExtensionsOut[owner.groupIndex] = extension", retire)
        self.assertIn("!N01FeatureEnabled(N01_FEATURE_OPTIONAL_PAYLOAD)", retire)

    def test_watchdog_fused_without_dropping_full_coverage(self):
        body = section("N01UpdateCacheCS","N01ShadowValidateCS")
        self.assertIn("N01FeatureEnabled(N01_FEATURE_WATCHDOG)",body)
        self.assertIn("N01CounterAdd(N01_COUNTER_WATCHDOG, gGroupCount)",body)
        self.assertIn("lengthError > gLengthErrorThresholdRatio * 2.0f",body)
        self.assertIn("extension.minimumResidenceEndFrame = gFrameIndex + gMinimumResidenceFrames",body)
        self.assertNotIn("dispatch(runtime.watchdogCS.Get()",HOST)

    def test_owned_endpoint_fast_path_is_topology_guarded(self):
        body = SHADER.split("void N01ResolveSharedPointsCS(",1)[1].split("#endif // mode 6",1)[0]
        self.assertIn("core.endPointIndex != endpoint",body)
        self.assertIn("endpoint >= min(positionsCount, previousCount)",body)
        self.assertIn("if (!runtime.UsesOwnedEndpointResolve())",HOST)
        self.assertIn("static_cast<uint64_t>(strand.pointOffset)",HOST)
        self.assertIn("contiguousGuideGroups && faultKind == 0u",HOST)

    def test_boundary_write_and_follower_halo(self):
        shared = SHADER.split("void N01ResolveSharedPointsCS(", 1)[1].split("#endif // mode 6", 1)[0]
        self.assertIn("winner.targetPointIndex == core.endPointIndex", shared)
        follower = section("N01PropagateFollowerRenderRangesCS", "N01FinalizeGuideDirtyRangeCountersCS")
        self.assertIn("followerRange.guardBand = 2u", follower)

    def test_stale_follower_dependency_is_full_range(self):
        body = section("N01PropagateFollowerRenderRangesCS", "N01FinalizeGuideDirtyRangeCountersCS")
        self.assertIn("candidate.dependencyVersion != gDependencyVersion", body)
        self.assertIn("candidate.segmentBegin > candidate.segmentEnd", body)
        fallback = body.split("if (!dependencyValid || allUpdateReference || rangeRequiresFallback)", 1)[1].split("else", 1)[0]
        self.assertIn("followerRange.segmentBegin = 0u", fallback)
        self.assertIn("activeFlag.x = 1u", fallback)

    def test_reference_invalidity_precedes_metric_calculation(self):
        body = section("N01CompareGroundTruthCS", "N01VerifyInvariantsCS")
        self.assertLess(body.index("core.startPointIndex >= pointLimit"), body.index("N01ProposalPositions[core.startPointIndex]"))
        self.assertLess(body.index("!N01Finite3(truthStart)"), body.index("const float positionErrorMm"))
        self.assertIn("metric.squaredPositionErrorMm2 = -1.0f", body)
        self.assertIn("metric.followerPositionErrorMm = -1.0f", body)

    def test_invalid_metrics_do_not_enter_aggregate(self):
        start = HOST.index("metric.squaredPositionErrorMm2 < 0.0f")
        end = HOST.index("++runtime.formalAggregate.sampleCount", start)
        guard = HOST[start:end]
        for check in ("metric.maximumPositionErrorMm < 0.0f", "metric.segmentLengthErrorRatio",
                      "metric.boundaryErrorMm", "++runtime.groundTruthInvalidSamples",
                      "runtime.groundTruthInvalidFollowerSamples +=", "continue;"):
            self.assertIn(check, guard)


if __name__ == "__main__":
    unittest.main()
