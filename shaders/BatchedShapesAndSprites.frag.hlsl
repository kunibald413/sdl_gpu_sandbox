Texture2D<float4> Atlas : register(t0, space2);
SamplerState Samp : register(s0, space2);

struct PSInput {
    float2 local : TEXCOORD0;
    float2 uv    : TEXCOORD1;
    float4 col   : COLOR0;
    nointerpolation uint mode : TEXCOORD2;
};

// sdf for a triangle pointing right (+X, rotation = 0)
// https://iquilezles.org/articles/distfunctions2d/
float sd_triangle(float2 p) {
    p.y = abs(p.y);
    float2 a = float2(0.85f, 0.0f);
    float2 b = float2(-0.75f, 0.65f);
    float2 e = b - a;
    float2 w = p - a;
    float2 pq = w - e * clamp(dot(w, e) / dot(e, e), 0.0f, 1.0f);
    float d = length(pq);
    float s = sign(e.x * w.y - e.y * w.x);
    //return -d * s; // Negative inside, positive outside
    return max(-d * s, -0.75f - p.x); // closes the flat rear edge of the triangle
}

float4 main(PSInput input) : SV_Target0 {
    float2 p = input.local;

    if (input.mode == 0) { // MODE_RECT
        return input.col;
    }
    if (input.mode == 1) { // MODE_CIRCLE
        float d = length(p) - 1.0f;
        float alpha = 1.0f - smoothstep(-fwidth(d), 0.0f, d);
        if (alpha <= 0.0f) discard;
        return float4(input.col.rgb, input.col.a * alpha);
    }
    if (input.mode == 2) { // MODE_TRIANGLE
        float d = sd_triangle(p);
        float alpha = 1.0f - smoothstep(-fwidth(d), 0.0f, d);
        if (alpha <= 0.0f) discard;
        return float4(input.col.rgb, input.col.a * alpha);
    }
    if (input.mode == 3) { // MODE_DIAMOND
        // scale y by 1.6 so it's noticeably narrower than a rotated square
        float d = (abs(p.x) * 1.6f + abs(p.y)) - 0.95f;
        float alpha = 1.0f - smoothstep(-fwidth(d), 0.0f, d);
        if (alpha <= 0.0f) discard;
        return float4(input.col.rgb, input.col.a * alpha);
    }
    if (input.mode == 4) { // MODE_DIAMOND_HOLLOW
        float d = (abs(p.x) * 1.3f + abs(p.y)) - 0.95f;
        float fw = fwidth(d);
        // Ring thickness of ~0.25 in UV space
        float ring = smoothstep(-0.25f - fw, -0.25f, d) * (1.0f - smoothstep(-fw, 0.0f, d));
        if (ring <= 0.0f) discard;
        return float4(input.col.rgb, input.col.a * ring);
    }
    if (input.mode == 5) { // MODE_RING
        float r = length(p);
        float fw = fwidth(r) * 1.5f;
        float ring = smoothstep(1.0f - fw * 2.0f, 1.0f - fw, r) * (1.0f - smoothstep(1.0f - fw, 1.0f, r));
        if (ring <= 0.0f) discard;
        return float4(input.col.rgb, input.col.a * ring);
    }
    if (input.mode == 6) { // MODE_GLOW
        float glow = saturate(1.0f - length(p));
        return float4(input.col.rgb, input.col.a * glow * glow);
    }

    // MODE_SPRITE (7)
    return Atlas.Sample(Samp, input.uv) * input.col;
}
