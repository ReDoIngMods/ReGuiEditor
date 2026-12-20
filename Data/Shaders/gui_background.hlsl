#if defined(PIXEL_SHADER)

#include "gui_fullscreen_triangle.hlsl"

Texture2D inputTexture : register(t0);
SamplerState samplerState : register(s0);

cbuffer Constants : register(b0) {
    float2 screenResolution;
    float2 imageResolution;
    float fit;      // 0 = contain (bars), 1 = cover (cropped), 2 = stretch
    float dim;      // 0..1, how far the picture is darkened
    float hasImage; // 0 draws only the colour
    float padding;
    float4 barColor;
}

float4 psMain(VertexOutput input) : SV_TARGET {
    float3 result = barColor.rgb;

    if (hasImage > 0.5) {
        float screenAspect = screenResolution.x / screenResolution.y;
        float imageAspect = imageResolution.x / imageResolution.y;

        float2 uv = input.uv;
        if (fit < 0.5) {
            // Fraction of the screen the image occupies on each axis
            float2 uvScale = float2(1.0, 1.0);
            if (screenAspect > imageAspect) {
                uvScale.x = imageAspect / screenAspect; // screen is wider: bars left/right
            } else {
                uvScale.y = screenAspect / imageAspect; // screen is taller: bars top/bottom
            }

            // Center the image and map screen UVs to texture UVs
            uv = (input.uv - 0.5) / uvScale + 0.5;
        } else if (fit < 1.5) {
            // Fraction of the image that is visible on each axis
            float2 visible = float2(1.0, 1.0);
            if (screenAspect > imageAspect) {
                visible.y = imageAspect / screenAspect;
            } else {
                visible.x = screenAspect / imageAspect;
            }

            uv = (input.uv - 0.5) * visible + 0.5;
        }

        if (all(uv >= 0.0) && all(uv <= 1.0))
            result = inputTexture.Sample(samplerState, uv).rgb;
    }

    return float4(result * (1.0 - dim), 1.0);
}

#endif
