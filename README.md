# Mineral Glass

A glass and mineral desktop theme for KDE Plasma 6. One KWin effect draws the
material behind translucent windows, panels, menus and popups; a matching Qt
Quick module draws the same material on desktop widgets. Pick a material once
and every surface follows it.

[![Fifteen Mineral Glass materials refracting the same moving backdrop](docs/demo.jpg)](https://lucipurrsdad.github.io/mineral-glass/demo/)

**[Open the live demo ↗](https://lucipurrsdad.github.io/mineral-glass/demo/)** · every material rendered in your browser by the
same shader code the desktop uses. Click one for a close-up. It needs WebGL 2.

## Materials

| Material | Look |
| --- | --- |
| Classic glass | Blur, bevel lens and rim highlight |
| LiquidGL | Thick liquid lens with specular light |
| Milky OpalGL, Black OpalGL | Play-of-colour flecks over a light or dark body |
| JadeGL | Celadon translucency and cloudy fibres |
| PatinaGL | Copper under blue-green verdigris |
| SapphireGL, RubyGL | Crystal zoning, facets, iridescence and inclusions |
| AmberGL | Honey resin with twigs, insects and bubbles at two depths |
| LabradoriteGL | Directional spectral flash in dark slate |
| ObsidianGL | Dark volcanic glass with a polished rim |
| FluoriteGL | Lavender, mint and blue strata |
| AgateGL | Curved ivory and honey bands |
| SlimeGL (animated) | Swirling ectoplasm with drips, bubbles and a pair of eyes that wander along the dock |
| RiptideGL (animated) | Ocean surface with waves, caustics, foam, wildlife and weather |
| RetroGL (animated) | Eight miniature games that play themselves, with 1-bit or 2-bit palettes and CRT effects |

SlimeGL has four presets, RiptideGL five (Tropical Lagoon, Open Ocean,
Midnight Ocean, Raging Riptide, Glassy Sea) and RetroGL four. RetroGL's games
(space shooter, platformer, racing, dungeon crawler, pong, survivors-like, city
builder, artillery) are simulations run at 15 steps per second, not recordings. Animated materials repaint the
surfaces they cover at their update rate, 30 per second by default, and stop
when animation is switched off.

## What is in the box

- **KWin effect** (`liquidglass`, listed as *Mineral Glass* in Desktop Effects):
  backdrop capture, Dual Kawase blur, rounded and squircle masks, and the
  material shaders.
- **Settings module**: material, blur, refraction, highlight, colour and tint,
  per-surface calibration, and the controls of the selected material.
- **Widget module** (`org.mineralgl`): `LiquidGlass`, `TextGlass`,
  `WidgetColors` and friends, for widgets that refract the wallpaper, including
  video wallpapers.
- **Desktop widgets**: calendar, analog and digital clocks, world clocks, now
  playing, photos, timer, weather and system load.
- **Tray shortcut** that opens the settings module.
- **Live demo** (`demo/`): a static page that renders every material with
  WebGL 2.

## Requirements

- KDE Plasma 6 with KWin 6.6 or newer. The mineral, liquid and animated
  materials need the KWin 6.8 Wayland colour pipeline; older versions and X11
  draw Classic glass.
- To build: CMake, a C++20 compiler, KDE Frameworks 6 with ECM, Qt 6 with
  ShaderTools, KDecoration3, libepoxy, XCB/X11 development files, Python 3.

Developed on CachyOS with Plasma 6.8 and an AMD Radeon RX 9070 XT.

## Install and update

```sh
curl -fsSL https://raw.githubusercontent.com/LucipurrsDad/mineral-glass/main/install.sh | bash
```

The same line installs and updates. It keeps a checkout under
`~/.local/share/mineralGL/src`, builds it as your user, and installs to `/usr`,
which asks for your password once. Log out and back in so KWin and Plasma load
the new modules, then open **System Settings → Desktop Effects → Mineral Glass**.

### Automatic updates

Automatic updates are **off** until you turn them on. Open **System Settings →
Desktop Effects → Mineral Glass** and tick **Automatic updates** (on the Glass
tab, under Material), then Apply. The installer sets up the daily check, a
systemd user timer, and leaves it switched off.

When it is on and `main` has a new commit, the update is built in the
background and then installed. Because the install writes to `/usr`, you get one
authentication prompt; if you cancel it, the installed version stays and it asks
again the next day. A build that fails changes nothing. An update takes effect
at your next login. Updating never changes your choice.

From a terminal:

```sh
systemctl --user enable --now mineralgl-update.timer    # turn on
systemctl --user disable --now mineralgl-update.timer   # turn off
systemctl --user list-timers mineralgl-update.timer     # see the next check
~/.local/share/mineralGL/update.sh --check              # is there an update?
```

To turn them on while installing, run the installer with `MINERALGL_AUTO_UPDATE=1`
(`=0` turns them off on an existing install):

```sh
curl -fsSL https://raw.githubusercontent.com/LucipurrsDad/mineral-glass/main/install.sh | MINERALGL_AUTO_UPDATE=1 bash
```

Automatic updates run whatever is on this repository's `main` branch on your
machine. Leave them off if you would rather read a change before installing it.

The checkbox is greyed out if Mineral Glass was built and installed by hand
(below): there is no update timer then.

### System tray shortcut

The first install adds **Mineral Glass Settings** to your system tray, a
one-click shortcut to the settings module. It is added once: if you remove it
from the tray, later updates leave it out. Install with `MINERALGL_TRAY=0` to
skip it. To add it yourself: right-click the tray → **Configure System Tray** →
Entries → Mineral Glass Settings.

### Build it yourself

```sh
git clone https://github.com/LucipurrsDad/mineral-glass.git
cd mineral-glass
cmake -S . -B build -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
sudo cmake --install build
```

Plasma prefers widgets under `~/.local/share/plasma/plasmoids` to system
copies. If you have older copies with the same package IDs, move them out of
that directory first.

## Use

- **Glass** tab: material, blur, refraction, highlight.
- **Color & tint** tab: gradient, tone, grain.
- **Material detail** tab: the controls of the selected material, and presets
  for SlimeGL, RiptideGL and RetroGL.
- **Apply** updates KWin surfaces and every desktop widget.

KWin can only style surfaces that are translucent. An application with an
opaque background keeps its own look. The install does not select a global
Qt or GTK theme.

## Settings

- **Black OpalGL** is the material of a fresh install. Settings saved before
  the materials existed keep the classic glass they had.
- **Each material keeps its own tuning.** Switching material stores the glass
  values, geometry and parameters of the one you leave and brings back those of
  the one you pick. A material you have not tuned yet starts from what is on
  screen.
- **Reset to Default** restores the selected material only. The other
  materials, window rules, corner radii and calibration multipliers stay.

## Known limits

- The glass cannot recolour text drawn by panels and applications; that text
  belongs to the colour scheme. With **Match the color scheme to the material**
  on (the default), applying a light material such as Milky OpalGL switches the
  desktop to a light scheme, and a dark material switches it back to the scheme
  you had. It acts only when you press Apply. Desktop widgets always pick dark
  or light text from the material.
- Animated materials cost a repaint of each covered surface per update.

## Credits

Mineral Glass stands on other people's work. Thank you to:

- **Lester Cordero Murillo** for
  [macos-tahoe-liquid-kde](https://github.com/lestercorderomurillo/macos-tahoe-liquid-kde),
  the Plasma shell this effect and its settings module grew out of.
- **Jack Faith (jaxparrow07)** for
  [liquidglass-kde-widgets](https://github.com/jaxparrow07/liquidglass-kde-widgets),
  the source of the desktop widgets. The Photos widget includes work by
  **RoxasYTB**.
- **taj-ny** for
  [kwin-effects-forceblur](https://github.com/taj-ny/kwin-effects-forceblur)
  and **4v3ngR** for
  [kwin-effects-glass](https://github.com/4v3ngR/kwin-effects-glass), the
  forks of the Plasma blur effect that the compositor code builds on.
- **The KDE community** for KWin and its Blur effect. The original copyright
  headers (Fredrik Höglund, Cédric Borgese, Philipp Knechtges, Alex Nemeth,
  Vlad Zahorodnii and others) are kept in the source.
- **NaughtyDuk** for [liquidGL](https://github.com/naughtyduk/liquidGL), the
  basis of the LiquidGL material (MIT; terms are in
  `effect/shaders/liquid-material.glsl`).
- [FabGUI](https://github.com/LucipurrsDad/FabGUI) and
  [opalGL](https://github.com/LucipurrsDad/opalGL), where the opal, mineral,
  SlimeGL, RiptideGL and RetroGL shaders are developed and previewed in a browser.

See [NOTICE.md](NOTICE.md) for the exact upstream revisions.

## Contributing

Issues and pull requests are welcome.

- Say which Plasma, KWin and Qt versions, GPU and driver you tested on, and
  whether the session is Wayland or X11.
- A new material appends its key to `effect/materialmodels.h`; saved settings
  store keys, so existing entries keep their order. Shader code shared by KWin
  and the widgets must compile as GLSL 1.40, GLSL ES 3.00 and Vulkan-style
  GLSL 4.40.
- The SlimeGL, RiptideGL and RetroGL shader cores and `shared/retro-games.js`
  are shared with FabGUI. Change them there and copy the file, so both stay
  identical. `demo/sync-from-fabgui.sh` refreshes the demo's copies.
- Keep upstream copyright headers and add yours to files you change.

## License

The project as a whole is GPL-3.0: the effect, settings module and widgets are
built on GPL code from KDE and the projects credited above, and stay under it.

The parts written for Mineral Glass alone are AGPL-3.0-or-later, as marked in
their headers: the SlimeGL, RiptideGL and RetroGL shader cores and their host
(`effect/shaders/slime.glsl`, `riptide.glsl`, `retro.glsl`,
`animated-material.glsl`), `effect/materialclock.h`, the RetroGL games and
runner under `shared/`, `install.sh` and the files under `demo/`. GPL-3 and
AGPL-3 are written to be combined; a build that includes these files carries
the AGPL's extra condition, that a modified version offered over a network
must offer its source. For a desktop effect that changes nothing in practice.

License texts: [LICENSE](LICENSE) (GPL-3.0), `licenses/AGPL-3.0.txt`, and
`licenses/GPL-2.0.txt` for imported KWin code under GPL-2.0-or-later. The
LiquidGL material carries NaughtyDuk's MIT notice. No Apple fonts, desktop
themes, launchers or installers are part of this project.
