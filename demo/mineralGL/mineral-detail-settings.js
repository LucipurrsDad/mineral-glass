const percent = (value) => `${Math.round(value * 100)}%`;
const pixels = (value) => `${Number(value).toFixed(value < 10 ? 1 : 0)} px`;
const between = (low, high) => (value) => value < .34 ? low : value > .66 ? high : "Balanced";

// JadeGL and PatinaGL controls. Order and packing follow the MineralDetail
// block in mineral.glsl; names are stored with the other appearance settings.
export const jadeRanges = {
  jadeStone: [
    ["jadeHue", "jadeHue", "Primary green hue", 0, 1, .01, .5, between("Apple green", "Blue green")],
    ["jadeSaturation", "jadeSaturation", "Green saturation", 0, 2, .01, 1, percent],
    ["jadeMilk", "jadeMilk", "Milky white color", 0, 1, .01, .5, between("Warm ivory", "Cool white")],
    ["jadeWhiteCoverage", "jadeWhiteCoverage", "White mineral coverage", 0, 1, .01, .42, percent],
    ["jadeSharpness", "jadeSharpness", "Mineral boundary sharpness", 0, 1, .01, .62, percent],
    ["jadeVeins", "jadeVeins", "Vein intensity", 0, 1, .01, .5, percent],
  ],
  jadeInclusions: [
    ["jadeInclusionTone", "jadeInclusionTone", "Dark inclusion color", 0, 1, .01, .5, between("Moss", "Pine")],
    ["jadeInclusionDensity", "jadeInclusionDensity", "Inclusion density", 0, 1, .01, .5, (value) => value === 0 ? "Off" : percent(value)],
    ["jadeInclusionSize", "jadeInclusionSize", "Inclusion size", 0, 1, .01, .5, percent],
    ["jadeInclusionComplexity", "jadeInclusionComplexity", "Inclusion complexity", 0, 1, .01, .6, percent],
    ["jadeDepth", "jadeDepth", "Internal depth", 0, 1, .01, .6, percent],
  ],
  jadeGlass: [
    ["jadeTranslucency", "jadeTranslucency", "Translucency", 0, 1, .01, .55, percent],
    ["jadeScattering", "jadeScattering", "Light scattering", 0, 1, .01, .5, percent],
    ["jadePolish", "jadePolish", "Surface polish", 0, 1, .01, .6, percent],
    ["jadeOpacity", "jadeOpacity", "Material opacity", 0, 1, .01, .88, percent],
    ["jadeRefraction", "jadeRefraction", "Refraction", 0, 2, .01, 1, percent],
    ["jadeFrost", "jadeFrost", "Frost", 0, 12, .1, 0, pixels],
  ],
};

export const patinaRanges = {
  patinaSurface: [
    ["patinaCoverage", "patinaCoverage", "Patina coverage", 0, 1, .01, .58, percent],
    ["patinaPattern", "patinaPattern", "Large-scale pattern size", 40, 260, 1, 120, pixels],
    ["patinaSharpness", "patinaSharpness", "Boundary sharpness", 0, 1, .01, .72, percent],
    ["patinaComplexity", "patinaComplexity", "Boundary complexity", 0, 1, .01, .7, percent],
    ["patinaRelief", "patinaRelief", "Surface relief", 0, 1, .01, .55, percent],
  ],
  patinaDeposits: [
    ["patinaHue", "patinaHue", "Patina color", 0, 1, .01, .5, between("Verdigris green", "Turquoise blue")],
    ["patinaPale", "patinaPale", "Pale mineral deposits", 0, 1, .01, .45, percent],
    ["patinaGrain", "patinaGrain", "Fine grain intensity", 0, 1, .01, .55, percent],
    ["patinaGrainScale", "patinaGrainScale", "Grain scale", 1, 8, .1, 2.6, pixels],
    ["patinaRoughness", "patinaRoughness", "Patina roughness", 0, 1, .01, .7, percent],
  ],
  patinaMetal: [
    ["patinaCopper", "patinaCopper", "Copper color", 0, 1, .01, .5, between("Red copper", "Golden bronze")],
    ["patinaReflectivity", "patinaReflectivity", "Copper reflectivity", 0, 1, .01, .6, percent],
    ["patinaOpacity", "patinaOpacity", "Material opacity", 0, 1, .01, .9, percent],
    ["patinaRefraction", "patinaRefraction", "Background refraction", 0, 2, .01, 1, percent],
    ["patinaFrost", "patinaFrost", "Frost", 0, 12, .1, 0, pixels],
  ],
};

// The 20 floats of MineralDetail for a profile, or null when it has none.
export function mineralDetail(settings) {
  const s = settings;
  if (s.mineralProfile === "jade") {
    return [s.jadeHue, s.jadeMilk, s.jadeInclusionTone, s.jadeWhiteCoverage,
      s.jadeInclusionDensity, s.jadeInclusionSize, s.jadeInclusionComplexity, s.jadeSharpness,
      s.jadeVeins, s.jadeDepth, s.jadeTranslucency, s.jadeScattering,
      s.jadeOpacity, s.jadeRefraction, s.jadeFrost, 0,
      s.jadeSaturation, s.jadePolish, 0, 0];
  }
  if (s.mineralProfile === "patina") {
    return [s.patinaCoverage, s.patinaCopper, s.patinaHue, s.patinaPale,
      s.patinaGrain, s.patinaGrainScale, s.patinaPattern, s.patinaSharpness,
      s.patinaComplexity, s.patinaRelief, s.patinaReflectivity, s.patinaRoughness,
      s.patinaOpacity, s.patinaRefraction, s.patinaFrost, 0,
      0, 0, 0, 0];
  }
  return null;
}
