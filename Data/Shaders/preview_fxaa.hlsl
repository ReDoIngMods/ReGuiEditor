#if defined(PIXEL_SHADER)

#include "gui_fullscreen_triangle.hlsl"

Texture2D sourceTexture : register(t0);
SamplerState samplerState : register(s0);

cbuffer ConstantBuffer : register(b0) {
	float2 texelSize;
	float2 padding;
};

static const float REDUCE_MIN = 1.0 / 128.0;
static const float REDUCE_MULTIPLIER = 1.0 / 8.0;
static const float SPAN_MAX = 8.0;

// The colours are worked with while multiplied by their alpha, so that the picture does not get dark edges against the empty background.
float4 fetch(float2 uv) {
	const float4 color = sourceTexture.SampleLevel(samplerState, uv, 0);
	return float4(color.rgb * color.a, color.a);
}

// Where the picture is bright, dark or filled. The alpha is a part of it, so that the outline of the shapes gets smooth too.
float measure(float4 color) {
	return dot(color.rgb, float3(0.299, 0.587, 0.114)) + color.a;
}

// The FXAA of Timothy Lottes: a blur along the edges that are found in the picture.
float4 psMain(VertexOutput input) : SV_TARGET {
	const float2 uv = input.uv;

	const float4 middle = fetch(uv);
	const float4 northWest = fetch(uv + float2(-1.0, -1.0) * texelSize);
	const float4 northEast = fetch(uv + float2(1.0, -1.0) * texelSize);
	const float4 southWest = fetch(uv + float2(-1.0, 1.0) * texelSize);
	const float4 southEast = fetch(uv + float2(1.0, 1.0) * texelSize);

	const float lumaMiddle = measure(middle);
	const float lumaNorthWest = measure(northWest);
	const float lumaNorthEast = measure(northEast);
	const float lumaSouthWest = measure(southWest);
	const float lumaSouthEast = measure(southEast);

	const float lumaMin = min(lumaMiddle, min(min(lumaNorthWest, lumaNorthEast), min(lumaSouthWest, lumaSouthEast)));
	const float lumaMax = max(lumaMiddle, max(max(lumaNorthWest, lumaNorthEast), max(lumaSouthWest, lumaSouthEast)));

	float2 direction;
	direction.x = -((lumaNorthWest + lumaNorthEast) - (lumaSouthWest + lumaSouthEast));
	direction.y = (lumaNorthWest + lumaSouthWest) - (lumaNorthEast + lumaSouthEast);

	const float directionReduce = max((lumaNorthWest + lumaNorthEast + lumaSouthWest + lumaSouthEast) * (0.25 * REDUCE_MULTIPLIER), REDUCE_MIN);
	const float inverseDirectionMin = 1.0 / (min(abs(direction.x), abs(direction.y)) + directionReduce);
	direction = clamp(direction * inverseDirectionMin, -SPAN_MAX, SPAN_MAX) * texelSize;

	const float4 narrow = 0.5 * (fetch(uv + direction * (1.0 / 3.0 - 0.5)) + fetch(uv + direction * (2.0 / 3.0 - 0.5)));
	const float4 wide = narrow * 0.5 + 0.25 * (fetch(uv + direction * -0.5) + fetch(uv + direction * 0.5));

	const float lumaWide = measure(wide);
	const float4 result = (lumaWide < lumaMin || lumaWide > lumaMax) ? narrow : wide;

	return float4(result.a > 0.0 ? result.rgb / result.a : float3(0.0, 0.0, 0.0), result.a);
}

#endif
