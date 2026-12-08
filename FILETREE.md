# File tree

```text
mineralGL/
├── FILETREE.md              Project layout
├── LICENSE                  GNU GPL v3
├── README.draft.md          Proposed README for the KDE theme repository
├── docs/                    Test renders of the animated materials
├── README.md                Per-mineral demos, integration, and measured GPU cost
├── SESSION.md               Development and validation notes
├── .gitignore               Keeps generated KDE builds and Python caches out of source
├── demo/
│   ├── index.html           Interactive nine-material grid and close-ups
│   ├── preview.webp         Six-second animated capture embedded in the README
│   └── showcase.js          Backdrop, shader host, playback, and WebGL fallback
├── kde/
│   ├── CMakeLists.txt       Standalone Plasma build and install entry point
│   ├── README.md            Setup, upgrade and surface support
│   ├── NOTICE.md            Upstream sources and attribution
│   ├── licenses/            License text for the imported KWin code
│   ├── effect/
│   │   ├── CMakeLists.txt   Builds and packages the native effects and resources
│   │   ├── effect.{cpp,h}   KWin backdrop capture, window masks and material rendering
│   │   ├── main.cpp         KWin effect factory
│   │   ├── metadata.json    Desktop Effects listing and settings module route
│   │   ├── glass.kcfg       Effect schema and legacy keys for migration
│   │   ├── glassconfig.kcfgc Generates the KConfig API
│   │   ├── presets.json     Named and legacy-compatible material defaults
│   │   ├── liquidglass.qrc  KWin shader resource manifest
│   │   ├── blursettings.h   Shared Kawase levels and offsets
│   │   ├── componentmaterials.h Shared profile, legacy migration and surface classification
│   │   ├── materialfinish.h Shared light/dark fill and gradient uniforms
│   │   ├── materialmodels.h Material parameters, presets and optical models
│   │   ├── materialclock.h  Phases, lightning and eye poses for animated materials
│   │   ├── wallpaperoptics.h Projects the shared profile into widget uniforms
│   │   ├── surfaceoptics.h  Proportional geometry inputs to KWin
│   │   ├── kwin_version_compat.h KWin ABI compatibility
│   │   ├── roundedblurshape.h Client mask and rounded surface detection
│   │   ├── wobbly_shape.{cpp,h} Tracks transformed window silhouettes
│   │   ├── kcm/             Settings UI, persistence, color selector and presets
│   │   └── shaders/         Blur stages, shared optics, edge lighting and finish GLSL
│   │       └── gemstone-optics.glsl Seeded gemstone grain, iridescence and inclusions
│   ├── shared/
│   │   ├── wallpapersettings.{cpp,h} Live config reader for the QML module
│   │   ├── contrastpreset.h Legacy menu contrast profile reader
│   │   ├── glassink.h       Backdrop sample processing for compatible clients
│   │   ├── retro-games.js   RetroGL games, shared with FabGUI
│   │   ├── retrogames.h.in  Embeds the games in the binaries
│   │   └── retroarcade.h    Runs the games in QJSEngine and returns the frame
│   └── widgets/
│       ├── CMakeLists.txt   Builds the QML module and installs the applets
│       ├── build_widget_shaders.py Bakes the shared GLSL for Qt Quick
│       ├── wallpaper-material.glsl Qt Quick sampling and material pass
│       ├── common/
│       │   ├── LiquidGlass.qml Widget wallpaper capture and pane mask
│       │   ├── TextGlass.qml Wallpaper capture and glyph mask
│       │   ├── MaterialEffect.qml Shared Qt Quick shader uniforms
│       │   ├── WidgetColors.qml Foreground colors from the Plasma appearance
│       │   ├── GlassAppearancePage.qml Local shape and wallpaper update controls
│       │   └── shaders/     Widget blur, pane, and glyph stages
│       ├── applets/         Calendar, clocks, world clocks, music, photos, timer and weather packages
│       ├── local.liquidsystemload/ CPU, GPU and RAM applet using the shared renderer
│       └── org.mineralgl.settings/ System tray shortcut to the effect settings
├── qt/
│   ├── MineralMaterial.qml Shared Qt Quick component with nine profiles
│   ├── Preview.qml          Individual mineral preview with moving lines
│   ├── mineral.frag         Qt fragment stage and texture bindings
│   └── mineral.frag.qsb     Compiled Qt shader pack
├── shaders/
│   └── mineral.glsl         Shared refraction and eight optical profiles
└── web/
    └── profiles.js          Stable profile IDs, names, and contrast metadata
```
