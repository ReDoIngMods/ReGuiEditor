cbuffer FrameConstants : register(b0) {
	row_major float4x4 viewProjection;
	float4 lightDirection;
};

cbuffer DrawConstants : register(b1) {
	row_major float4x4 model;
	float4 color;
	float4 settings; // z is 1 if a block has bumps in the second picture. x is 0 for no picture, 1 for one on the coordinates of the mesh and 2 for one on the grid of the world, which repeats every y cells
};

struct VertexOutput {
	float4 position : SV_POSITION;
	float3 normal : TEXCOORD0;
	float2 uv : TEXCOORD1;
	float3 worldPosition : TEXCOORD2;
};

#if defined(VERTEX_SHADER)

struct VertexInput {
	float3 position : POSITION0;
	float3 normal : NORMAL0;
	float2 uv : TEXCOORD0;
};

VertexOutput vsMain(VertexInput input) {
	VertexOutput output;

	const float4 world = mul(float4(input.position, 1.0), model);
	output.position = mul(world, viewProjection);
	output.worldPosition = world.xyz;
	output.normal = mul(input.normal, (float3x3)model);
	output.uv = input.uv;

	return output;
}

#endif

#if defined(PIXEL_SHADER)

Texture2D<float4> diffuseTexture : register(t0);
Texture2D<float4> normalTexture : register(t1);
SamplerState diffuseSampler : register(s0);

float4 psMain(VertexOutput input) : SV_TARGET {
	float3 albedo = color.rgb;
	float2 blockUv = input.uv;

	// The alpha of the picture says how much of the picture is used; the rest is the colour of the part.
	if (settings.x > 0.5) {
		float2 uv = input.uv;

		// A block has no coordinates: its picture repeats along the grid, on the side that the face looks to.
		if (settings.x > 1.5) {
			const float3 facing = normalize(input.normal);
			if (abs(facing.x) > 0.5)
				uv = float2(facing.x < 0.0 ? -input.worldPosition.y : input.worldPosition.y, input.worldPosition.z);
			else if (abs(facing.y) > 0.5)
				uv = float2(facing.y < 0.0 ? input.worldPosition.x : -input.worldPosition.x, input.worldPosition.z);
			else
				uv = float2(facing.z < 0.0 ? -input.worldPosition.x : input.worldPosition.x, input.worldPosition.y);

			uv /= max(settings.y, 0.0001);
			blockUv = uv;
		}

		const float4 sampled = diffuseTexture.Sample(diffuseSampler, uv);
		albedo = lerp(color.rgb, sampled.rgb, sampled.a);
	}

	float3 normal = normalize(input.normal);

	// The bumps of a block turn the normal of its face, along the same sides as the coordinates of the picture.
	if (settings.x > 1.5 && settings.z > 0.5) {
		float3 across;
		float3 along;
		if (abs(normal.x) > 0.5) {
			across = float3(0.0, normal.x < 0.0 ? -1.0 : 1.0, 0.0);
			along = float3(0.0, 0.0, 1.0);
		} else if (abs(normal.y) > 0.5) {
			across = float3(normal.y < 0.0 ? 1.0 : -1.0, 0.0, 0.0);
			along = float3(0.0, 0.0, 1.0);
		} else {
			across = float3(normal.z < 0.0 ? -1.0 : 1.0, 0.0, 0.0);
			along = float3(0.0, 1.0, 0.0);
		}

		const float3 bump = normalTexture.Sample(diffuseSampler, blockUv).xyz * 2.0 - 1.0;
		normal = normalize(across * bump.x + along * bump.y + normal * max(bump.z, 0.1));
	}
	const float light = saturate(dot(normal, normalize(lightDirection.xyz)));

	const float shade = 0.6 + 0.55 * light;

	return float4(albedo * shade, 1.0);
}

#endif
