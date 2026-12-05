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
        guard = body.split("const bool cachedCertificateCurrent =", 1)[1].split("uint4 cachedFlags", 1)[0]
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
