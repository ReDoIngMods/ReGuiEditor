#if defined(PIXEL_SHADER)

cbuffer SnapGridConstants : register(b0) {
	float2 gridPan;				// The content point at the top left corner of the view
	float2 gridCanvasSize;		// The size of the canvas in content units (render target pixels)
	float gridZoom;				// View pixels (logical) per content unit
	float gridDpr;				// Physical pixels per logical pixel
	float2 gridOrigin;			// Where the lines start, in content units
	float2 gridCellSize;		// The distance between two lines on each axis in content units

	float4 gridColor;			// The color of the lines; alpha is the opacity of a full line
};

float4 psMain(float4 position : SV_Position) : SV_Target {
	float pixelsPerUnit = gridZoom * gridDpr;
	float2 content = position.xy / pixelsPerUnit + gridPan;

	if (any(content < 0.0) || any(content > gridCanvasSize))
		discard;

	// The distance in physical pixels to the nearest line on each axis; a line is one physical pixel wide.
	float2 cells = (content - gridOrigin) / gridCellSize;
	float2 distanceToLine = abs(frac(cells + 0.5) - 0.5) * gridCellSize * pixelsPerUnit;
	float2 coverage = saturate(1.0 - distanceToLine);
	float lineCoverage = max(coverage.x, coverage.y);

	if (lineCoverage <= 0.0)
		discard;

	return float4(gridColor.rgb, gridColor.a * lineCoverage);
}

#endif
