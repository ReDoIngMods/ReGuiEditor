// Which 16x16 blocks of one RGBA8 image differ from another.
// A block differs when a colour channel of one of its pixels differs by more than the threshold.
// Output (raw buffer): one value per block (row by row). The top bit is set when the block differs; the other bits are the detail of B (the new
// picture) in the block: the sum of the luma differences between neighbouring pixels.

Texture2D<float4> gA : register(t0);
Texture2D<float4> gB : register(t1);
RWByteAddressBuffer gResult : register(u0);

cbuffer Params : register(b0) {
	uint gWidth;
	uint gHeight;
	float gThreshold;
	uint gBlocksX;
};

groupshared uint sChanged;
groupshared uint sActivity;

float luma(float4 c) {
	return (0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b) * 255.0;
}

[numthreads(16, 16, 1)]
void csMain(uint3 id : SV_DispatchThreadID, uint3 group : SV_GroupID, uint index : SV_GroupIndex) {
	if (index == 0) {
		sChanged = 0;
		sActivity = 0;
	}

	GroupMemoryBarrierWithGroupSync();

	if (id.x < gWidth && id.y < gHeight) {
		const float3 difference = abs(gA[id.xy].rgb - gB[id.xy].rgb);
		if (max(difference.r, max(difference.g, difference.b)) > gThreshold)
			InterlockedOr(sChanged, 1);

		const float here = luma(gB[id.xy]);
		const float right = luma(gB[uint2(min(id.x + 1, gWidth - 1), id.y)]);
		const float below = luma(gB[uint2(id.x, min(id.y + 1, gHeight - 1))]);
		InterlockedAdd(sActivity, (uint)(abs(right - here) + abs(below - here) + 0.5));
	}

	GroupMemoryBarrierWithGroupSync();

	if (index == 0)
		gResult.Store((group.y * gBlocksX + group.x) * 4, sActivity | (sChanged != 0 ? 0x80000000u : 0u));
}
