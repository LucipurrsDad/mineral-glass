// Crystal IDs match mineral.glsl; animated profiles have their own shaders.
export const minerals = [
  { key: "jade", name: "JadeGL", variant: "Milky Jade", light: true },
  { key: "patina", name: "PatinaGL", variant: "Living Copper", light: false },
  { key: "sapphire", name: "SapphireGL", variant: "Crystalline Sapphire", light: false },
  { key: "amber", name: "AmberGL", variant: "Fossilized Resin", light: false },
  { key: "labradorite", name: "LabradoriteGL", variant: "Spectral Flash", light: false },
  { key: "obsidian", name: "ObsidianGL", variant: "Volcanic Glass", light: false },
  { key: "fluorite", name: "FluoriteGL", variant: "Layered Crystal", light: true },
  { key: "agate", name: "AgateGL", variant: "Banded Mineral", light: true },
  { key: "ruby", name: "RubyGL", variant: "Crystalline Ruby", light: false },
  { key: "slime", name: "SlimeGL", variant: "Living Ectoplasm", light: false, renderer: "slime" },
  { key: "riptide", name: "RiptideGL", variant: "Living Ocean", light: false, renderer: "riptide" },
  { key: "retro", name: "RetroGL", variant: "An Arcade Inside", light: false, renderer: "retro" },
].map((profile, id) => ({ ...profile, id }));

export const mineralByKey = new Map(minerals.map(profile => [profile.key, profile]));

export function materialRenderer({ material, mineralProfile }) {
  return material === "mineral" ? mineralByKey.get(mineralProfile)?.renderer ?? material : material;
}

export const amberInclusionDefaults = Object.freeze({ density: 1, size: 1, depth: .72 });
