// SPDX-License-Identifier: GPL-3.0-or-later
// Interface between the widget's Qt Quick wallpaper capture and the shared
// optical shaders. Qt Quick supplies a top-left, sRGB wallpaper texture.
#define LG_WALLPAPER_BACKDROP
#define LG_SAMPLE(tex, coord) texture(tex, coord)
#define opticalTransfer 0
#define opticalRange vec2(1.0, 0.0)
#define opticalToWorking mat3(1.0)
#define opticalFromWorking mat3(1.0)
#define opticalLightInk (wallpaperLightInk != 0)
#define opticalScale wallpaperDpr
#define halfpixel (vec2(0.5) / (size * wallpaperDpr))
#define opticalRefraction (wallpaperLens.z / 0.032)

vec3 lgOpticalBackdrop(vec2 topLeftUV)
{
    return texture(backdrop, clamp(uvOffset + topLeftUV * uvScale, 0.0, 1.0)).rgb;
}

#include "distort.glsl"
#include "highlight.glsl"
#include "finish.glsl"
#include "optical-backdrop.glsl"
#include "liquid-material.glsl"
#include "fleck-optics.glsl"
#include "gemstone-optics.glsl"
#include "opal-material.glsl"
#include "mineral-material.glsl"
#include "slime.glsl"
#include "riptide.glsl"
#include "retro.glsl"
#include "animated-material.glsl"
#define rgbDriftStrength (wallpaperBands.w * wallpaperDpr)
#include "optical-material.glsl"

vec3 sharedWallpaperColor(vec2 uv, float distanceToEdge, vec2 normal)
{
    const float epsilon = 0.0001;
    vec2 deviceSize = size * wallpaperDpr;
    float inside = max(0.0, -distanceToEdge);
    float falloff = lgRefractionFalloff(inside, wallpaperBands.x, wallpaperBands.z);
    vec3 color = mix(vec3(.06), vec3(.94), finishTint);
    bool hasWallpaper = wallpaperReady != 0;
    if (hasWallpaper && opticalModel == 0) {
        vec2 lookup = lgBevelLensUV(vec2(uv.x, 1.0 - uv.y), normal, size, inside,
            wallpaperBands.x, wallpaperBands.y, wallpaperBands.z, wallpaperLens.z, falloff);
        lookup.y = 1.0 - lookup.y;
        vec2 chroma = normal * (wallpaperBands.w * falloff) / max(size, vec2(epsilon));
        color = lgSplitOpticalBackdrop(lgOpticalBackdrop(lookup), lookup, chroma);
    } else if (hasWallpaper) {
        color = lgShadeOpticalMaterial(uv * deviceSize, deviceSize, distanceToEdge * wallpaperDpr,
            normal, uv * deviceSize, deviceSize, wallpaperBands.x * wallpaperDpr,
            wallpaperBands.y * wallpaperDpr, wallpaperBands.z * wallpaperDpr, falloff);
    }
    if (hasWallpaper) {
        float lum = dot(color, vec3(0.2126, 0.7152, 0.0722));
        color = mix(vec3(lum), color, wallpaperTone.x);
        color = clamp(((color - 0.5) * wallpaperTone.y + 0.5) * wallpaperTone.z, 0.0, 1.0);
    }
    vec4 tint = lgGradient(uv.y, finish.x, gradientTop, gradientCenter, gradientBottom);
    color = color * (1.0 - tint.a) + tint.rgb;
    color = mix(color, finishTint, finish.y);
    if (opticalModel != 0 && hasWallpaper) {
        color = lgOpticalInkContrast(color, adaptiveContrast != 0);
    } else if (adaptiveContrast != 0) {
        color = lgClassicInkContrast(color, wallpaperLightInk != 0);
    }
    if (overlayDarken.a > 0.0) {
        color = mix(color, overlayDarken.rgb, smoothstep(1.0 - overlayDarken.a, 1.0, uv.y));
    }
    if (wallpaperLens.y > 0.0 && inside < wallpaperLens.x) {
        color = opticalModel == 0
            ? lgApplyHighlight(color, inside, normal, wallpaperLens.x, wallpaperLens.y)
            : lgOpticalEncode(lgApplyHighlight(lgOpticalDecode(color), inside, normal, wallpaperLens.x, wallpaperLens.y));
    }
    if (finish.w > 0.0) {
        color += lgGrain(uv * deviceSize, finish.w);
    }
    float materialCoverage = lgGlassCoverage(inside, wallpaperBands.x, finish.z);
    if (opticalModel == LG_RUBY_MODEL) materialCoverage *= 1.0 - opticalParameters.w;
    if (hasWallpaper && materialCoverage < 1.0) {
        vec3 sharp = texture(sharpBackdrop, clamp(sharpOffset + uv * sharpScale, 0.0, 1.0)).rgb;
        color = mix(sharp, color, materialCoverage);
    }
    return clamp(color, 0.0, 1.0);
}
