#version 140

#define LG_SAMPLE(tex, coord) texture(tex, coord)
#define LG_OUT fragColor

#include "sdf.glsl"
#include "blur.glsl"
#include "distort.glsl"
#include "highlight.glsl"
#include "finish.glsl"

uniform sampler2D texUnit;
uniform sampler2D sharpBackdrop;
uniform sampler2D retroFrame; // RetroGL: the arcade frame, read with nearest filtering
uniform float glassReveal;
uniform mat4 colorMatrix;
uniform float offset;
uniform vec2 halfpixel;
uniform vec4 box;
uniform vec4 cornerRadius;
uniform float opacity;
uniform float rgbDriftStrength;
uniform float magnifyGlassStrength;
uniform float refractionWidth;
uniform float bevelWidth;
uniform bool dockSurface;
uniform float edgeLensDepth;
uniform bool backdropMode;
uniform int backdropCount;
uniform vec4 backdropShapes[24];   // centre xy, half size zw (background-local device px)
uniform float backdropRadii[24];
uniform float backdropGap;         // fully covered distance outside the tiles
uniform float backdropFeather;     // fade length beyond backdropGap
uniform bool backdropBlurMix;
uniform float backdropShadow;      // darkening at full coverage
uniform float backdropCurve;       // falloff exponent
uniform float backdropTopFade;     // fade below the top edge
uniform float highlightWidth;
uniform float highlightStrength;
uniform float centerOpacity;
uniform vec4 cardContrast;
uniform vec2 backgroundSize;
uniform vec4 gradientTop;
uniform vec4 gradientCenter;
uniform float gradientCenterPosition;
uniform vec4 gradientBottom;
uniform float finishFill;
uniform vec3 finishTint;
uniform bool adaptiveContrast;
uniform float grainStrength;

in vec2 uv;
in vec2 vertex;
out vec4 fragColor;

#include "optical-backdrop.glsl"
#define opticalRefraction (magnifyGlassStrength / 0.032)
#include "liquid-material.glsl"
#include "fleck-optics.glsl"
#include "gemstone-optics.glsl"
#include "opal-material.glsl"
#include "mineral-material.glsl"
#include "slime.glsl"
#include "riptide.glsl"
#include "retro.glsl"
#include "animated-material.glsl"
#include "optical-material.glsl"

void main()
{
    if (backdropMode) {
        // The backdrop and its shadow share the tile silhouette and feather.
        float dUnion = 1e6;
        for (int i = 0; i < 24; ++i) {
            if (i >= backdropCount) break;
            float r = backdropRadii[i];
            vec2 q = abs(vertex - backdropShapes[i].xy) - backdropShapes[i].zw + r;
            // Interior depth is irrelevant below the nonnegative shadow gap.
            dUnion = min(dUnion, length(max(q, 0.0)) - r);
            if (dUnion <= 0.0) break;
        }
        // Fit the outer feather into the transparent margin when the window
        // clips the requested reach. Keep the falloff anchored to the tiles.
        float reach = backdropGap + max(backdropFeather, 1.0);
        float room = max(0.0, min(vertex.x, min(backgroundSize.x - vertex.x,
                                               backgroundSize.y - vertex.y)) - 0.5);
        float outside = max(dUnion, 0.0);
        float distance = max(outside, reach * outside / max(outside + room, 0.001));
        float cover = pow(1.0 - smoothstep(backdropGap, reach, distance), backdropCurve);
        if (backdropTopFade > 0.0) {
            cover *= smoothstep(0.0, backdropTopFade, vertex.y);
        }
        if (cover <= 0.001) {
            discard;
        }
        float shadow = cover * backdropShadow;
        if (backdropBlurMix) {
            vec2 size = max(backgroundSize, vec2(1.0));
            vec2 coord = vec2(vertex.x / size.x, 1.0 - vertex.y / size.y);
            vec3 sampleColor = offset > 0.0 ? lgGaussianBlur(texUnit, halfpixel * 2.0, coord)
                                            : LG_SAMPLE(texUnit, coord).rgb;
            vec3 blurred = (vec4(sampleColor, 1.0) * colorMatrix).rgb;
            LG_OUT = vec4(blurred * cover * (1.0 - shadow), cover + shadow * (1.0 - cover)) * opacity;
        } else {
            LG_OUT = vec4(0.0, 0.0, 0.0, shadow * opacity);
        }
        return;
    }
    vec2 halfSize = blurSize * 0.5;
    vec2 localPos = uv - box.xy;

    float d = lgRoundedRectDistance(localPos, halfSize, cornerRadius);
    float mask = lgRoundedRectCoverage(d);
    if (mask <= 0.0) {
        discard;
    }

    vec2 outNorm = lgRoundedRectNormal(localPos, halfSize, cornerRadius);
    float inside = max(-d, 0.0);

    float edgeQ = lgRefractionFalloff(inside, bevelWidth, refractionWidth);

    vec2 safeBackgroundSize = max(backgroundSize, vec2(1.0));
    vec2 backgroundUV = vec2(vertex.x / safeBackgroundSize.x, 1.0 - vertex.y / safeBackgroundSize.y);
    vec2 lensCenter = vec2(box.x / safeBackgroundSize.x, 1.0 - box.y / safeBackgroundSize.y);
    vec3 col;
    if (opticalModel != 0) {
        col = lgShadeOpticalMaterial(localPos + halfSize, blurSize, d, outNorm, vertex, safeBackgroundSize,
            bevelWidth, edgeLensDepth, refractionWidth, edgeQ);
    } else {
        vec2 lensDirection = dockSurface ? lgDockLensDirection(outNorm, localPos, halfSize) : outNorm;
        vec2 lensUV = lgBevelLensUV(backgroundUV, lensDirection, safeBackgroundSize, inside,
                                   bevelWidth, edgeLensDepth, refractionWidth * (dockSurface ? 10.0 : 1.0),
                                   magnifyGlassStrength, edgeQ);
        vec2 texel = halfpixel * 2.0;
        if (offset > 0.0) {
            col = lgGaussianBlur(texUnit, texel, lensUV);
        } else {
            // Pixel-exact passthrough: snap to texel center so GL_LINEAR returns
            // the underlying texel exactly instead of a sub-pixel bilinear blend.
            vec2 snapped = (floor(lensUV / texel) + 0.5) * texel;
            col = LG_SAMPLE(texUnit, clamp(snapped, 0.0, 1.0)).rgb;
        }
        // The RGB split contributes only within the refractive rim.
        if (rgbDriftStrength > 0.0 && edgeQ > 0.0) {
            col = lgApplyRgbDrift(texUnit, col, lensUV, outNorm, safeBackgroundSize, rgbDriftStrength, edgeQ);
        }
    }
    vec4 surface = vec4(col, 1.0) * colorMatrix;
    if (gradientTop.a > 0.0 || gradientCenter.a > 0.0 || gradientBottom.a > 0.0) {
        // Frame-local geometry keeps top/bottom upright on all backends.
        // Tint changes color only: the bottom retains the same blurred glass.
        float heightFraction = clamp((localPos.y + halfSize.y) / max(blurSize.y, 1.0), 0.0, 1.0);
        // End positions collapse one segment without dividing by zero.
        float centerPosition = clamp(gradientCenterPosition, 0.0, 1.0);
        bool upper = heightFraction < centerPosition;
        vec4 start = upper ? gradientTop : gradientCenter;
        vec4 end = upper ? gradientCenter : gradientBottom;
        float segmentStart = upper ? 0.0 : centerPosition;
        float segmentLength = upper ? centerPosition : 1.0 - centerPosition;
        float t = smoothstep(0.0, 1.0,
            (heightFraction - segmentStart) / max(segmentLength, 0.000001));
        float tintAlpha = mix(start.a, end.a, t);
        vec3 tint = opticalModel == 0 ? mix(start.rgb * start.a, end.rgb * end.a, t)
            : mix(lgOpticalEncode(lgSrgbToLinear(start.rgb)) * start.a,
                  lgOpticalEncode(lgSrgbToLinear(end.rgb)) * end.a, t);
        surface.rgb = surface.rgb * (1.0 - tintAlpha) + tint;
    }
    float coverage = lgGlassCoverage(inside, bevelWidth, centerOpacity);
    vec3 fill = opticalModel == 0 ? finishTint : lgOpticalEncode(lgSrgbToLinear(finishTint));
    surface.rgb = mix(surface.rgb, fill, finishFill);
    if (opticalModel != 0) {
        surface.rgb = lgOpticalInkContrast(surface.rgb, adaptiveContrast);
    } else if (adaptiveContrast) {
        surface.rgb = lgClassicInkContrast(surface.rgb, finishTint.r < .5);
    }
    // Both passes share the settle curve. Blending a translucent tile over
    // an already revealing backdrop would apply that curve twice inside it.
    if (glassReveal < 1.0) {
        surface = mix(LG_SAMPLE(sharpBackdrop, backgroundUV), surface, glassReveal);
    }
    if (cardContrast.y > 0.0 && cardContrast.x < 1.0) {
        surface.rgb *= lgCardGain(texUnit, lensCenter, halfSize * 0.5 / safeBackgroundSize,
                                  colorMatrix, surface.rgb - (vec4(col, 1.0) * colorMatrix).rgb, cardContrast);
    }
    if (highlightStrength > 0.0 && inside < highlightWidth) {
        surface.rgb = opticalModel == 0
            ? lgApplyHighlight(surface.rgb, inside, outNorm, highlightWidth, highlightStrength)
            : lgOpticalEncode(lgApplyHighlight(lgOpticalDecode(surface.rgb), inside, outNorm, highlightWidth, highlightStrength));
    }
    if (grainStrength > 0.0) {
        surface.rgb += lgGrain(localPos + halfSize, grainStrength);
    }
    if (opticalModel == LG_RUBY_MODEL && opticalParameters.w > 0.0) {
        surface.rgb = mix(surface.rgb, LG_SAMPLE(sharpBackdrop, backgroundUV).rgb, opticalParameters.w);
    }
    LG_OUT = surface * (mask * opacity * coverage);
}
