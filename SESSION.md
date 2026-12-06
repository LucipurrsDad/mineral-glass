# Session Tracker — MineralGL

## Current build stage

RubyGL is profile `8` in the shared shader, WebGL demo, and Qt Quick package.
SapphireGL and RubyGL expose independent grain size, size randomness,
view-dependent iridescence, and embedded inclusions. RubyGL adds transparency.
WebGL pixels were verified at default and extreme settings on the RX 9070 XT
through FabGUI; the Qt shader pack was rebuilt.

Eight mineral profiles are implemented in one shader for Qt Quick and GLSL hosts.
AmberGL now uses seeded fossil inclusions and two virtual depth layers.
The WebGL demo compares all eight profiles in one interactive page.

## What was done

- Replaced AmberGL's specks with twigs, rare segmented insects, angular chips,
  refractive bubbles, leaves, and fibers. Added density (including Off), size,
  and depth controls to its Qt component and the FabGUI Glass pane. Adjusted
  the honey/cognac substrate and its luminance compression for white UI text.
- Rebuilt the QSB, validated SPIR-V, and checked the new Qt material with
  frozen frames, density Off, size/depth changes, refraction, and angle-dependent
  parallax that disappears at zero inclusion depth.
  The GPU measured 0.093 ms off, 0.136 ms default, and 0.163 ms at maximum
  settings for the isolated 1080p material draw on an RX 9070 XT.
- Built JadeGL, PatinaGL, SapphireGL, AmberGL, LabradoriteGL, ObsidianGL,
  FluoriteGL, and AgateGL with shared refraction and distinct optical structures.
- Added the native QML component, compiled QSB, and per-mineral demo commands.
  Captured all eight profiles and line motion in Qt Quick Vulkan; QML lint and
  SPIR-V validation passed.
- Integrated MineralGL into FabGUI's Glass picker. Chromium verified all eight
  choices, shader reuse, contrast handling, preset restoration, and persistence.
  Measured 0.078–0.102 ms per 1080p draw on an RX 9070 XT, without presentation.
- Prepared the standalone source, preview, and compiled shader pack for the
  initial GitHub repository.
- Added a README animation and a browser demo with a shared live backdrop,
  a close-up picker, and the production GLSL and profile IDs.

## Next steps

- Check performance and appearance on additional GPUs and Qt rendering backends.
