# File tree

```text
mineralGL/
├── FILETREE.md              Project layout
├── LICENSE                  GNU GPL v3
├── README.md                Per-mineral demos, integration, and measured GPU cost
├── SESSION.md               Development and validation notes
├── demo/
│   ├── index.html           Interactive eight-material grid and close-ups
│   ├── preview.webp         Six-second animated capture embedded in the README
│   └── showcase.js          Backdrop, shader host, playback, and WebGL fallback
├── qt/
│   ├── MineralMaterial.qml Shared Qt Quick component with eight profiles
│   ├── Preview.qml          Individual mineral preview with moving lines
│   ├── mineral.frag         Qt fragment stage and texture bindings
│   └── mineral.frag.qsb     Compiled Qt shader pack
├── shaders/
│   └── mineral.glsl         Shared refraction and eight optical profiles
└── web/
    └── profiles.js          Stable profile IDs, names, and contrast metadata
```
