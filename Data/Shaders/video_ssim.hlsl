// SSIM of two RGBA8 images over up to 256 rectangles at once: 8x8 luma windows, stride 4. Thread group z is the rectangle.
// Output (raw buffer): for rectangle r, offset r * 8 = sum of ssim * 1000 over its windows (kept small so 8192x8192 cannot overflow 32 bits), offset r * 8 + 4 = window count.

Texture2D<float4> gRef : register(t0);
Texture2D<float4> gCand : register(t1);
RWByteAddressBuffer gResult : register(u0);

cbuffer Params : register(b0) {
	uint4 gRects[256]; // x0, y0, windows in x, windows in y
};

groupshared uint sSum;
groupshared uint sCount;

float luma(float4 c) {
	return (0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b) * 255.0;
}

[numthreads(8, 8, 1)]
void csMain(uint3 id : SV_DispatchThreadID, uint3 group : SV_GroupID, uint index : SV_GroupIndex) {
	const uint4 rect = gRects[group.z];
	const uint gX0 = rect.x;
	const uint gY0 = rect.y;
	const uint gWindowsX = rect.z;
	const uint gWindowsY = rect.w;

	if (index == 0) {
		sSum = 0;
		sCount = 0;
	}

	GroupMemoryBarrierWithGroupSync();

	if (id.x < gWindowsX && id.y < gWindowsY) {
		const uint2 origin = uint2(gX0 + id.x * 4, gY0 + id.y * 4);
		float sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0;
		for (uint y = 0; y < 8; ++y) {
			for (uint x = 0; x < 8; ++x) {
				const uint2 p = origin + uint2(x, y);
				const float a = luma(gRef[p]);
				const float b = luma(gCand[p]);
				sx += a;
				sy += b;
				sxx += a * a;
				syy += b * b;
				sxy += a * b;
			}
		}

		const float n = 64.0;
		const float mx = sx / n;
		const float my = sy / n;
		const float vx = sxx / n - mx * mx;
		const float vy = syy / n - my * my;
		const float cov = sxy / n - mx * my;
		const float c1 = (0.01 * 255.0) * (0.01 * 255.0);
		const float c2 = (0.03 * 255.0) * (0.03 * 255.0);
		const float ssim = ((2.0 * mx * my + c1) * (2.0 * cov + c2)) / ((mx * mx + my * my + c1) * (vx + vy + c2));

		InterlockedAdd(sSum, (uint)(saturate(ssim) * 1000.0 + 0.5));
		InterlockedAdd(sCount, 1);
	}

	GroupMemoryBarrierWithGroupSync();

	if (index == 0 && sCount != 0) {
		uint ignored;
		gResult.InterlockedAdd(group.z * 8, sSum, ignored);
		gResult.InterlockedAdd(group.z * 8 + 4, sCount, ignored);
	}
}
