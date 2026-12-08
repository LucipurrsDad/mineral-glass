const percent = (value) => `${Math.round(value * 100)}%`;
const pixels = (value) => `${Math.round(value)} px`;
const degrees = (value) => `${Math.round(value)}°`;

// Names are stored alongside the other material profiles and custom presets.
export const riptideRanges = {
  oceanOptics: [
    ["oceanTransparency", "oceanTransparency", "Transparency", 0, 1, .01, .42, percent],
    ["oceanRefraction", "oceanRefraction", "Refraction", 0, 1, .01, 0, percent],
    ["oceanDepth", "oceanDepth", "Water Depth", 0, 1, .01, .56, percent],
    ["oceanClarity", "oceanClarity", "Water Clarity", 0, 1, .01, .70, percent],
    ["oceanColor", "oceanColor", "Water Color (turquoise to indigo)", 0, 1, .01, .48, percent],
    ["oceanReflection", "oceanReflection", "Reflection Strength", 0, 1, .01, .60, percent],
    ["oceanRoughness", "oceanRoughness", "Surface Roughness", 0, 1, .01, .31, percent],
  ],
  oceanWaves: [
    ["oceanMotion", "oceanMotion", "Ocean Motion", 0, 2, .01, .66, percent],
    ["oceanWaveHeight", "oceanWaveHeight", "Wave Height", 0, 1, .01, .56, percent],
    ["oceanWaveScale", "oceanWaveScale", "Wave Scale", 28, 152, 1, 76, pixels],
    ["oceanSteepness", "oceanSteepness", "Wave Steepness", 0, 1, .01, .46, percent],
    ["oceanCurrentSpeed", "oceanCurrentSpeed", "Current Speed", 0, 2, .01, .52, percent],
    ["oceanCurrentDirection", "oceanCurrentDirection", "Current Direction", 0, 360, 1, 28, degrees],
    ["oceanTurbulence", "oceanTurbulence", "Turbulence", 0, 1, .01, .40, percent],
    ["oceanRipples", "oceanRipples", "Ripples", 0, 1, .01, .56, percent],
  ],
  oceanUnderwater: [
    ["oceanCaustics", "oceanCaustics", "Caustic Intensity", 0, 1, .01, .56, percent],
    ["oceanCausticScale", "oceanCausticScale", "Caustic Scale", 15, 126, 1, 49, pixels],
    ["oceanCausticMotion", "oceanCausticMotion", "Caustic Motion", 0, 2, .01, .54, percent],
  ],
  oceanWildlifeSettings: [
    ["oceanWildlifeDensity", "oceanWildlifeDensity", "Wildlife Density", 0, 1, .01, .56, percent],
  ],
  oceanPlankton: [
    ["oceanPlanktonDensity", "oceanPlanktonDensity", "Plankton Density", 0, 1, .01, .36, percent],
    ["oceanPlanktonGlow", "oceanPlanktonGlow", "Plankton Glow", 0, 1, .01, .46, percent],
  ],
  oceanEnvironment: [
    ["oceanFoamDensity", "oceanFoamDensity", "Seafoam Density", 0, 1, .01, .43, percent],
    ["oceanFoamIntensity", "oceanFoamIntensity", "Seafoam Intensity", 0, 1, .01, .61, percent],
    ["oceanSunlight", "oceanSunlight", "Sunlight", 0, 1, .01, .65, percent],
    ["oceanMoonlight", "oceanMoonlight", "Moonlight", 0, 1, .01, 0, percent],
    ["oceanLightDirection", "oceanLightDirection", "Light Direction", 0, 360, 1, 232, degrees],
  ],
  oceanLightningSettings: [
    ["oceanLightningFrequency", "oceanLightningFrequency", "Lightning Frequency", 0, 1, .01, .46, percent],
    ["oceanLightningIntensity", "oceanLightningIntensity", "Lightning Intensity", 0, 1, .01, .42, percent],
  ],
};

export const riptideChecks = {
  riptideAnimated: true, oceanWildlife: true, oceanBioluminescence: false, oceanLightning: false,
};

export const riptidePresets = [
  ["Tropical Lagoon", { oceanDepth: .10, oceanClarity: .95, oceanColor: .03, oceanTransparency: .47,
    oceanWaveHeight: .35, oceanWaveScale: 84, oceanSteepness: .3, oceanMotion: .59,
    oceanTurbulence: .19, oceanRipples: .38, oceanCaustics: .92, oceanCausticScale: 43,
    oceanSunlight: .94, oceanFoamDensity: .11, oceanReflection: .49 }],
  ["Open Ocean", {}],
  ["Midnight Ocean", { oceanDepth: .73, oceanColor: .81, oceanTransparency: .22, oceanClarity: .54,
    oceanSunlight: .04, oceanMoonlight: .84, oceanReflection: .76, oceanRoughness: .25, oceanMotion: .52,
    oceanWaveScale: 96, oceanWaveHeight: .51, oceanCaustics: .27, oceanFoamDensity: .24,
    oceanWildlife: false, oceanBioluminescence: true, oceanPlanktonDensity: .47, oceanPlanktonGlow: .78 }],
  ["Raging Riptide", { oceanDepth: .77, oceanColor: .37, oceanTransparency: .19, oceanRefraction: .48,
    oceanClarity: .34, oceanSunlight: .22, oceanMoonlight: .31, oceanReflection: .77, oceanRoughness: .57,
    oceanMotion: 1.08, oceanWaveHeight: 1, oceanWaveScale: 61, oceanSteepness: .91, oceanCurrentSpeed: 1.2,
    oceanTurbulence: .91, oceanRipples: .84, oceanFoamDensity: .92, oceanFoamIntensity: .88,
    oceanCaustics: .24, oceanWildlife: false, oceanLightning: true }],
  ["Glassy Sea", { oceanDepth: .38, oceanColor: .49, oceanTransparency: .49, oceanClarity: .81,
    oceanMotion: .29, oceanWaveHeight: .31, oceanWaveScale: 145, oceanSteepness: .16,
    oceanTurbulence: .05, oceanCurrentSpeed: .19, oceanRipples: .09, oceanFoamDensity: 0,
    oceanReflection: .94, oceanRoughness: .06, oceanCaustics: .30, oceanWildlifeDensity: .27 }],
].map(([name, values]) => [name, { mineralProfile: "riptide", ...values }]);
