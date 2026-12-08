#version 440
// SPDX-License-Identifier: GPL-3.0-or-later

#include "widget-uniforms.glsl"
#include "wallpaper-material.glsl"

// Superellipse corners with an analytic normal. Adapted from the bundled
// liquidglass-kde-widgets shader; the rest of the shading is shared with KWin.
vec3 roundedSurface(vec2 p)
{
    vec2 halfSize = size * .5;
    float radius = clamp(cornerRadius, 0.0, min(halfSize.x, halfSize.y));
    vec2 q = abs(p) - halfSize + radius;
    vec2 outside = max(q, 0.0);
    float exponent = max(roundness, 2.0);
    float distanceToEdge;
    vec2 normal;
    if (outside.x > 0.0 && outside.y > 0.0) {
        // Normalize before taking the power to keep large widgets finite.
        vec2 scaled = outside / max(outside.x, outside.y);
        float s = pow(scaled.x, exponent) + pow(scaled.y, exponent);
        vec2 derivative = pow(scaled, vec2(exponent - 1.0)) * pow(s, 1.0 / exponent - 1.0);
        normal = normalize(derivative);
        distanceToEdge = (pow(s, 1.0 / exponent) * max(outside.x, outside.y) - radius) / length(derivative);
    } else {
        distanceToEdge = max(q.x, q.y) - radius;
        normal = q.x > q.y ? vec2(1.0, 0.0) : vec2(0.0, 1.0);
    }
    normal *= mix(vec2(-1.0), vec2(1.0), step(vec2(0.0), p));
    return vec3(distanceToEdge, normal);
}

void main()
{
    vec2 uv = qt_TexCoord0;
    vec3 shape = roundedSurface((uv - .5) * size);
    float feather = max(fwidth(shape.x) * .5, .15);
    float mask = 1.0 - smoothstep(-feather, feather, shape.x);
    if (mask <= 0.0) {
        fragColor = vec4(0.0);
        return;
    }
    vec3 col = sharedWallpaperColor(uv, shape.x, shape.yz);
    fragColor = vec4(col, 1.0) * (mask * qt_Opacity);
}
