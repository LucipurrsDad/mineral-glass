# MineralGL

Nine GPU-rendered minerals. Each shares a refraction pass but has its own substrate, grain or banding, wavelength-dependent absorption, and polished-edge response. The reference lines are sampled from an actual moving backdrop.

## KDE Plasma

[mineralGL for KDE](kde/README.md) brings liquid glass and the mineral materials to KWin and the bundled desktop widgets. Manage the shared material in **Desktop Effects → mineralGL** or use the **mineralGL Settings** tray shortcut.

## Live demo

[![All eight MineralGL materials refract the same moving backdrop, rendered by the MineralGL shader](demo/preview.webp)](https://lucipurrsdad.github.io/mineralGL/demo/)

**[Open the interactive demo ↗](https://lucipurrsdad.github.io/mineralGL/demo/)** · Compare all nine materials, pick one for a close-up, or move refraction to zero for a straight-line comparison. Runs in a WebGL 2 browser.

| Material | What to look for |
| --- | --- |
| **JadeGL — Milky Jade** | Celadon translucency, cloudy fibers, and soft scattering. |
| **PatinaGL — Living Copper** | Warm copper under mottled blue-green verdigris. |
| **SapphireGL — Crystalline Sapphire** | Blue crystal zoning and irregular angular inclusions. |
| **AmberGL — Fossilized Resin** | Honey and cognac resin with suspended twigs, occasional insects, mineral chips, bubbles, and plant debris. |
| **LabradoriteGL — Spectral Flash** | Directional blue-green flashes in dark slate. |
| **ObsidianGL — Volcanic Glass** | A dark, low-scatter body with faint flow lines and a polished rim. |
| **FluoriteGL — Layered Crystal** | Lavender, mint, and blue crystal strata with alternating transmission. |
| **AgateGL — Banded Mineral** | Curved ivory and honey bands with translucent seams. |
| **RubyGL — Crystalline Ruby** | Burgundy corundum with crimson absorption, scarlet facets, and pink-red glints. |

### SapphireGL and RubyGL controls

Grain Size (`grainSize`, 0.5–1.5) scales individual flecks without moving their centers. Grain Size Randomness (`grainSizeRandomness`, 0–1) widens the size variation around that scale using a fixed seed. Iridescence (`iridescence`, 0–1) adds color shifts as `viewAngle` changes; zero leaves the base crystal facets. Inclusions (`inclusions`, 0–1) adds two embedded layers of small chips, pinpoints, and needles. At zero their sampling is skipped. RubyGL also exposes `transparency` (0–1), which fades the material into its backdrop.

### AmberGL inclusions

In FabGUI, select **AmberGL** to adjust **Inclusion density**, **Inclusion size**, and **Inclusion depth**. Set density to **Off** for clear resin. The QML properties are `inclusionDensity` (0–2, default 1), `inclusionSize` (0.5–1.55, default 1), and `inclusionDepth` (0–1, default 0.72). Depth increases the separation, softness, attenuation, and parallax of the two virtual layers.

The inclusions are seeded in material-local pixels. Rare insects have segmented bodies and six articulated legs; more common debris includes tapered twigs, leaf fragments and fibers. Bubbles displace the actual backdrop sample and add a directionally lit rim. Neither the positions nor the silhouettes depend on time or the backdrop.

## Integration

For Qt Quick, include `qt/MineralMaterial.qml` and `qt/mineral.frag.qsb` in the same directory or resource prefix. Bind `backdrop` to a shared, opaque texture provider (for example, `ShaderEffectSource`), `backdropOrigin` to the pane's top-left in that texture's logical coordinates, and `profile` to an enum such as `MineralMaterial.Labradorite`. Set `refraction: 0` for an unbent comparison. Hosts can supply a changing `viewAngle` to shift Labradorite's flash or show AmberGL's depth parallax as the view changes. Use `foreground` for text.

For native development, `qml6 qt/Preview.qml` opens the profile picker with Qt 6.5+ and Qt Quick Controls. Append `-- amber` (or another [profile key](web/profiles.js)) to open a specific material. In FabGUI the same profiles are available under **Appearance → Glass → Mineral**.

```bash
qsb --qsbversion 64 --glsl '300 es,150' --hlsl 50 --msl 12 \
  -o qt/mineral.frag.qsb qt/mineral.frag
```

For WebGL 2 / GLES 3 or other GLSL hosts, append [`shaders/mineral.glsl`](shaders/mineral.glsl) after defining `vec3 sampleMineralBackdrop(vec2 uv)`. Bind a separate, opaque scene texture and correct y orientation in that function. Call `shadeMineral(localPx, halfPanePx, radiusPx, backdropPx, backdropSizePx, profileId, refraction, viewAngle)` in your fragment entry point. Use straight-alpha blending or premultiply the returned RGB for a premultiplied host. Use the stable IDs in [`web/profiles.js`](web/profiles.js): RubyGL is appended as ID `8`.

To override AmberGL's defaults in GLSL, pass a final `vec3(density, size, depth)` argument to `shadeMineral`. The existing overload keeps the defaults.

To set the gemstone controls, pass the Amber settings followed by `vec4(grainSize, grainSizeRandomness, iridescence, inclusions)` and Ruby transparency. The original overloads remain available.

## Performance

One 1920×1080 material draw against a precomposed texture, excluding backdrop generation and presentation. Median of 30 Chromium WebGL 2 GPU timer queries on an AMD Radeon RX 9070 XT (Mesa radeonsi / ANGLE), after eight warm-up draws for AmberGL and four for the other profiles.

| Material | Median GPU draw |
| --- | ---: |
| JadeGL | 0.090 ms |
| PatinaGL | 0.091 ms |
| SapphireGL | 0.095 ms |
| AmberGL (default inclusions) | 0.136 ms |
| LabradoriteGL | 0.099 ms |
| ObsidianGL | 0.078 ms |
| FluoriteGL | 0.085 ms |
| AgateGL | 0.102 ms |

Obsidian reads the backdrop once; the scattering profiles read it up to three times. The demo animates only the reference lines. The material has no internal frame timer.

AmberGL measured **0.093 ms** with inclusions off and **0.163 ms** with all three inclusion controls at maximum. The inclusion pass rejects empty cells and pixels outside a silhouette's bounds; bubbles reuse the existing backdrop reads.

GPL-3.0; see [LICENSE](LICENSE).
