import QtQuick
import org.kde.plasma.plasmoid

// Reusable frosted/liquid-glass background.
// Place inside a PlasmoidItem, anchors.fill: parent.
//
// Pipeline:
//   wallpaperTex -> crop (extract widget region)
//     -> Dual Kawase downsample (1-6 levels, halving resolution each)
//     -> Dual Kawase upsample (back to full resolution)
//     -> glassShader (refraction + chroma + tint)
//
// The crop shader maps wallpaper UV to widget-local UV so the blur
// passes operate in widget pixel space. The shared profile controls
// the sample distance and number of levels. At zero blur the chain is inert and
// the glass shader samples wallpaperTex directly with uvOffset/uvScale.
//
// Without a wallpaper texture the shader still draws the shared finish.
Item {
    id: glass
    readonly property real blurOffset: WallpaperSettings.wallpaperOptics.blurOffset
    readonly property int blurLevels: WallpaperSettings.wallpaperOptics.blurLevels

    // Shape
    property real radius: 100
    // Superellipse exponent: 2 = plain rounded rect, 5.5 ≈ iOS squircle
    property real roundness: 7.5

    property color tint: useLightInk ? "black" : "white"
    property bool useLightInk: true
    property bool realtimeRefraction: false
    // Optional source for embedders; normal applets use their containment.
    property Item wallpaperSource: null
    property vector4d overlayDarken: Qt.vector4d(0, 0, 0, 0)

    readonly property var wallpaperItem: {
        if (wallpaperSource) return wallpaperSource
        const c = Plasmoid.containment
        if (!c) return null
        const w = c.wallpaperGraphicsObject
        if (!w) return null
        return findRenderableSource(w)
    }

    readonly property bool active: wallpaperItem !== null
                                   && wallpaperItem.width > 0
                                   && wallpaperItem.height > 0

    function isLoader(n) {
        return n && n.sourceComponent !== undefined && n.item !== undefined
    }
    // Pick the topmost sized item. ShaderEffectSource captures the whole
    // subtree, so descending into children is only needed when the outer
    // wrapper has no size yet (e.g. a Loader still resolving). Drilling
    // past a sized parent caused us to land on hidden iChannel Images
    // inside shader-wallpaper plugins (online.knowmad.shaderwallpaper).
    function findRenderableSource(node) {
        if (!node) return null
        if (isLoader(node)) return findRenderableSource(node.item)
        if (node.width > 0 && node.height > 0) return node
        if (node.children && node.children.length > 0) {
            for (var i = 0; i < node.children.length; i++) {
                const inner = findRenderableSource(node.children[i])
                if (inner) return inner
            }
        }
        return null
    }

    property real _offX: 0
    property real _offY: 0
    function updateGeometry() {
        if (!wallpaperItem) return
        const p = glass.mapToItem(wallpaperItem, 0, 0)
        let moved = false
        if (p.x !== _offX) { _offX = p.x; moved = true }
        if (p.y !== _offY) { _offY = p.y; moved = true }
        // If realtime is off, force a one-shot backdrop recapture so the
        // sampled wallpaper stays aligned after the widget moves.
        if (moved && !realtimeRefraction) wallpaperTex.scheduleUpdate()
        if (moved) markDirty()
    }

    // --- Redraw gating -------------------------------------------------
    //
    // The blur pyramid below is a chain of ShaderEffectSources feeding one
    // another. Leaving every link `live` means the scene graph never reaches
    // a resting state: each link dirties the next, so plasmashell re-blurs
    // the wallpaper at full framerate for as long as the widget exists, even
    // though a static wallpaper produces byte-identical output every frame.
    //
    // So the chain only runs in bursts. Anything that can change a pixel
    // calls markDirty(), which lets the chain render freely for a short
    // while and then parks it. The burst is deliberately several frames
    // long rather than a single scheduleUpdate() per link: the links settle
    // one stage per frame, and a burst lets the whole pyramid flush through
    // without having to hand-order the updates.
    property bool _dirtyBurst: false
    function markDirty() {
        _dirtyBurst = true
        settleTimer.restart()
    }
    Timer {
        id: settleTimer
        interval: 250
        onTriggered: glass._dirtyBurst = false
    }

    // Synchronise static wallpaper captures with events that can make the
    // cached wallpaper stale: Plasma slideshow transitions and restoration
    // of a widget that was temporarily hidden. During a slideshow transition,
    // temporarily enable live capture so the existing blur chain follows the
    // animated wallpaper, then return to a static capture once the new image
    // is fully opaque.
    readonly property bool _wallpaperTransition: _wallpaperStackView?.busy ?? false
    readonly property var _wallpaperStackView: findWallpaperStackView(wallpaperItem)
    // Optional owner whose visibility lifecycle should trigger a fresh
    // wallpaper capture when the glass becomes visible again.
    property Item visibilitySource: null

    // The containment can wrap the image plugin in a loader. Binding to
    // its children also picks up a stack created after widget startup.
    function findWallpaperStackView(item) {
        if (!item) return null
        if (item.currentItem !== undefined && item.busy !== undefined)
            return item
        for (const child of item.children) {
            const stack = findWallpaperStackView(child)
            if (stack) return stack
        }
        return null
    }

    function refreshWallpaperCapture() {
        if (!realtimeRefraction && active) {
            wallpaperTex.scheduleUpdate()
            markDirty()
        }
    }

    Connections {
        target: glass._wallpaperStackView

        function onCurrentItemChanged() { glass.refreshWallpaperCapture() }
        function onBusyChanged() { glass.refreshWallpaperCapture() }
    }

    Connections {
        target: glass.visibilitySource

        function onVisibleChanged() {
            if (glass.visibilitySource && glass.visibilitySource.visible)
                glass.refreshWallpaperCapture()
        }
    }
    // End of wallpaper synchronisation

    readonly property bool _chainLive: glass._blurActive
                                       && (glass.realtimeRefraction || glass._wallpaperTransition || glass.selectionOverlaps || glass._dirtyBurst)

    // Re-blur whenever the inputs to the blur actually change.
    onWidthChanged: markDirty()
    onHeightChanged: markDirty()
    onBlurOffsetChanged: markDirty()
    onWallpaperItemChanged: {
        markDirty()
    }
    onRealtimeRefractionChanged: {
        markDirty()
        if (!realtimeRefraction)
            refreshWallpaperCapture()
    }
    // _blurActive has no bindable handler name (the leading underscore makes
    // one ambiguous), so burst on its three inputs instead.
    onActiveChanged: markDirty()

    // A widget's position can change without any signal we can bind to (an
    // ancestor moves, the containment relayouts), so the offset has to be
    // polled. But it only changes while something is being dragged, and a
    // desktop widget sits still for days at a time -- polling mapToItem at
    // 60 Hz forever to learn that nothing moved is the expensive way to
    // find out. Poll slowly at rest, and drop to frame rate for a second
    // after a move is seen so a drag still tracks smoothly.
    Timer {
        interval: glass._dirtyBurst ? 16 : 500
        repeat: true
        // Solid mode doesn't need geometry updates (no wallpaper sample),
        // but we still want the timer disabled until the widget has size.
        running: glass.active
                 && glass.visible && glass.width > 0 && glass.height > 0
        onTriggered: glass.updateGeometry()
    }
    Component.onCompleted: {
        updateGeometry()
        refreshWallpaperCapture()
    }

    // --- Wallpaper capture ---

    ShaderEffectSource {
        id: wallpaperTex
        anchors.fill: parent
        opacity: 0
        sourceItem: glass.wallpaperItem
        live: glass.active
              && (glass.realtimeRefraction || glass._wallpaperTransition)
        hideSource: false
        recursive: false
        smooth: true
        // Mipmap the full-res capture so the crop pass (which minifies a
        // large wallpaper — e.g. a 4K video frame — into the small
        // widget-sized texture) samples from a pre-filtered mip level
        // instead of undersampling with a single bilinear tap. Without
        // this, high-res / detailed wallpapers alias and shimmer, reading
        // as a "cheap", low-quality blur, especially at low blur radius
        // where the shallow Kawase pyramid can't mask the aliasing.
        mipmap: true
        textureMirroring: ShaderEffectSource.MirrorVertically

        onSourceItemChanged: scheduleUpdate()
        Connections {
            target: glass
            function onWidthChanged()  { if (!glass.realtimeRefraction) wallpaperTex.scheduleUpdate() }
            function onHeightChanged() { if (!glass.realtimeRefraction) wallpaperTex.scheduleUpdate() }
        }
    }

    // Folder View owns the selection and clears rubberBand on release or
    // cancellation. Read it from this desktop, without taking a pointer grab.
    readonly property Item selectionBand: {
        if (!active || !visible) return null
        for (let item = parent; item; item = item.parent) {
            if (item.folderViewLayer !== undefined)
                return item.folderViewLayer?.view?.rubberBand ?? null
        }
        return null
    }
    readonly property rect selectionRect: selectionBand && selectionBand.parent
        ? selectionBand.parent.mapToItem(glass, selectionBand.x, selectionBand.y,
                                         selectionBand.width, selectionBand.height)
        : Qt.rect(0, 0, 0, 0)
    readonly property bool selectionOverlaps: selectionRect.width > 0 && selectionRect.height > 0
        && selectionRect.x < width && selectionRect.y < height
        && (selectionRect.x + selectionRect.width) > 0 && (selectionRect.y + selectionRect.height) > 0
    onSelectionOverlapsChanged: markDirty()

    // --- Frosted-glass blur pipeline (Dual Kawase) ---
    //
    // crop → downsample 1..N → upsample N..1
    //
    // The crop shader extracts the widget's wallpaper region into a
    // widget-sized texture. Dual Kawase then downsamples through a
    // resolution pyramid (each level halves dimensions, 5 taps) and
    // upsamples back (9 taps per level).
    //
    // With blur off, the blur chain is
    // inert and the glass shader samples wallpaperTex directly with
    // the standard uvOffset/uvScale.

    readonly property bool _blurActive: glass.blurOffset > 0 && glass.active

    // Dual Kawase: number of downsample iterations (each doubles blur reach).
    // radius ~2→1, ~4→2, ~8→3, ~16→4, ~32→5, ~64→6, ~100→6.
    //
    // The two deepest levels (widget/32, widget/64) are only a handful of
    // texels wide. On a STATIC wallpaper the up-pass smooths them so they're
    // invisible. But on a moving (video) wallpaper those tiny levels pump
    // frame-to-frame and read as a blocky "mosaic" in motion. So in realtime
    // mode we cap the pyramid at 4 levels (smallest texture = widget/16),
    // trading a little max blur reach for motion smoothness. Static
    // wallpapers keep the full 6-level table for maximum reach.
    readonly property int _maxBlurIters: glass.realtimeRefraction ? 4 : 6
    readonly property int _blurIters: _blurActive ? Math.min(blurLevels, _maxBlurIters) : 0

    readonly property vector2d _uvOff: glass.active
        ? Qt.vector2d(glass._offX / glass.wallpaperItem.width,
                      glass._offY / glass.wallpaperItem.height)
        : Qt.vector2d(0, 0)
    readonly property vector2d _uvSc: glass.active
        ? Qt.vector2d(glass.width  / glass.wallpaperItem.width,
                      glass.height / glass.wallpaperItem.height)
        : Qt.vector2d(1, 1)

    readonly property real _widgetW: Math.max(1, glass.width)
    readonly property real _widgetH: Math.max(1, glass.height)

    Item {
        id: cropPass
        anchors.fill: parent
        visible: glass._blurActive || glass.selectionOverlaps

        ShaderEffect {
            anchors.fill: parent
            fragmentShader: Qt.resolvedUrl("shaders/crop.frag.qsb")
            property variant source: wallpaperTex
            property vector2d uvOffset: glass._uvOff
            property vector2d uvScale: glass._uvSc
        }

        Rectangle {
            visible: glass.selectionOverlaps
            x: glass.selectionRect.x
            y: glass.selectionRect.y
            width: glass.selectionRect.width
            height: glass.selectionRect.height
            color: glass.selectionBand?.color ?? "transparent"
            radius: glass.selectionBand?.radius ?? 0
            border.color: glass.selectionBand?.border.color ?? "transparent"
            border.width: glass.selectionBand?.border.width ?? 0
        }
    }
    ShaderEffectSource {
        id: cropTex
        anchors.fill: parent
        opacity: 0
        sourceItem: glass._blurActive || glass.selectionOverlaps ? cropPass : null
        live: glass._chainLive || glass.selectionOverlaps
        hideSource: true
        smooth: true
    }

    // --- Dual Kawase blur: downsample chain (up to 6 levels) ---

    ShaderEffect {
        id: down1
        anchors.fill: parent; visible: false
        fragmentShader: Qt.resolvedUrl("shaders/kawase_down.frag.qsb")
        property variant source: cropTex
        property vector2d halfpixel: Qt.vector2d(0.5 / glass._widgetW, 0.5 / glass._widgetH).times(glass.blurOffset)
    }
    ShaderEffectSource {
        id: down1Tex; anchors.fill: parent; opacity: 0
        sourceItem: glass._blurActive && glass._blurIters >= 1 ? down1 : null
        live: glass._chainLive; hideSource: true; smooth: true
        textureSize: Qt.size(Math.max(1, Math.round(glass._widgetW / 2)),
                             Math.max(1, Math.round(glass._widgetH / 2)))
    }

    ShaderEffect {
        id: down2
        anchors.fill: parent; visible: false
        fragmentShader: Qt.resolvedUrl("shaders/kawase_down.frag.qsb")
        property variant source: down1Tex
        property vector2d halfpixel: Qt.vector2d(0.5 / Math.max(1, down1Tex.textureSize.width),
                                                  0.5 / Math.max(1, down1Tex.textureSize.height)).times(glass.blurOffset)
    }
    ShaderEffectSource {
        id: down2Tex; anchors.fill: parent; opacity: 0
        sourceItem: glass._blurActive && glass._blurIters >= 2 ? down2 : null
        live: glass._chainLive; hideSource: true; smooth: true
        textureSize: Qt.size(Math.max(1, Math.round(glass._widgetW / 4)),
                             Math.max(1, Math.round(glass._widgetH / 4)))
    }

    ShaderEffect {
        id: down3
        anchors.fill: parent; visible: false
        fragmentShader: Qt.resolvedUrl("shaders/kawase_down.frag.qsb")
        property variant source: down2Tex
        property vector2d halfpixel: Qt.vector2d(0.5 / Math.max(1, down2Tex.textureSize.width),
                                                  0.5 / Math.max(1, down2Tex.textureSize.height)).times(glass.blurOffset)
    }
    ShaderEffectSource {
        id: down3Tex; anchors.fill: parent; opacity: 0
        sourceItem: glass._blurActive && glass._blurIters >= 3 ? down3 : null
        live: glass._chainLive; hideSource: true; smooth: true
        textureSize: Qt.size(Math.max(1, Math.round(glass._widgetW / 8)),
                             Math.max(1, Math.round(glass._widgetH / 8)))
    }

    ShaderEffect {
        id: down4
        anchors.fill: parent; visible: false
        fragmentShader: Qt.resolvedUrl("shaders/kawase_down.frag.qsb")
        property variant source: down3Tex
        property vector2d halfpixel: Qt.vector2d(0.5 / Math.max(1, down3Tex.textureSize.width),
                                                  0.5 / Math.max(1, down3Tex.textureSize.height)).times(glass.blurOffset)
    }
    ShaderEffectSource {
        id: down4Tex; anchors.fill: parent; opacity: 0
        sourceItem: glass._blurActive && glass._blurIters >= 4 ? down4 : null
        live: glass._chainLive; hideSource: true; smooth: true
        textureSize: Qt.size(Math.max(1, Math.round(glass._widgetW / 16)),
                             Math.max(1, Math.round(glass._widgetH / 16)))
    }

    ShaderEffect {
        id: down5
        anchors.fill: parent; visible: false
        fragmentShader: Qt.resolvedUrl("shaders/kawase_down.frag.qsb")
        property variant source: down4Tex
        property vector2d halfpixel: Qt.vector2d(0.5 / Math.max(1, down4Tex.textureSize.width),
                                                  0.5 / Math.max(1, down4Tex.textureSize.height)).times(glass.blurOffset)
    }
    ShaderEffectSource {
        id: down5Tex; anchors.fill: parent; opacity: 0
        sourceItem: glass._blurActive && glass._blurIters >= 5 ? down5 : null
        live: glass._chainLive; hideSource: true; smooth: true
        textureSize: Qt.size(Math.max(1, Math.round(glass._widgetW / 32)),
                             Math.max(1, Math.round(glass._widgetH / 32)))
    }

    ShaderEffect {
        id: down6
        anchors.fill: parent; visible: false
        fragmentShader: Qt.resolvedUrl("shaders/kawase_down.frag.qsb")
        property variant source: down5Tex
        property vector2d halfpixel: Qt.vector2d(0.5 / Math.max(1, down5Tex.textureSize.width),
                                                  0.5 / Math.max(1, down5Tex.textureSize.height)).times(glass.blurOffset)
    }
    ShaderEffectSource {
        id: down6Tex; anchors.fill: parent; opacity: 0
        sourceItem: glass._blurActive && glass._blurIters >= 6 ? down6 : null
        live: glass._chainLive; hideSource: true; smooth: true
        textureSize: Qt.size(Math.max(1, Math.round(glass._widgetW / 64)),
                             Math.max(1, Math.round(glass._widgetH / 64)))
    }

    // --- Dual Kawase blur: upsample chain (mirrors downsample) ---

    // Bottom of the pyramid — picks the deepest downsample level reached.
    readonly property var _bottomTex: _blurIters >= 6 ? down6Tex :
                                      _blurIters >= 5 ? down5Tex :
                                      _blurIters >= 4 ? down4Tex :
                                      _blurIters >= 3 ? down3Tex :
                                      _blurIters >= 2 ? down2Tex : down1Tex

    ShaderEffect {
        id: up6
        anchors.fill: parent; visible: false
        fragmentShader: Qt.resolvedUrl("shaders/kawase_up.frag.qsb")
        property variant source: down6Tex
        property vector2d halfpixel: Qt.vector2d(0.5 / Math.max(1, down5Tex.textureSize.width),
                                                  0.5 / Math.max(1, down5Tex.textureSize.height)).times(glass.blurOffset)
    }
    ShaderEffectSource {
        id: up6Tex; anchors.fill: parent; opacity: 0
        sourceItem: glass._blurActive && glass._blurIters >= 6 ? up6 : null
        live: glass._chainLive; hideSource: true; smooth: true
        textureSize: down5Tex.textureSize
    }

    ShaderEffect {
        id: up5
        anchors.fill: parent; visible: false
        fragmentShader: Qt.resolvedUrl("shaders/kawase_up.frag.qsb")
        property variant source: glass._blurIters >= 6 ? up6Tex : down5Tex
        property vector2d halfpixel: Qt.vector2d(0.5 / Math.max(1, down4Tex.textureSize.width),
                                                  0.5 / Math.max(1, down4Tex.textureSize.height)).times(glass.blurOffset)
    }
    ShaderEffectSource {
        id: up5Tex; anchors.fill: parent; opacity: 0
        sourceItem: glass._blurActive && glass._blurIters >= 5 ? up5 : null
        live: glass._chainLive; hideSource: true; smooth: true
        textureSize: down4Tex.textureSize
    }

    ShaderEffect {
        id: up4
        anchors.fill: parent; visible: false
        fragmentShader: Qt.resolvedUrl("shaders/kawase_up.frag.qsb")
        property variant source: glass._blurIters >= 5 ? up5Tex : down4Tex
        property vector2d halfpixel: Qt.vector2d(0.5 / Math.max(1, down3Tex.textureSize.width),
                                                  0.5 / Math.max(1, down3Tex.textureSize.height)).times(glass.blurOffset)
    }
    ShaderEffectSource {
        id: up4Tex; anchors.fill: parent; opacity: 0
        sourceItem: glass._blurActive && glass._blurIters >= 4 ? up4 : null
        live: glass._chainLive; hideSource: true; smooth: true
        textureSize: down3Tex.textureSize
    }

    ShaderEffect {
        id: up3
        anchors.fill: parent; visible: false
        fragmentShader: Qt.resolvedUrl("shaders/kawase_up.frag.qsb")
        property variant source: glass._blurIters >= 4 ? up4Tex : down3Tex
        property vector2d halfpixel: Qt.vector2d(0.5 / Math.max(1, down2Tex.textureSize.width),
                                                  0.5 / Math.max(1, down2Tex.textureSize.height)).times(glass.blurOffset)
    }
    ShaderEffectSource {
        id: up3Tex; anchors.fill: parent; opacity: 0
        sourceItem: glass._blurActive && glass._blurIters >= 3 ? up3 : null
        live: glass._chainLive; hideSource: true; smooth: true
        textureSize: down2Tex.textureSize
    }

    ShaderEffect {
        id: up2
        anchors.fill: parent; visible: false
        fragmentShader: Qt.resolvedUrl("shaders/kawase_up.frag.qsb")
        property variant source: glass._blurIters >= 3 ? up3Tex : down2Tex
        property vector2d halfpixel: Qt.vector2d(0.5 / Math.max(1, down1Tex.textureSize.width),
                                                  0.5 / Math.max(1, down1Tex.textureSize.height)).times(glass.blurOffset)
    }
    ShaderEffectSource {
        id: up2Tex; anchors.fill: parent; opacity: 0
        sourceItem: glass._blurActive && glass._blurIters >= 2 ? up2 : null
        live: glass._chainLive; hideSource: true; smooth: true
        textureSize: down1Tex.textureSize
    }

    ShaderEffect {
        id: up1
        anchors.fill: parent; visible: false
        fragmentShader: Qt.resolvedUrl("shaders/kawase_up.frag.qsb")
        property variant source: glass._blurIters >= 2 ? up2Tex : down1Tex
        property vector2d halfpixel: Qt.vector2d(0.5 / glass._widgetW, 0.5 / glass._widgetH).times(glass.blurOffset)
    }
    ShaderEffectSource {
        id: up1Tex; anchors.fill: parent; opacity: 0
        sourceItem: glass._blurActive ? up1 : null
        live: glass._chainLive; hideSource: true; smooth: true
        textureSize: Qt.size(Math.round(glass._widgetW), Math.round(glass._widgetH))
    }

    // When blur is active, backdrop is the blurred crop in widget-local
    // UV (uvOffset=0, uvScale=1). Refraction displaces into the blurred
    // image. When blur is off, falls back to wallpaperTex with the
    // standard offset/scale mapping.

    MaterialEffect {
        id: glassShader
        anchors.fill: parent
        visible: GraphicsInfo.api !== GraphicsInfo.Software
        fragmentShader: Qt.resolvedUrl("shaders/liquidglass.frag.qsb")

        useLightInk: glass.useLightInk
        hasWallpaper: glass.active
        fillColor: glass.tint
        backdrop: glass._blurActive
            ? up1Tex
            : (glass.selectionOverlaps ? cropTex : wallpaperTex)
        sharpBackdrop: glass.selectionOverlaps ? cropTex : wallpaperTex
        sharpOffset: glass.selectionOverlaps ? Qt.vector2d(0, 0) : glass._uvOff
        sharpScale: glass.selectionOverlaps ? Qt.vector2d(1, 1) : glass._uvSc
        cornerRadius: glass.radius
        roundness: glass.roundness
        overlayDarken: glass.overlayDarken
        uvOffset: glass._blurActive || glass.selectionOverlaps
            ? Qt.vector2d(0, 0) : glass._uvOff
        uvScale: glass._blurActive || glass.selectionOverlaps
            ? Qt.vector2d(1, 1) : glass._uvSc
    }

    // --- Fallback ---
    // Qt Quick's software backend cannot run ShaderEffect.

    Rectangle {
        id: fallback
        anchors.fill: parent
        visible: !glassShader.visible
        color: glass.tint
        opacity: .72
        radius: glass.radius
    }
}
