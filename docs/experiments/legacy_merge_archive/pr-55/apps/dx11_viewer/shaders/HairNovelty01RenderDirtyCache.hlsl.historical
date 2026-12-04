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
    // One thread per follower, with work proportional to its dirty interval.
    const uint followerIndex = dispatchThreadId.x;
    if (followerIndex >= gFollowerCount || gParticlesPerStrand == 0u)
        return;

    const RenderDirtyRange range = N01RenderDirtyRanges[followerIndex];
    const uint expectedStrandIndex = gGuideCount + followerIndex;
    if (range.strandIndex != expectedStrandIndex ||
        range.pointBegin == 0xffffffffu ||
        range.pointEnd < range.pointBegin ||
        range.pointBegin >= gParticlesPerStrand)
        return;

    const uint pointEnd = min(range.pointEnd, gParticlesPerStrand - 1u);
    if (expectedStrandIndex >= gTotalPointCount / gParticlesPerStrand)
        return;
    const uint basePoint = expectedStrandIndex * gParticlesPerStrand;
    [loop]
    for (uint localPointIndex = range.pointBegin;
         localPointIndex <= pointEnd; ++localPointIndex)
    {
        const uint pointIndex = basePoint + localPointIndex;
        N01PersistentRenderPositions[pointIndex] =
            N01RenderSourcePositions[pointIndex];
    }
}
