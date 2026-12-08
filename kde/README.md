# mineralGL for KDE Plasma

Open **System Settings → Desktop Effects → mineralGL** to enable the effect and tune the shared material. The **mineralGL Settings** tray icon opens the same module. Use **System Tray Settings → Entries** to make the icon always visible.

**Glass** holds the material, blur, refraction and highlight controls. Highlight width is relative to the shorter edge; **Off** explicitly disables it. **Color & tint** holds the gradient, tone and grain. **Material detail** shows options for the selected material. **Apply** updates eligible KWin surfaces and all bundled desktop widgets. Widget settings retain content, local shape and wallpaper update frequency.

To select RubyGL from the tray widget, open **mineralGL Settings → Glass → Material → RubyGL**. The **Material detail** tab exposes RubyGL transparency and the independent grain size, grain size randomness, iridescence, and inclusions controls for RubyGL, SapphireGL, and both opals.

KWin styles translucent compositor surfaces. A GTK popup with its own translucent Wayland surface can receive glass; a popup drawn inside its parent or using an opaque background keeps GTK’s appearance. The install does not select a global GTK or Qt theme. Widgets use the desktop wallpaper for refraction. Full mineral rendering in KWin requires its 6.8 Wayland color pipeline; the widget path also supports the mineral shaders.

## Install

Build against your installed Plasma/KWin SDK. The build uses CMake, a C++20 compiler, KDE Frameworks 6 and ECM, Qt 6 (including ShaderTools), KDecoration3, libepoxy, XCB/X11 development files and Python 3. Set `repo` to the absolute path of your mineralGL checkout. These commands work from any directory.

```sh
repo="$HOME/projects/mineralGL"
cmake -S "$repo/kde" -B "$repo/build/kde" -DCMAKE_INSTALL_PREFIX=/usr
cmake --build "$repo/build/kde"
sudo cmake --install "$repo/build/kde"
```

Plasma prefers widgets under `~/.local/share/plasma/plasmoids` to their system copies. If you already have older copies with the same package IDs, move those packages to a backup outside the `plasmoids` directory so Plasma can use the new system copies. If you prefer to keep the packages installed per user, back up the old copies first, then run `cmake --install "$repo/build/kde" --component Widgets --prefix "$HOME/.local"`. Applet package IDs and the `Effect-liquidglass` settings group keep saved layouts and material choices compatible. Log out and back in so KWin and Plasma load the new binaries and applets.

The install contains only the compositor effect, settings module, shared widget renderer, desktop widgets and tray shortcut. See [upstream credits](NOTICE.md).
