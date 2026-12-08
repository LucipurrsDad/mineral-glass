// SPDX-License-Identifier: GPL-3.0-or-later
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 size;
    float cornerRadius;
    float roundness;
    float sdfRange;
    vec2 uvOffset;
    vec2 uvScale;
    vec2 sharpOffset;
    vec2 sharpScale;
    int wallpaperLightInk;
    int wallpaperReady;
    int adaptiveContrast;
    float wallpaperDpr;
    int opticalModel;
    vec4 opticalParameters;
    vec4 opticalDetail;
    vec4 opticalSurface;
    vec4 opticalFlecks;
    vec4 opticalGemstone;
    vec4 opticalExtra;
    vec4 opticalTime;
    mat4 opticalHost;
    vec4 wallpaperBands;
    vec3 wallpaperLens;
    vec3 wallpaperTone;
    vec4 gradientTop;
    vec4 gradientCenter;
    vec4 gradientBottom;
    vec3 finishTint;
    vec4 finish; // gradient midpoint, tint opacity, blurred coverage, grain
    vec4 overlayDarken;
};

layout(binding = 1) uniform sampler2D backdrop;
layout(binding = 2) uniform sampler2D sharpBackdrop;
layout(binding = 5) uniform sampler2D retroFrame;
