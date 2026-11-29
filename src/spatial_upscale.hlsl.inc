// AMD FidelityFX Super Resolution 1, adapted from the FP32 EASU and RCAS
// shaders in https://github.com/GPUOpen-Effects/FidelityFX-FSR (v1.0.1).
// Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved.
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.
R"(
Texture2D<float4> scene : register(t0);
SamplerState linear_clamp : register(s0);

struct GatheredColor {
    float4 red, green, blue;
};

GatheredColor gather_color(float2 uv) {
    GatheredColor result;
    result.red = scene.GatherRed(linear_clamp, uv);
    result.green = scene.GatherGreen(linear_clamp, uv);
    result.blue = scene.GatherBlue(linear_clamp, uv);
    return result;
}

float3 gather_tap(GatheredColor color, uint index) {
    return float3(color.red[index], color.green[index], color.blue[index]);
}

float4 gather_luma(GatheredColor color) {
    return color.green + .5 * (color.red + color.blue);
}

void find_edge(float weight, float top, float left, float center, float right, float bottom,
               inout float2 direction, inout float strength) {
    float2 gradient = float2(right - left, bottom - top);
    float2 range = max(abs(float2(right, bottom) - center), abs(center - float2(left, top)));
    float2 agreement = saturate(abs(gradient) / max(range, 1e-6));
    direction += gradient * weight;
    strength += dot(agreement, agreement) * weight;
}

void easu_tap(float2 offset, float2 direction, float2 stretch, float lobe, float limit, float3 color,
              inout float3 weighted_color, inout float total_weight) {
    float2 rotated = float2(dot(offset, direction), dot(offset, float2(-direction.y, direction.x))) * stretch;
    float distance_sq = min(dot(rotated, rotated), limit);
    float base = .4 * distance_sq - 1;
    float window = lobe * distance_sq - 1;
    float weight = (25.0 / 16 * base * base - 9.0 / 16) * window * window;
    weighted_color += color * weight;
    total_weight += weight;
}

float4 easu_pixel(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target {
    uint width, height;
    scene.GetDimensions(width, height);
    float2 size = float2(width, height);
    float2 source = uv * size - .5;
    float2 fraction = frac(source);
    float2 origin = floor(source);

    // D3D gather order is bottom left, bottom right, top right, top left.
    //      b c
    //    e f g h   (f is the source origin)
    //    i j k l
    //      n o
    GatheredColor top = gather_color((origin + float2(1, -1)) / size);
    GatheredColor left = gather_color((origin + float2(0, 1)) / size);
    GatheredColor right = gather_color((origin + float2(2, 1)) / size);
    GatheredColor bottom = gather_color((origin + float2(1, 3)) / size);
    float4 top_y = gather_luma(top), left_y = gather_luma(left);
    float4 right_y = gather_luma(right), bottom_y = gather_luma(bottom);

    float2 direction = 0;
    float strength = 0;
    find_edge((1 - fraction.x) * (1 - fraction.y), top_y.x, left_y.w, left_y.z, right_y.w, left_y.y, direction, strength);
    find_edge(fraction.x * (1 - fraction.y), top_y.y, left_y.z, right_y.w, right_y.z, right_y.x, direction, strength);
    find_edge((1 - fraction.x) * fraction.y, left_y.z, left_y.x, left_y.y, right_y.x, bottom_y.w, direction, strength);
    find_edge(fraction.x * fraction.y, right_y.w, left_y.y, right_y.x, right_y.y, bottom_y.z, direction, strength);

    float length_sq = dot(direction, direction);
    direction = length_sq < 1.0 / 32768 ? float2(1, 0) : direction * rsqrt(length_sq);
    strength *= .5;
    strength *= strength;
    float diagonal = rcp(max(abs(direction.x), abs(direction.y)));
    float2 stretch = lerp(float2(1, 1), float2(diagonal, .5), strength);
    float lobe = lerp(.5, .21, strength);
    float limit = rcp(lobe);

    float3 f = gather_tap(left, 2), g = gather_tap(right, 3);
    float3 j = gather_tap(left, 1), k = gather_tap(right, 0);
    float3 low = min(min(f, g), min(j, k)), high = max(max(f, g), max(j, k));
    float3 color = 0;
    float weight = 0;
    easu_tap(float2( 0, -1) - fraction, direction, stretch, lobe, limit, gather_tap(top, 0), color, weight);
    easu_tap(float2( 1, -1) - fraction, direction, stretch, lobe, limit, gather_tap(top, 1), color, weight);
    easu_tap(float2(-1,  1) - fraction, direction, stretch, lobe, limit, gather_tap(left, 0), color, weight);
    easu_tap(float2( 0,  1) - fraction, direction, stretch, lobe, limit, j, color, weight);
    easu_tap(float2( 0,  0) - fraction, direction, stretch, lobe, limit, f, color, weight);
    easu_tap(float2(-1,  0) - fraction, direction, stretch, lobe, limit, gather_tap(left, 3), color, weight);
    easu_tap(float2( 1,  1) - fraction, direction, stretch, lobe, limit, k, color, weight);
    easu_tap(float2( 2,  1) - fraction, direction, stretch, lobe, limit, gather_tap(right, 1), color, weight);
    easu_tap(float2( 2,  0) - fraction, direction, stretch, lobe, limit, gather_tap(right, 2), color, weight);
    easu_tap(float2( 1,  0) - fraction, direction, stretch, lobe, limit, g, color, weight);
    easu_tap(float2( 1,  2) - fraction, direction, stretch, lobe, limit, gather_tap(bottom, 2), color, weight);
    easu_tap(float2( 0,  2) - fraction, direction, stretch, lobe, limit, gather_tap(bottom, 3), color, weight);
    return float4(clamp(color / weight, low, high), 1);
}

float4 output_color(float3 rgb) {
#if LINEAR_OUTPUT
    rgb = saturate(rgb);
    rgb = lerp(rgb / 12.92, pow((rgb + .055) / 1.055, 2.4), step(.04045, rgb));
#endif
    return float4(rgb, 1);
}

float4 bilinear_pixel(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target {
    return output_color(scene.SampleLevel(linear_clamp, uv, 0).rgb);
}

float4 rcas_pixel(float4 pos : SV_Position) : SV_Target {
    uint width, height;
    scene.GetDimensions(width, height);
    int2 pixel = int2(pos.xy);
    float3 center = scene.Load(int3(pixel, 0)).rgb;
    float3 top = scene.Load(int3(pixel.x, max(0, pixel.y - 1), 0)).rgb;
    float3 left = scene.Load(int3(max(0, pixel.x - 1), pixel.y, 0)).rgb;
    float3 right = scene.Load(int3(min(int(width) - 1, pixel.x + 1), pixel.y, 0)).rgb;
    float3 bottom = scene.Load(int3(pixel.x, min(int(height) - 1, pixel.y + 1), 0)).rgb;
    float3 low = min(min(top, left), min(right, bottom));
    float3 high = max(max(top, left), max(right, bottom));
    float3 dark_limit = min(low, center) / max(4 * high, 1e-6);
    float3 light_limit = (max(high, center) - 1) / max(4 * (1 - low), 1e-6);
    float3 allowed = max(-dark_limit, light_limit);
    // One stop below maximum RCAS sharpening.
    float lobe = clamp(max(allowed.x, max(allowed.y, allowed.z)), -.1875, 0) * .5;
    return output_color((center + lobe * (top + left + right + bottom)) / (1 + 4 * lobe));
}
)"
