#if defined(PIXEL_SHADER)

Texture2D guiTexture : register(t0);
SamplerState guiSampler : register(s0);

cbuffer CanvasConstants : register(b0) {
	float2 canvasPan;			// The content point at the top left corner of the view
	float2 canvasSize;			// The size of the canvas in content units (render target pixels)
	float canvasZoom;			// View pixels (logical) per content unit
	float canvasDpr;			// Physical pixels per logical pixel
	float2 canvasPadding;		// Padding to align the constant buffer to a 16-byte boundary

	float4 borderColor;			// The color of the one pixel border around the canvas
};

float4 psMain(float4 position : SV_Position) : SV_Target {
	float pixelsPerUnit = canvasZoom * canvasDpr;

	// The point of the canvas under this pixel.
	float2 content = position.xy / pixelsPerUnit + canvasPan;

	// The border is one logical pixel wide and centered on the edge of the canvas.
	float halfBorder = 0.5 / pixelsPerUnit;
	float2 distanceToEdge = min(content, canvasSize - content);
	float edgeDistance = min(distanceToEdge.x, distanceToEdge.y);

	if (edgeDistance < -halfBorder)
		discard;

	if (edgeDistance < halfBorder)
		return borderColor;

	return guiTexture.SampleLevel(guiSampler, content / canvasSize, 0);
}

#endif
