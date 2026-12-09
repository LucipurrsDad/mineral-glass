// SPDX-License-Identifier: GPL-3.0-or-later
const int LG_RUBY_MODEL = RUBY + 4;

vec3 lgShadeOpticalMaterial(vec2 localDevice, vec2 sizeDevice, float d, vec2 normal,
                           vec2 backdropDevice, vec2 backdropSize, float bevelDevice,
                           float bezelDevice, float refractionDevice, float edgeWeight)
{
    float pixelWidth = 1.0 / opticalScale;
    vec2 local = localDevice * pixelWidth;
    vec2 screen = backdropDevice * pixelWidth;
    vec2 screenSize = backdropSize * pixelWidth;
    float bevel = bevelDevice * pixelWidth;
    float bezel = bezelDevice * pixelWidth;
    vec2 chromaticOffset = normal * (rgbDriftStrength * edgeWeight) / backdropSize;
    float refractionBand = refractionDevice > 0.0
        ? 1.0 - smoothstep(0.0, refractionDevice, max(-d, 0.0)) : 0.0;
    d *= pixelWidth;
    if (opticalModel == 1) {
        return shadeLiquid(local, sizeDevice * pixelWidth, d, normal, screen, screenSize, bevel,
                           bezel, refractionDevice * pixelWidth, chromaticOffset);
    }
    if (opticalModel == 2 || opticalModel == 3) {
        float night = opticalModel == 3 ? 1.0 : 0.0;
        OpalMaterial preset = OpalMaterial(vec4(1.0, 1.0, 1.0, night), opticalParameters, opticalDetail,
            vec4(opticalSurface.xy, bevel, opticalSurface.w));
        preset.optics.z *= opticalRefraction;
        return lgOpticalEncode(shadeOpal(local, d, normal, pixelWidth, screen, screenSize, preset,
            refractionBand, bezel, chromaticOffset, opticalFlecks, opticalGemstone));
    }
    if (lgAnimatedModel(opticalModel)) {
        return lgOpticalEncode(lgShadeAnimatedMaterial(local, sizeDevice * pixelWidth, d, normal,
            screen, screenSize, pixelWidth));
    }
    // The MineralGL profile constants begin at 0 (Jade), after the compositor's
    // original Acrylic, Liquid and the two Opal entries.
    return lgOpticalEncode(shadeMineral(local, d, normal, pixelWidth, screen, screenSize, opticalModel - 4,
        bevel, refractionBand, bezel, chromaticOffset, opticalParameters.x * opticalRefraction,
        opticalParameters.y, opticalDetail.xyz, opticalFlecks, opticalGemstone, mod(opticalHost[0].w, 64.0),
        MineralDetail(opticalDetail, opticalSurface, opticalFlecks, opticalGemstone, opticalExtra)));
}

vec3 lgOpticalInkContrast(vec3 encoded, bool protectInk)
{
    // KWin does not own the client's text. Adapt the glass gently to the
    // existing foreground polarity without bleaching the material to gray.
    vec3 c = lgOpticalDecode(encoded);
    float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
    if (protectInk && opticalLightInk) {
        c *= min(1.0, 0.18 / max(lum, 0.001));
    } else if (protectInk) {
        // An affine lift protects dark ink while retaining contrast between
        // resin layers, inclusions and the moving backdrop in the shadows.
        c = 0.22 + 0.78 * c;
    }
    if (opticalModel >= 4 && opticalModel <= LG_RUBY_MODEL && opticalParameters.z != 0.0) {
        // Mix the tint in reference-white space without changing the surface
        // alpha. Keep some of the original color and respect the ink limits.
        float adjustment = opticalParameters.z;
        float target = adjustment < 0.0 ? (opticalLightInk ? 0.0 : 0.22) : (opticalLightInk ? 0.18 : 1.0);
        c = mix(c, vec3(target), 0.8 * abs(adjustment));
    }
    return lgOpticalEncode(c);
}
