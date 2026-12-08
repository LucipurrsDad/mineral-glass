#version 440
// SPDX-License-Identifier: GPL-3.0-or-later

#include "widget-uniforms.glsl"
layout(binding = 3) uniform sampler2D sdfTex;
layout(binding = 4) uniform sampler2D maskTex;

#include "wallpaper-material.glsl"

void main()
{
    vec2 uv = qt_TexCoord0;
    // Retain the original glyph alpha and use the distance texture only
    // for optical bands. Nothing extends outside the antialiased letters.
    float mask = texture(maskTex, uv).a;
    if (mask <= 0.001) {
        fragColor = vec4(0.0);
        return;
    }
    vec3 shape = texture(sdfTex, uv).rgb;
    vec2 normal = shape.rg * 2.0 - 1.0;
    normal = dot(normal, normal) > 1e-4 ? normalize(normal) : vec2(0.0, -1.0);
    float distanceToEdge = (shape.b - .5) * 2.0 * sdfRange;
    fragColor = vec4(sharedWallpaperColor(uv, distanceToEdge, normal), 1.0) * (mask * qt_Opacity);
}
