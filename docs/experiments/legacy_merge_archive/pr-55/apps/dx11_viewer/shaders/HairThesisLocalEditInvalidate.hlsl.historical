// Thesis practical local-edit invalidation pass.
// t0: [count, blockIndex0, blockIndex1, ...]
// u0: Novelty01 BlockDescriptor buffer.
#define HAIRGPU_THESIS_BLOCK_EDIT_INVALIDATION_V1 1
#define N01_DIRTY_EDIT (1u << 4u)

struct BlockDescriptor
{
    uint firstGroupIndex;
    uint groupCount;
    uint dirtyFlags;
    uint validFlags;
    float3 boundsMin;
    float maximumMotionMm;
    float3 boundsMax;
    float minimumCollisionMarginMm;
    float maximumResidual;
    float maximumBoundaryErrorMm;
    uint descriptorVersion;
    uint lastUpdatedFrame;
};

StructuredBuffer<uint> ThesisEditBlockIndices : register(t0);
RWStructuredBuffer<BlockDescriptor> ThesisBlocks : register(u0);

[numthreads(64, 1, 1)]
void ThesisInvalidateBlocksCS(uint3 dispatchThreadId : SV_DispatchThreadID)
{
    uint indexCount, indexStride, blockCount, blockStride;
    ThesisEditBlockIndices.GetDimensions(indexCount, indexStride);
    ThesisBlocks.GetDimensions(blockCount, blockStride);
    if (indexCount == 0u) return;
    const uint count = min(ThesisEditBlockIndices[0], indexCount - 1u);
    const uint localIndex = dispatchThreadId.x;
    if (localIndex >= count) return;
    const uint blockIndex = ThesisEditBlockIndices[localIndex + 1u];
    if (blockIndex >= blockCount) return;
    uint ignored;
    InterlockedOr(ThesisBlocks[blockIndex].dirtyFlags, N01_DIRTY_EDIT, ignored);
}
