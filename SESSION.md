# Session Tracker — MineralGL

## Current build stage

**2026-12-12: Mineral Glass Settings tray highlight.** The applet centers its
existing themed button background in a square sized to the shorter tray
dimension, so a tall or wide cell does not stretch the highlight past the
icon. QML lint and an isolated Plasma applet smoke test passed. Qt Quick tests
verified centered geometry in tall, wide, and square cells, and that a press
outside the highlight still activates the full button. System installation
was not changed. At the owner's request, installed the updated QML applet as
a user-local package and recreated only its live tray instance (228 → 229);
the other 16 tray entries kept their order. Remove the user override after
a later system install ships the same fix so it does not shadow future updates.

**2026-12-11: Automatic updates in the settings module, off by default; tray shortcut on install (built, not installed).**
`install.sh` always writes the `mineralgl-update` timer and service but leaves the timer off; `MINERALGL_AUTO_UPDATE=1`
turns it on, `=0` turns it off; an update run never changes the choice. The settings module has an "Automatic
updates" checkbox under Material (Glass tab): reads `systemctl --user is-enabled`, enables/disables the timer on
Apply, greyed out when there is no timer (hand-built install). First interactive install adds `org.mineralgl.settings`
to the system tray's `extraItems` through plasmashell scripting, once (`$XDG_STATE_HOME/mineralGL/tray-offered`), and
not when the tray lists it as known but not shown (removed by the user); `MINERALGL_TRAY=0` skips it.
Verified: KCM loaded headless in a harness: greyed out without a timer; with a dummy timer, tick + Apply -> enabled,
untick + Apply -> disabled, reload shows the real state; kwinrc and kdeglobals byte-identical afterwards. Tray step on
the live session: "already there" without changes; after removing the entry it re-added it live (applet created),
config restored to the exact original afterwards. Installer on/off logic checked in six cases with systemctl stubbed.
Not done: full curl install on a fresh account. Installing this build needs `sudo cmake --install build`.

**2026-12-09: Backdrop refresh limit (built, not installed).** New setting
`BackdropRefreshRate` (Settings > Glass > Surface > "Backdrop refresh", 0 =
every frame, otherwise frames per second). Between refreshes a glass surface
is redrawn from the backdrop capture and blur it already holds, so a backdrop
that changes every frame (a 4K 60 fps video wallpaper) costs one capture and
one Kawase chain per interval instead of per frame. A surface that moved,
resized or wobbles refreshes at once; damage that arrives between refreshes is
remembered and read by one trailing repaint, so a backdrop that stops changing
ends on its final picture.
- Why: on the user's desktop the video wallpaper under glass measured 65 W /
  38% GPU busy, 56 W with the video paused, 44 W with the effect unloaded
  (RX 9070 XT, 4K at 120 Hz, 7 s averages). KWin's GPU time is not readable
  by system monitors, so the load shows under no process.
- Files: `effect/glass.kcfg`, `effect/kcm/config.ui`, `effect/effect.h`
  (`BlurRenderData::captureTimer/captureRect/pendingBackdrop`,
  `BlurEffectData::backdropScheduled`, `m_backdropInterval`), `effect/effect.cpp`
  (step 4 of `blur()` and the Kawase gate).
- Checked: builds against KWin 6.8.4; private `kwin_wayland --virtual` session
  with an animated window under a translucent one stays up at 30 fps and at
  every-frame, including a live `reconfigureEffect`. Build and test script:
  `/mnt/3cf44198-70dd-40b7-9bf2-47ee244f4c4f/AgentScratch/runs/2026-12-09-mineralgl-build`
  (`smoke.py`).
- Not yet measured in the real session (needs installing to /usr), and the
  X11 branch is compiled only on X11 builds. Uncommitted.
- Next: install, set e.g. 30 fps, measure GPU power with the video playing
  (`AgentScratch/helpers/gpuwho.py`), check how the lower backdrop rate looks.

Shown to users as **Mineral Glass** (effect name, settings shortcut, installer
messages, README). Identifiers, paths and the repository URL still say
mineralGL/liquidglass so saved settings and installs keep working. Black OpalGL
is the fresh-install material; each material keeps its own tuning
(`materials` in the stored profile); Reset to Default restores the selected
material only. Checked with a settings-module test against a private config.
Not yet seen in a logged-in session. Next: per-material factory defaults pass.


JadeGL and PatinaGL use the rebuilt material block shared with FabGUI, with
their 32 parameters in the settings module (number fields) and a per-window
seed. Built; the KWin fragment validates; rendered through the widget module
(`docs/jade-patina-widget-test.jpg`). Not installed, not pushed: needs
`sudo cmake --install build` and a look on real surfaces.


Branch `kde-theme` is the new repository layout: the KDE project at the root,
a new demo under `demo/` showing all 15 materials, `install.sh` (curl
installer, updater and daily user timer) and the approved README. Not pushed.

Verified: clean-clone build through `install.sh` in dry-run mode; the demo in
Chromium with no console errors; all three animated materials in the widget
module. Not verified: the KWin path (needs install and a fresh login), the
installer's privileged install step and the timer, SlimeGL eye roaming on the
dock. Build directory is now `build/`, not `build/kde`.

Before pushing: reboot, check the KWin surfaces, then push `kde-theme` to
`main` and enable GitHub Pages for `demo/` if it is not already on.

Milky Opal text: widgets take their ink from the material regardless of
Adaptive Contrast, and the settings module has "Match the color scheme to the
material" (kwinrc `MatchColorScheme`, default on, acts only on Apply). It runs
`mac-tahoe-theme-switch light|dark` when present, otherwise
`plasma-apply-colorscheme`, and remembers the scheme it leaves
(`SchemeBeforeDark` / `SchemeBeforeLight`) to restore it later. Built, not yet
exercised.

## Earlier stage

Branch `kde-theme` (local, not pushed, not installed) adds three animated
materials to the KDE build: SlimeGL (model 13), RiptideGL (14) and RetroGL (15).
They share FabGUI's shader cores, a host clock with a capped repaint loop in
the KWin effect, and a ticking singleton in the widget module. RetroGL's games
are `shared/retro-games.js`, run by QJSEngine. The build succeeds; the KWin
fragment shader validates as GLSL 1.40; all three rendered and animated through
the built widget module (`docs/*-test.jpg`). The KWin path has not been run:
installing needs `sudo cmake --install build/kde` and a fresh login.
`README.draft.md` is the proposed repository README, awaiting approval.

Open: Milky Opal text contrast (needs a decision on switching the colour
scheme), eye position on the dock, real toggles and dropdowns in the settings
module (switches are 0/1 number fields for now).

## Previous stage

The standalone KDE build now includes RubyGL under **mineralGL Settings →
Glass → Material**. It was rebuilt and installed under `/usr` without
publishing the local `kde/` source or changing `kwinrc`. The installed settings
module contains RubyGL; the current KWin process retained its previous binary
after a normal effect reload, so a fresh Plasma login is needed before applying
the new material.

The standalone native settings module preserved a legacy Sapphire selection and
saved/reopened all five RubyGL controls. An isolated KWin 6.8.3 Wayland run
rendered RubyGL on the RX 9070 XT. The staged upgrade contains the same tray
applet ID and the matching shared widget renderer.

RubyGL is profile `8` in the shared shader, WebGL demo, and Qt Quick package.
SapphireGL and RubyGL expose independent grain size, size randomness,
view-dependent iridescence, and embedded inclusions. RubyGL adds transparency.
WebGL pixels were verified at default and extreme settings on the RX 9070 XT
through FabGUI; the Qt shader pack was rebuilt.

The standalone KDE build is installed under `/usr`. The effect, settings
module, widget renderer and applets were rebuilt against KWin 6.8.3 on CachyOS.
The desktop session needs a sign-out and sign-in to load the new modules.

Eight mineral profiles are implemented in one shader for Qt Quick and GLSL hosts.
AmberGL now uses seeded fossil inclusions and two virtual depth layers.
The WebGL demo compares all eight profiles in one interactive page.

## What was done

- Corrected the install instructions to use absolute checkout and build paths.
  Installed the build with administrator authentication, verified the effect's
  build ID against the installed module, checked all manifest files and confirmed
  Plasma can discover the `org.mineralgl.settings` tray applet.
- Archived the previous system installation files in
  `/var/tmp/mineralgl-system.aYklGO` and moved the five older user-local widget
  copies to `~/.local/state/mineralGL/widget-backup.ONmAis` so Plasma can use the
  new system packages. Existing Plasma settings and applet IDs are preserved.
- Added the native **mineralGL** Desktop Effects entry and the
  **mineralGL Settings** tray shortcut. A private Plasma session discovered and
  enabled the shortcut through the system tray. The KCM loaded via `kcmshell6`;
  its Apply/reopen probe persisted highlight width 9% and intensity 0.65.
- Moved the desktop build into `kde/` with compositor, settings, shared widget
  renderer and 16 applets. The package keeps upstream attribution, installs
  no desktop theme or edition installer, and preserves existing applet IDs
  and material settings.
- KWin and Qt Quick share the proportional rim, blur settings and optical
  finish. Qt Quick reads the same profile for gradient, grain, tint,
  refraction, color and coverage. All applets loaded in private Plasma.
  Live profile changes rendered in the widget probe. Highlight A/B captures
  changed 93,808 pixels inside the native Plasma launcher and 18,196 pixels
  inside a translucent GTK 4 popup.
- Local evidence: [widget off](build/widget-check/widget-off.png) /
  [on](build/widget-check/widget-on.png), [Plasma launcher off](build/menu-check/plasma-menu-off.png) /
  [on](build/menu-check/plasma-menu-on.png), [GTK popup off](build/menu-check/gtk-menu-off.png) /
  [on](build/menu-check/gtk-menu-on.png).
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

- After signing back in, verify the installed effect renders in the live KWin
  session and enable the settings shortcut in the System Tray if desired.
- Check performance and appearance on additional GPUs and Qt rendering backends.
