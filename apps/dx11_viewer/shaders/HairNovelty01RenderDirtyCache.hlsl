// HairNovelty01RenderDirtyCache.hlsl
// Persistent render-position cache consumer for SG-APT RenderDirtyRange.
// Shader Model 5.0 / DirectX 11.

struct RenderDirtyRange
{
    uint strandIndex;
    uint pointBegin;
    uint pointEnd;
    uint flags;
};

cbuffer Novelty01RenderCacheConstants : register(b0)
{
    uint gGuideCount;
    uint gFollowerCount;
    uint gParticlesPerStrand;
    uint gTotalPointCount;
    uint gSparseFollowerDispatch;
    uint3 gRenderCachePadding;
};

StructuredBuffer<float4> N01RenderSourcePositions : register(t0);
StructuredBuffer<RenderDirtyRange> N01RenderDirtyRanges : register(t1);
RWStructuredBuffer<float4> N01PersistentRenderPositions : register(u0);

[numthreads(256, 1, 1)]
void N01CopyGuideRenderCacheCS(uint3 dispatchThreadId : SV_DispatchThreadID)
{
    const uint pointIndex = dispatchThreadId.x;
    const uint guidePointCount = gGuideCount * gParticlesPerStrand;
    if (pointIndex >= guidePointCount || pointIndex >= gTotalPointCount)
    {
        return;
    }
    N01PersistentRenderPositions[pointIndex] =
        N01RenderSourcePositions[pointIndex];
}

[numthreads(256, 1, 1)]
void N01CopyFollowerRenderCacheCS(
    uint3 dispatchThreadId : SV_DispatchThreadID)
{
    // One thread per follower; copy only its inclusive dirty interval.
    // The flattened route remains the comparison control.
    if (gSparseFollowerDispatch != 0u)
    {
        const uint sparseFollower = dispatchThreadId.x;
        if (sparseFollower >= gFollowerCount || gParticlesPerStrand == 0u)
            return;
        const RenderDirtyRange sparseRange = N01RenderDirtyRanges[sparseFollower];
        const uint sparseStrand = gGuideCount + sparseFollower;
        if (sparseRange.strandIndex != sparseStrand ||
            sparseRange.pointBegin >= gParticlesPerStrand ||
            sparseRange.pointEnd < sparseRange.pointBegin)
            return;
        const uint last = min(sparseRange.pointEnd, gParticlesPerStrand - 1u);
        [loop]
        for (uint local = sparseRange.pointBegin; local <= last; ++local)
        {
            const uint dst = sparseStrand * gParticlesPerStrand + local;
            if (dst < gTotalPointCount)
                N01PersistentRenderPositions[dst] = N01RenderSourcePositions[dst];
        }
        return;
    }

    const uint totalFollowerPointCount =
        gFollowerCount * gParticlesPerStrand;
    const uint linearPointIndex = dispatchThreadId.x;
    if (linearPointIndex >= totalFollowerPointCount ||
        gParticlesPerStrand == 0u)
    {
        return;
    }

    const uint followerIndex =
        linearPointIndex / gParticlesPerStrand;
    const uint localPointIndex =
        linearPointIndex -
        followerIndex * gParticlesPerStrand;

    const RenderDirtyRange range = N01RenderDirtyRanges[followerIndex];
    const uint expectedStrandIndex = gGuideCount + followerIndex;
    if (range.strandIndex != expectedStrandIndex ||
        range.pointBegin == 0xffffffffu ||
        range.pointEnd < range.pointBegin ||
        localPointIndex < range.pointBegin ||
        localPointIndex > range.pointEnd)
    {
        return;
    }

    const uint pointIndex =
        expectedStrandIndex * gParticlesPerStrand + localPointIndex;
    if (pointIndex >= gTotalPointCount)
    {
        return;
    }

    N01PersistentRenderPositions[pointIndex] =
        N01RenderSourcePositions[pointIndex];
}
