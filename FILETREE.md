# File tree

```text
mineralGL/
├── README.md                Materials, install and update, credits, contributing
├── NOTICE.md                Upstream sources and revisions
├── LICENSE                  GNU GPL v3
├── licenses/                GPL-2.0 for imported KWin code, AGPL-3.0 for Mineral Glass's own files
├── SESSION.md               Development and validation notes
├── FILETREE.md              This file
├── install.sh               Installer and updater (curl one-liner, daily timer off by default, tray shortcut)
├── CMakeLists.txt           Plasma build and install entry point
├── docs/                    Demo screenshot and test renders
├── demo/                    Live WebGL demo of every material (GitHub Pages)
│   ├── index.html           Page and layout
│   ├── demo.js              Tiles, backdrop art, settings and the frame loop
│   ├── sync-from-fabgui.sh  Refreshes the files below from a FabGUI checkout
│   ├── liquidGL/fabgui-glass.js  FabGUI's WebGL renderer
│   ├── mineralGL/           Profiles, settings, games and shader cores
│   └── opalGL/opal.glsl     Opal shader core
├── effect/                  KWin effect
│   ├── effect.{cpp,h}       Backdrop capture, masks, material rendering, animation loop
│   ├── materialmodels.h     Material keys, parameters, presets and uniform packing
│   ├── materialclock.h      Phases, lightning, eye poses and eye roaming
│   ├── componentmaterials.h Shared profile, migration and surface classification
│   ├── materialfinish.h, wallpaperoptics.h, surfaceoptics.h, blursettings.h
│   ├── presets.json, glass.kcfg, glassconfig.kcfgc, metadata.json, liquidglass.qrc
│   ├── kcm/                 Settings module
│   └── shaders/             Blur, optics and material GLSL
│       ├── slime.glsl, riptide.glsl, retro.glsl  Animated cores shared with FabGUI
│       └── animated-material.glsl  Host for the animated cores
├── shared/
│   ├── wallpapersettings.{cpp,h}  Live settings, clock and arcade for the QML module
│   ├── retro-games.js       RetroGL games, shared with FabGUI
│   ├── retrogames.h.in      Embeds the games in the binaries
│   ├── retroarcade.h        Runs the games in QJSEngine and returns the frame
│   ├── contrastpreset.h     Menu contrast profile reader
│   └── glassink.h           Backdrop sample processing
└── widgets/
    ├── build_widget_shaders.py  Bakes the shared GLSL for Qt Quick
    ├── wallpaper-material.glsl  Qt Quick sampling and material pass
    ├── common/              LiquidGlass, TextGlass, MaterialEffect, WidgetColors, shaders
    ├── applets/             Calendar, clocks, music, photos, timer, weather
    ├── local.liquidsystemload/  CPU, GPU and RAM widget
    └── org.mineralgl.settings/  Tray shortcut to the settings module
```
