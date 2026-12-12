#if defined(PIXEL_SHADER)

cbuffer GizmoConstants : register(b0) {
	float4 gizmoRect;				// The outline of the selected widget: min.xy, max.xy in physical pixels
	float handleHalfSize;			// Half the side of a handle square in physical pixels
	float outlineThickness;			// The thickness of the outline in physical pixels
	float handleBorderThickness;	// The thickness of the border of a handle in physical pixels
	float gizmoPadding;				// Padding to align the constant buffer to a 16-byte boundary

	float4 outlineColor;
	float4 handleFill;
	float4 handleBorder;
};

// The handles sit on the corners and edge midpoints, in the same order as SELECTION_HANDLES.
static const float2 handleFractions[8] = {
	float2(0.0, 0.0), float2(1.0, 0.0), float2(0.0, 1.0), float2(1.0, 1.0),
	float2(0.5, 0.0), float2(0.5, 1.0), float2(0.0, 0.5), float2(1.0, 0.5)
};

// The signed distance from `samplePoint` to the box around `center` with half extents `halfExtents`; negative inside.
float boxDistance(float2 samplePoint, float2 center, float2 halfExtents) {
	float2 d = abs(samplePoint - center) - halfExtents;
	return length(max(d, 0.0)) + min(max(d.x, d.y), 0.0);
}

// Straight alpha source over a premultiplied destination.
float4 compose(float4 source, float4 destination) {
	return float4(source.rgb * source.a, source.a) + destination * (1.0 - source.a);
}

float4 psMain(float4 position : SV_Position) : SV_Target {
	float2 minimum = gizmoRect.xy;
	float2 maximum = gizmoRect.zw;
	float2 center = (minimum + maximum) * 0.5;
	float2 halfExtents = (maximum - minimum) * 0.5;

	float margin = handleHalfSize + max(outlineThickness, handleBorderThickness) + 1.0;
	if (any(abs(position.xy - center) > halfExtents + margin))
		discard;

	float4 result = float4(0.0, 0.0, 0.0, 0.0);

	float outlineAlpha = saturate(outlineThickness * 0.5 + 0.5 - abs(boxDistance(position.xy, center, halfExtents)));
	result = compose(float4(outlineColor.rgb, outlineColor.a * outlineAlpha), result);

	// No handles for the outline of a widget that is only part of the selection.
	if (handleHalfSize > 0.0) {
		[unroll]
		for (int i = 0; i < 8; i++) {
			float2 handleCenter = minimum + (maximum - minimum) * handleFractions[i];
			float handleDistance = boxDistance(position.xy, handleCenter, float2(handleHalfSize, handleHalfSize));

			float fillAlpha = saturate(0.5 - handleDistance);
			float borderAlpha = saturate(handleBorderThickness * 0.5 + 0.5 - abs(handleDistance));

			result = compose(float4(handleFill.rgb, handleFill.a * fillAlpha), result);
			result = compose(float4(handleBorder.rgb, handleBorder.a * borderAlpha), result);
		}
	}

	if (result.a <= 0.0)
		discard;

	// Back to straight alpha for the SrcAlpha / InvSrcAlpha blend.
	return float4(result.rgb / result.a, result.a);
}

#endif
