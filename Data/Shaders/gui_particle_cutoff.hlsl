struct VertexOutput {
	float4 position : SV_POSITION;
	float4 color : TEXCOORD0;
	float2 uv : TEXCOORD1;
};

#if defined(VERTEX_SHADER)

struct VertexInput {
	float3 position : POSITION0;
	float4 color : COLOR0;
	float2 uv : TEXCOORD0;
};

VertexOutput vsMain(VertexInput input) {
	VertexOutput output;
	output.position = float4(input.position, 1.0);
	output.color = input.color;
	output.uv = input.uv;

	return output;
}

#endif

#if defined(PIXEL_SHADER)

Texture2D<float4> sampleTexture : register(t0);
SamplerState sampleSampler : register(s0);

// The cutoff of a particle (which band of the alpha of the picture is kept) has no place of its own in a vertex, so it is carried in the color:
// the alpha is where the band is, and the lowest three bits of each channel hold a flag, how wide the band is (4 bits) and how soft its edge is (4 bits).
// The red, green and blue are already multiplied by the alpha of the particle. A particle without the flag is drawn as usual.
float4 psMain(VertexOutput input) : SV_TARGET {
	const float4 sampled = sampleTexture.Sample(sampleSampler, input.uv);

	const uint3 channels = (uint3)(input.color.rgb * 255.0 + 0.5);
	if ((channels.r & 1) == 0)
		return input.color * sampled;

	const uint packedValue = (channels.r & 7) | ((channels.g & 7) << 3) | ((channels.b & 7) << 6);
	const float length = float((packedValue >> 1) & 15) / 15.0;
	const float softness = max(float((packedValue >> 5) & 15) / 15.0, 0.0001);

	const float3 color = float3(channels & ~7u) / 255.0;

	// The same as the game: only a band of the alpha of the picture is kept, which moves with the life of the particle.
	const float fade = saturate(1.0 - saturate(abs(sampled.a - input.color.a) - length * 0.5) / softness);

	return float4(sampled.rgb * color, sampled.a * fade);
}

#endif
