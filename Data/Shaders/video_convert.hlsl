// Video frame (planar YUV, 8 or 10 bit) -> scaled RGBA8, one thread per output pixel.
// The output pixel is the average of a box of source samples, converted to RGB first; scaling happens in gamma space.

Texture2D<float> gY : register(t0);
Texture2D<float2> gUV : register(t1);
SamplerState gLinear : register(s0);
RWTexture2D<unorm float4> gOut : register(u0);

cbuffer Params : register(b0) {
	uint gDstWidth;
	uint gDstHeight;
	uint gMatrix; // 0 = BT.601, 1 = BT.709, 2 = BT.2020
	uint gFullRange;
	float gSrcWidth;
	float gSrcHeight;
	float gSampleScale; // 1 for 8 bit, 65535 / 65472 for P010 (10 bits stored in the top of 16)
	uint gTransfer; // 0 = SDR, 1 = PQ (HDR10)
	float gTexWidth; // The planes can be larger than the picture (decoder alignment).
	float gTexHeight;
	float2 gPad2;
};

// HDR10 (PQ, BT.2020) to the picture an SDR screen shows: the signal is turned into light, the colours into BT.709, the brightest part is rolled off
// to fit (diffuse white, 203 nits, stays near full), and the result is sRGB coded.
float3 hdrToSdr(float3 signal) {
	const float m1 = 0.1593017578125;
	const float m2 = 78.84375;
	const float c1 = 0.8359375;
	const float c2 = 18.8515625;
	const float c3 = 18.6875;

	const float3 p = pow(saturate(signal), 1.0 / m2);
	const float3 light = pow(max(p - c1, 0.0) / (c2 - c3 * p), 1.0 / m1) * (10000.0 / 203.0); // 1.0 = diffuse white
	float3 rgb = float3(
		dot(float3(1.6605, -0.5876, -0.0728), light),
		dot(float3(-0.1246, 1.1329, -0.0083), light),
		dot(float3(-0.0182, -0.1006, 1.1187), light));
	rgb = max(rgb, 0.0);

	const float luma = dot(rgb, float3(0.2126, 0.7152, 0.0722));
	const float knee = 0.75;
	float mapped = luma;
	if (luma > knee)
		mapped = knee + (1.0 - knee) * (1.0 - exp(-(luma - knee) / (1.0 - knee)));

	rgb = saturate(rgb * (luma > 1e-6 ? mapped / luma : 1.0));
	return rgb <= 0.0031308 ? rgb * 12.92 : 1.055 * pow(rgb, 1.0 / 2.4) - 0.055;
}

float3 yuvToRgb(float y, float2 uv) {
	float kr, kb;
	if (gMatrix == 0) { kr = 0.299; kb = 0.114; }
	else if (gMatrix == 2) { kr = 0.2627; kb = 0.0593; }
	else { kr = 0.2126; kb = 0.0722; }

	y *= gSampleScale;
	uv *= gSampleScale;

	float luma, cb, cr;
	if (gFullRange != 0) {
		luma = y;
		cb = uv.x - 128.0 / 255.0;
		cr = uv.y - 128.0 / 255.0;
	} else {
		luma = (y - 16.0 / 255.0) * (255.0 / 219.0);
		cb = (uv.x - 128.0 / 255.0) * (255.0 / 224.0);
		cr = (uv.y - 128.0 / 255.0) * (255.0 / 224.0);
	}

	const float r = luma + 2.0 * (1.0 - kr) * cr;
	const float b = luma + 2.0 * (1.0 - kb) * cb;
	const float g = (luma - kr * r - kb * b) / (1.0 - kr - kb);
	const float3 rgb = float3(r, g, b);
	return gTransfer == 1 ? hdrToSdr(rgb) : rgb;
}

[numthreads(8, 8, 1)]
void csMain(uint3 id : SV_DispatchThreadID) {
	if (id.x >= gDstWidth || id.y >= gDstHeight)
		return;

	const float2 scale = float2(gSrcWidth / gDstWidth, gSrcHeight / gDstHeight);
	const int2 taps = clamp((int2)ceil(scale), 1, 8);
	const float2 origin = float2(id.xy) * scale;

	float3 sum = 0;
	for (int ty = 0; ty < taps.y; ++ty) {
		for (int tx = 0; tx < taps.x; ++tx) {
			const float2 position = origin + (float2(tx, ty) + 0.5) / float2(taps) * scale;
			const float2 uv = position / float2(gTexWidth, gTexHeight);
			sum += yuvToRgb(gY.SampleLevel(gLinear, uv, 0), gUV.SampleLevel(gLinear, uv, 0));
		}
	}

	gOut[id.xy] = float4(saturate(sum / float(taps.x * taps.y)), 1.0);
}
