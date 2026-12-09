/*
    SPDX-FileCopyrightText: 2010 Fredrik Höglund <fredrik@kde.org>
    SPDX-FileCopyrightText: 2011 Philipp Knechtges <philipp-dev@knechtges.com>
    SPDX-FileCopyrightText: 2018 Alex Nemeth <alex.nemeth329@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "effect.h"
#include "surfaceoptics.h"
#include "build_identity.h"
// KConfigSkeleton
#include "glassconfig.h"
#include "roundedblurshape.h"

#include "core/pixelgrid.h"
#include "core/rendertarget.h"
#include "core/renderviewport.h"
#include "effect/effecthandler.h"
#include "opengl/glplatform.h"
#include "opengl/eglcontext.h"
#include "scene/decorationitem.h"
#include "scene/scene.h"
#include "scene/surfaceitem.h"
#include "scene/windowitem.h"
#if defined(GLASS_WAYLAND)
#include "core/graphicsbuffer.h"
#endif
#if ACRYLIC_GLASS_WAYLAND_BACKGROUND_EFFECT_V1
// Plasma 6.7 merged blur + contrast into one background-effect protocol;
// the dedicated blur.h / contrast.h managers are gone. Blur is announced
// through waylandServer()->backgroundEffectManager() instead.
#include "wayland/backgroundeffect_v1.h"
#include "wayland_server.h"
#else
#include "wayland/blur.h"
#include "wayland/contrast.h"
#endif
#include "wayland/display.h"
#include "wayland/surface.h"
#include "window.h"

#if KWIN_BUILD_X11
#include "utils/xcbutils.h"
#include <xcb/render.h>
#endif

#include <QGuiApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QMatrix4x4>
#include <QObject>
#include <QPalette>
#include "componentmaterials.h"
#include "blursettings.h"
#include "contrastpreset.h"
#include "presets.h"
#include <KLocalizedString>
#include <QTimer>
#include <QWindow>
#include <algorithm>
#include <array>
#include <cmath> // for ceil()
#include <cstdlib>
#include <climits>
#include <vector>

#include <KConfigGroup>
#include <KSharedConfig>

#include <KDecoration3/Decoration>

Q_LOGGING_CATEGORY(KWIN_BLUR, "kwin_effect_liquidglass", QtWarningMsg)

// File-scope helpers

/// One-shot Qt resource initialiser. Called from the constructor so the
/// :/effects/liquidglass/* paths resolve at runtime.
static void ensureResources()
{
    Q_INIT_RESOURCE(liquidglass);
}

static QString shaderPath(const QString& name, const QString& extension)
{
    // KWin 6.7+ loads the requested file verbatim and translates modern
    // GLSL for the active context. Legacy attribute/varying syntax fails
    // on the GLES 3 context used by KWin 6.8.
#if ACRYLIC_GLASS_KWIN_6_7
    return QStringLiteral(MTTKDE_GLASS_RESOURCE_PREFIX "shaders/") + name + QStringLiteral("_core.") + extension;
#else
    return QStringLiteral(MTTKDE_GLASS_RESOURCE_PREFIX "shaders/") + name + QStringLiteral(".") + extension;
#endif
}

namespace KWin {

static bool isProjectNotification(const QString &resourceClass, const QString &caption)
{
    return (caption == QStringLiteral("mttkde-notifications") || caption == QStringLiteral("mttkde-notification-center"))
        && (resourceClass == QStringLiteral("plasmashell") || resourceClass == QStringLiteral("org.kde.plasmashell"));
}

QString BlurEffect::debug(const QString &parameter) const
{
    if (parameter == QStringLiteral("status")) {
        return m_valid ? QStringLiteral("ready") : QStringLiteral("shader-error");
    }
    if (parameter == QStringLiteral("material")) {
#if defined(GLASS_WAYLAND) && defined(GLASS_KWIN_68)
        return GlassMaterials::shaderKeys.at(m_material.shader.model) + QStringLiteral(" transfer=")
            + QString::number(m_opticalTransfer) + QStringLiteral(" reference-range=")
            + QString::number(m_opticalRange.x());
#else
        return QStringLiteral("acrylic");
#endif
    }
    if (parameter == QStringLiteral("components")) {
        QJsonArray windows;
        for (auto *w : effects->stackingOrder()) {
            const auto component = componentFor(w);
            const float reference = GlassMaterials::referenceSize(w->frameGeometry().width(), w->frameGeometry().height());
            windows.append(QJsonObject{{QStringLiteral("caption"), w->caption()},
                {QStringLiteral("component"), component},
                {QStringLiteral("width"), w->frameGeometry().width()},
                {QStringLiteral("height"), w->frameGeometry().height()},
                {QStringLiteral("bevel"), GlassMaterials::bandWidth(reference, m_material.optics.bevelRatio,
                                                                    m_geometryCalibration.value(component, 1.0f))}});
        }
        return QString::fromUtf8(QJsonDocument(windows).toJson(QJsonDocument::Compact));
    }
    return QStringLiteral(MTTKDE_GLASS_BUILD_ID);
}

#if ACRYLIC_GLASS_KWIN_6_7
/// 6.7 removed the global scaledRect() helper (it lived in
/// effect/globals.h pre-6.7). Re-provide it verbatim so the three call
/// sites below stay version-agnostic.
inline QRectF scaledRect(const QRectF& rect, qreal scale)
{
    return QRectF{rect.x() * scale, rect.y() * scale, rect.width() * scale, rect.height() * scale};
}
#endif

/// 6.8 removed snapToPixelGrid / snapToPixelGridF (replaced by the
/// scale-aware snapToPixels in core/pixelgrid.h). Re-provide the old
/// round-both-corners semantics under local names so every KWin
/// version resolves the same implementation.
inline QRectF agSnapToPixelGridF(const QRectF& rect)
{
    return QRectF(QPointF(std::round(rect.left()), std::round(rect.top())),
                  QPointF(std::round(rect.right()), std::round(rect.bottom())));
}

inline QRect agSnapToPixelGrid(const QRectF& rect)
{
    const QPoint topLeft(std::round(rect.left()), std::round(rect.top()));
    const QPoint bottomRight(std::round(rect.right()), std::round(rect.bottom()));
    return QRect(topLeft.x(), topLeft.y(), bottomRight.x() - topLeft.x(), bottomRight.y() - topLeft.y());
}

namespace {

GLVertex2D interpolateVertex(const GLVertex2D& from, const GLVertex2D& to, float factor)
{
    return GLVertex2D{
        .position = from.position + (to.position - from.position) * factor,
        .texcoord = from.texcoord + (to.texcoord - from.texcoord) * factor,
    };
}

std::vector<GLVertex2D> clipPolygonToRect(const std::vector<GLVertex2D>& polygon, const QRectF& rect)
{
    using EdgeTest = bool (*)(const QVector2D&, const QRectF&);
    using EdgeIntersection = float (*)(const QVector2D&, const QVector2D&, const QRectF&);
    struct Edge
    {
        EdgeTest inside;
        EdgeIntersection factor;
    };
    static constexpr Edge edges[] = {
        {
            [](const QVector2D& point, const QRectF& clip) { return point.x() >= clip.left(); },
            [](const QVector2D& from, const QVector2D& to, const QRectF& clip) {
                return static_cast<float>((clip.left() - from.x()) / (to.x() - from.x()));
            },
        },
        {
            [](const QVector2D& point, const QRectF& clip) { return point.x() <= clip.right(); },
            [](const QVector2D& from, const QVector2D& to, const QRectF& clip) {
                return static_cast<float>((clip.right() - from.x()) / (to.x() - from.x()));
            },
        },
        {
            [](const QVector2D& point, const QRectF& clip) { return point.y() >= clip.top(); },
            [](const QVector2D& from, const QVector2D& to, const QRectF& clip) {
                return static_cast<float>((clip.top() - from.y()) / (to.y() - from.y()));
            },
        },
        {
            [](const QVector2D& point, const QRectF& clip) { return point.y() <= clip.bottom(); },
            [](const QVector2D& from, const QVector2D& to, const QRectF& clip) {
                return static_cast<float>((clip.bottom() - from.y()) / (to.y() - from.y()));
            },
        },
    };

    std::vector<GLVertex2D> output = polygon;
    for (const Edge& edge : edges) {
        if (output.empty()) {
            break;
        }

        std::vector<GLVertex2D> input;
        input.swap(output);
        GLVertex2D previous = input.back();
        bool previousInside = edge.inside(previous.position, rect);
        for (const GLVertex2D& current : input) {
            const bool currentInside = edge.inside(current.position, rect);
            if (currentInside != previousInside) {
                const float factor = std::clamp(edge.factor(previous.position, current.position, rect), 0.0f, 1.0f);
                output.push_back(interpolateVertex(previous, current, factor));
            }
            if (currentInside) {
                output.push_back(current);
            }
            previous = current;
            previousInside = currentInside;
        }
    }
    return output;
}

float triangleArea(const GLVertex2D& a, const GLVertex2D& b, const GLVertex2D& c)
{
    return (b.position.x() - a.position.x()) * (c.position.y() - a.position.y())
        - (b.position.y() - a.position.y()) * (c.position.x() - a.position.x());
}

void appendTriangleFan(std::vector<GLVertex2D>& vertices, const std::vector<GLVertex2D>& polygon)
{
    if (polygon.size() < 3) {
        return;
    }
    for (size_t i = 1; i + 1 < polygon.size(); ++i) {
        if (std::abs(triangleArea(polygon[0], polygon[i], polygon[i + 1])) <= 0.0001f) {
            continue;
        }
        vertices.push_back(polygon[0]);
        vertices.push_back(polygon[i]);
        vertices.push_back(polygon[i + 1]);
    }
}

void appendClippedTriangle(std::vector<GLVertex2D>& vertices, const std::array<GLVertex2D, 3>& triangle,
    const std::vector<QRectF>& clipRects)
{
    if (clipRects.empty()) {
        vertices.insert(vertices.end(), triangle.begin(), triangle.end());
        return;
    }

    const std::vector<GLVertex2D> polygon(triangle.begin(), triangle.end());
    for (const QRectF& clipRect : clipRects) {
        appendTriangleFan(vertices, clipPolygonToRect(polygon, clipRect));
    }
}

} // namespace

/// X11 atom name we listen to for the blur-behind property protocol.
static const QByteArray s_blurAtomName = QByteArrayLiteral("_KDE_NET_WM_BLUR_BEHIND_REGION");

#if KWIN_BUILD_X11
#if defined(GLASS_X11)
static bool hasAlphaVisual(xcb_connection_t* connection, xcb_visualid_t visual)
{
    static QHash<xcb_visualid_t, bool> cache;
    if (const auto it = cache.constFind(visual); it != cache.cend()) {
        return it.value();
    }
    const auto formatsCookie = xcb_render_query_pict_formats(connection);
    const std::unique_ptr<xcb_render_query_pict_formats_reply_t, decltype(&std::free)> formats(
        xcb_render_query_pict_formats_reply(connection, formatsCookie, nullptr), &std::free);
    if (!formats) {
        return false;
    }
    bool alphaVisual = false;
    auto screens = xcb_render_query_pict_formats_screens_iterator(formats.get());
    for (; screens.rem && !alphaVisual; xcb_render_pictscreen_next(&screens)) {
        auto depths = xcb_render_pictscreen_depths_iterator(screens.data);
        for (; depths.rem && !alphaVisual; xcb_render_pictdepth_next(&depths)) {
            auto visuals = xcb_render_pictdepth_visuals_iterator(depths.data);
            for (; visuals.rem; xcb_render_pictvisual_next(&visuals)) {
                if (visuals.data->visual != visual) {
                    continue;
                }
                auto pictFormats = xcb_render_query_pict_formats_formats_iterator(formats.get());
                for (; pictFormats.rem; xcb_render_pictforminfo_next(&pictFormats)) {
                    if (pictFormats.data->id == visuals.data->format
                        && pictFormats.data->direct.alpha_mask != 0) {
                        alphaVisual = true;
                        break;
                    }
                }
                break;
            }
        }
    }
    cache.insert(visual, alphaVisual);
    return alphaVisual;
}
#endif
#endif

// Static singleton storage (definitions live here, declarations in .h).
// The protocol-manager singletons only exist on the pre-6.7 API; 6.7
// registers a capability on the shared backgroundEffectManager instead.
#if !ACRYLIC_GLASS_WAYLAND_BACKGROUND_EFFECT_V1
BlurManagerInterface* BlurEffect::s_blurManager = nullptr;
QTimer* BlurEffect::s_blurManagerRemoveTimer = nullptr;

ContrastManagerInterface* BlurEffect::s_contrastManager = nullptr;
QTimer* BlurEffect::s_contrastManagerRemoveTimer = nullptr;
#endif

// Colour-transform helper

/// Build the saturation × contrast × brightness 4×4 colour matrix used
/// by the onscreen pass. Each component degenerates to identity when
/// its input is exactly 1.0 (qFuzzyCompare-tolerant), so the call site
/// can pass through user-tuned values without branching itself.
///
/// Luminance weights follow the BT.709 standard (0.2126/0.7152/0.0722)
/// — same convention KWin's default blur effect uses, so chained
/// effects stay perceptually consistent.
static QMatrix4x4 colorTransformMatrix(qreal saturation, qreal contrast, qreal brightness)
{
    QMatrix4x4 saturationMatrix;
    QMatrix4x4 contrastMatrix;
    QMatrix4x4 brightnessMatrix;

    if (!qFuzzyCompare(saturation, 1.0)) {
        const qreal rval = (1.0 - saturation) * 0.2126;
        const qreal gval = (1.0 - saturation) * 0.7152;
        const qreal bval = (1.0 - saturation) * 0.0722;

        saturationMatrix = QMatrix4x4(
            rval + saturation, rval, rval, 0.0, gval, gval + saturation, gval, 0.0, bval, bval, bval + saturation, 0.0, 0.0, 0.0, 0.0, 1.0);
    }

    if (!qFuzzyCompare(contrast, 1.0)) {
        const float transl = (1.0 - contrast) / 2.0;

        contrastMatrix = QMatrix4x4(contrast, 0.0, 0.0, 0.0, 0.0, contrast, 0.0, 0.0, 0.0, 0.0, contrast, 0.0, transl, transl, transl, 1.0);
    }

    if (!qFuzzyCompare(brightness, 1.0)) {
        brightnessMatrix.scale(brightness, brightness, brightness);
    }

    return contrastMatrix * saturationMatrix * brightnessMatrix;
}

BlurEffect::BlurEffect()
{
    BlurConfig::instance(effects->config());
    ensureResources();

    // Onscreen pass: SDF + drift + lens + rim, the user-facing surface
    m_roundedOnscreenPass.shader = ShaderManager::instance()->generateShaderFromFile(
        ShaderTrait::MapTexture, shaderPath(QStringLiteral("glass"), QStringLiteral("vert")), shaderPath(QStringLiteral("glass"), QStringLiteral("frag")));
    if (!m_roundedOnscreenPass.shader) {
        qCWarning(KWIN_BLUR) << "Failed to load onscreen pass shader (null)";
        return;
#if !ACRYLIC_GLASS_WAYLAND_BACKGROUND_EFFECT_V1
        // GLShader::isValid() was removed in 6.7; a null return from
        // generateShaderFromFile is the only failure signal there.
    } else if (!m_roundedOnscreenPass.shader->isValid()) {
        qCWarning(KWIN_BLUR) << "Onscreen pass shader compiled but is NOT valid";
        return;
#endif
    } else {
        m_roundedOnscreenPass.mvpMatrixLocation = m_roundedOnscreenPass.shader->uniformLocation("modelViewProjectionMatrix");
        m_roundedOnscreenPass.colorMatrixLocation = m_roundedOnscreenPass.shader->uniformLocation("colorMatrix");
        m_roundedOnscreenPass.offsetLocation = m_roundedOnscreenPass.shader->uniformLocation("offset");
        m_roundedOnscreenPass.halfpixelLocation = m_roundedOnscreenPass.shader->uniformLocation("halfpixel");
        m_roundedOnscreenPass.boxLocation = m_roundedOnscreenPass.shader->uniformLocation("box");
        m_roundedOnscreenPass.cornerSquircleLocation = m_roundedOnscreenPass.shader->uniformLocation("cornerSquircle");
        m_roundedOnscreenPass.cornerRadiusLocation = m_roundedOnscreenPass.shader->uniformLocation("cornerRadius");
        m_roundedOnscreenPass.opacityLocation = m_roundedOnscreenPass.shader->uniformLocation("opacity");
        m_roundedOnscreenPass.blurSizeLocation = m_roundedOnscreenPass.shader->uniformLocation("blurSize");
        m_roundedOnscreenPass.rgbDriftStrengthLocation = m_roundedOnscreenPass.shader->uniformLocation("rgbDriftStrength");
        m_roundedOnscreenPass.magnifyGlassStrengthLocation = m_roundedOnscreenPass.shader->uniformLocation("magnifyGlassStrength");
        m_roundedOnscreenPass.refractionWidthLocation = m_roundedOnscreenPass.shader->uniformLocation("refractionWidth");
        m_roundedOnscreenPass.opticalModelLocation = m_roundedOnscreenPass.shader->uniformLocation("opticalModel");
        m_roundedOnscreenPass.opticalTransferLocation = m_roundedOnscreenPass.shader->uniformLocation("opticalTransfer");
        m_roundedOnscreenPass.opticalRangeLocation = m_roundedOnscreenPass.shader->uniformLocation("opticalRange");
        m_roundedOnscreenPass.opticalToWorkingLocation = m_roundedOnscreenPass.shader->uniformLocation("opticalToWorking");
        m_roundedOnscreenPass.opticalFromWorkingLocation = m_roundedOnscreenPass.shader->uniformLocation("opticalFromWorking");
        m_roundedOnscreenPass.bevelWidthLocation = m_roundedOnscreenPass.shader->uniformLocation("bevelWidth");
        m_roundedOnscreenPass.opticalLightInkLocation = m_roundedOnscreenPass.shader->uniformLocation("opticalLightInk");
        m_roundedOnscreenPass.opticalScaleLocation = m_roundedOnscreenPass.shader->uniformLocation("opticalScale");
        m_roundedOnscreenPass.opticalParametersLocation = m_roundedOnscreenPass.shader->uniformLocation("opticalParameters");
        m_roundedOnscreenPass.opticalDetailLocation = m_roundedOnscreenPass.shader->uniformLocation("opticalDetail");
        m_roundedOnscreenPass.opticalSurfaceLocation = m_roundedOnscreenPass.shader->uniformLocation("opticalSurface");
        m_roundedOnscreenPass.opticalFlecksLocation = m_roundedOnscreenPass.shader->uniformLocation("opticalFlecks");
        m_roundedOnscreenPass.opticalGemstoneLocation = m_roundedOnscreenPass.shader->uniformLocation("opticalGemstone");
        m_roundedOnscreenPass.opticalExtraLocation = m_roundedOnscreenPass.shader->uniformLocation("opticalExtra");
        m_roundedOnscreenPass.opticalTimeLocation = m_roundedOnscreenPass.shader->uniformLocation("opticalTime");
        m_roundedOnscreenPass.opticalHostLocation = m_roundedOnscreenPass.shader->uniformLocation("opticalHost");
        m_roundedOnscreenPass.edgeLensDepthLocation = m_roundedOnscreenPass.shader->uniformLocation("edgeLensDepth");
        m_roundedOnscreenPass.dockSurfaceLocation = m_roundedOnscreenPass.shader->uniformLocation("dockSurface");
        m_roundedOnscreenPass.highlightWidthLocation = m_roundedOnscreenPass.shader->uniformLocation("highlightWidth");
        m_roundedOnscreenPass.highlightStrengthLocation = m_roundedOnscreenPass.shader->uniformLocation("highlightStrength");
        m_roundedOnscreenPass.finishFillLocation = m_roundedOnscreenPass.shader->uniformLocation("finishFill");
        m_roundedOnscreenPass.finishTintLocation = m_roundedOnscreenPass.shader->uniformLocation("finishTint");
        m_roundedOnscreenPass.grainStrengthLocation = m_roundedOnscreenPass.shader->uniformLocation("grainStrength");
        m_roundedOnscreenPass.adaptiveContrastLocation = m_roundedOnscreenPass.shader->uniformLocation("adaptiveContrast");
        m_roundedOnscreenPass.centerOpacityLocation = m_roundedOnscreenPass.shader->uniformLocation("centerOpacity");
        m_roundedOnscreenPass.cardContrastLocation = m_roundedOnscreenPass.shader->uniformLocation("cardContrast");
        m_roundedOnscreenPass.backgroundSizeLocation = m_roundedOnscreenPass.shader->uniformLocation("backgroundSize");
        m_roundedOnscreenPass.gradientTopLocation = m_roundedOnscreenPass.shader->uniformLocation("gradientTop");
        m_roundedOnscreenPass.gradientCenterLocation = m_roundedOnscreenPass.shader->uniformLocation("gradientCenter");
        m_roundedOnscreenPass.gradientCenterPositionLocation = m_roundedOnscreenPass.shader->uniformLocation("gradientCenterPosition");
        m_roundedOnscreenPass.gradientBottomLocation = m_roundedOnscreenPass.shader->uniformLocation("gradientBottom");

        qCDebug(KWIN_BLUR) << "Onscreen shader uniforms:"
                           << "mvp=" << m_roundedOnscreenPass.mvpMatrixLocation << "color=" << m_roundedOnscreenPass.colorMatrixLocation
                           << "offset=" << m_roundedOnscreenPass.offsetLocation << "halfpx=" << m_roundedOnscreenPass.halfpixelLocation
                           << "box=" << m_roundedOnscreenPass.boxLocation << "corner=" << m_roundedOnscreenPass.cornerRadiusLocation
                           << "opacity=" << m_roundedOnscreenPass.opacityLocation << "blurSize=" << m_roundedOnscreenPass.blurSizeLocation;
    }

    // Dual Kawase downsample pass
    m_downsamplePass.shader = ShaderManager::instance()->generateShaderFromFile(
        ShaderTrait::MapTexture, shaderPath(QStringLiteral("vertex"), QStringLiteral("vert")), shaderPath(QStringLiteral("downsample"), QStringLiteral("frag")));
    if (!m_downsamplePass.shader) {
        qCWarning(KWIN_BLUR) << "Failed to load downsampling pass shader";
        return;
    } else {
        m_downsamplePass.mvpMatrixLocation = m_downsamplePass.shader->uniformLocation("modelViewProjectionMatrix");
        m_downsamplePass.offsetLocation = m_downsamplePass.shader->uniformLocation("offset");
        m_downsamplePass.halfpixelLocation = m_downsamplePass.shader->uniformLocation("halfpixel");
    }

    // Dual Kawase upsample pass
    m_upsamplePass.shader = ShaderManager::instance()->generateShaderFromFile(
        ShaderTrait::MapTexture, shaderPath(QStringLiteral("vertex"), QStringLiteral("vert")), shaderPath(QStringLiteral("upsample"), QStringLiteral("frag")));
    if (!m_upsamplePass.shader) {
        qCWarning(KWIN_BLUR) << "Failed to load upsampling pass shader";
        return;
    } else {
        m_upsamplePass.mvpMatrixLocation = m_upsamplePass.shader->uniformLocation("modelViewProjectionMatrix");
        m_upsamplePass.offsetLocation = m_upsamplePass.shader->uniformLocation("offset");
        m_upsamplePass.halfpixelLocation = m_upsamplePass.shader->uniformLocation("halfpixel");
    }

    reconfigure(ReconfigureAll);

#if KWIN_BUILD_X11
    // X11: announce the blur-behind property atom
    if (effects->xcbConnection()) {
        net_wm_blur_region = effects->announceSupportProperty(s_blurAtomName, this);
    }
#endif

    // Announce blur support to clients. Only under a Wayland session:
    // effects->waylandDisplay() is null on pure X11, where surface blur
    // comes from the net_wm_blur_region atom path above instead.
    if (effects->waylandDisplay()) {
#if ACRYLIC_GLASS_WAYLAND_BACKGROUND_EFFECT_V1
        // Plasma 6.7: a single capability flag on the shared
        // background-effect manager replaces the per-protocol singletons.
        // Contrast/saturation is no longer a separate protocol.
        waylandServer()->backgroundEffectManager()->addBlurCapability();
#else
        // Pre-6.7: dedicated blur + contrast manager singletons, with
        // deferred teardown. The *ManagerInterface ctors dereference the
        // display immediately — so an unguarded `new` segfaults the effect
        // at load on X11 logins (hence the waylandDisplay() guard above).
        // Matches upstream Better Blur.
        if (!s_blurManagerRemoveTimer) {
            s_blurManagerRemoveTimer = new QTimer(QCoreApplication::instance());
            s_blurManagerRemoveTimer->setSingleShot(true);
            s_blurManagerRemoveTimer->callOnTimeout([]() {
                s_blurManager->remove();
                s_blurManager = nullptr;
            });
        }
        s_blurManagerRemoveTimer->stop();
        if (!s_blurManager) {
            s_blurManager = new BlurManagerInterface(effects->waylandDisplay(), s_blurManagerRemoveTimer);
        }

        if (!s_contrastManagerRemoveTimer) {
            s_contrastManagerRemoveTimer = new QTimer(QCoreApplication::instance());
            s_contrastManagerRemoveTimer->setSingleShot(true);
            s_contrastManagerRemoveTimer->callOnTimeout([]() {
                s_contrastManager->remove();
                s_contrastManager = nullptr;
            });
        }
        s_contrastManagerRemoveTimer->stop();
        if (!s_contrastManager) {
            s_contrastManager = new ContrastManagerInterface(effects->waylandDisplay(), s_contrastManagerRemoveTimer);
        }
#endif
    }

    QDBusConnection::sessionBus().connect(QStringLiteral("org.kde.plasmashell"),
        QStringLiteral("/org/kde/MacTahoe/Glass"), QStringLiteral("org.kde.MacTahoe.Glass"),
        QStringLiteral("setMenuCardEnabled"), this, SLOT(setMenuCardEnabled(int,QRect,bool)));
    QDBusConnection::sessionBus().connect(QStringLiteral("org.kde.plasmashell"),
        QStringLiteral("/org/kde/MacTahoe/Glass"), QStringLiteral("org.kde.MacTahoe.Glass"),
        QStringLiteral("prepareOpening"), this, SLOT(prepareOpening(QString,QRect)));
    QDBusConnection::sessionBus().connect(QStringLiteral("org.kde.plasmashell"),
        QStringLiteral("/org/kde/MacTahoe/Glass"), QStringLiteral("org.kde.MacTahoe.Glass"),
        QStringLiteral("requestInkPixels"), this, SLOT(slotInkPixels(int,QRect,QString,QByteArray)));
    QDBusConnection::sessionBus().connect(QStringLiteral("org.kde.plasmashell"),
        QStringLiteral("/org/kde/MacTahoe/Glass"), QStringLiteral("org.kde.MacTahoe.Glass"),
        QStringLiteral("windowsChanged"), this, SLOT(slotGlassWindows(QString)));
    QDBusConnection::sessionBus().send(QDBusMessage::createSignal(QStringLiteral("/org/kde/MacTahoe/Glass"),
        QStringLiteral("org.kde.MacTahoe.Glass"), QStringLiteral("requestWindows")));

    // EffectsHandler signal wiring
    connect(effects, &EffectsHandler::windowAdded, this, &BlurEffect::slotWindowAdded);
    connect(effects, &EffectsHandler::windowDeleted, this, &BlurEffect::slotWindowDeleted);
#if !defined(GLASS_X11)
    connect(effects, &EffectsHandler::viewRemoved, this, &BlurEffect::slotViewRemoved);
#endif
#if KWIN_BUILD_X11
    connect(effects, &EffectsHandler::propertyNotify, this, &BlurEffect::slotPropertyNotify);
    connect(effects, &EffectsHandler::xcbConnectionChanged, this, [this]() { net_wm_blur_region = effects->announceSupportProperty(s_blurAtomName, this); });
#endif

    // Prime the blur regions for windows that already exist at startup —
    // slotWindowAdded normally fires for new windows only.
    const auto stackingOrder = effects->stackingOrder();
    for (EffectWindow* window : stackingOrder) {
        slotWindowAdded(window);
    }

    m_valid = true;
}

/// Tear down the blur announcement. On pre-6.7 we defer manager removal —
/// KWin restarts compositing on backend swaps and recreating the
/// BlurManagerInterface immediately would race the surface teardown; the
/// 1 s settle window matches the upstream blur effect. On 6.7 the
/// capability flag is just dropped from the shared manager.
BlurEffect::~BlurEffect()
{
    // Shader failure returns before this instance announces blur support.
    // It must not revoke another effect's capability during recovery.
    if (!m_valid) {
        return;
    }
#if ACRYLIC_GLASS_WAYLAND_BACKGROUND_EFFECT_V1
    if (waylandServer()) {
        waylandServer()->backgroundEffectManager()->removeBlurCapability();
    }
#else
    if (s_blurManager) {
        s_blurManagerRemoveTimer->start(1000);
    }

    if (s_contrastManager) {
        s_contrastManagerRemoveTimer->start(1000);
    }
#endif
}

// Configuration

void BlurEffect::reconfigure(ReconfigureFlags)
{
    BlurConfig::self()->read();
    m_blurDecorations = BlurConfig::blurDecorations();
    const int backdropRate = BlurConfig::backdropRefreshRate();
    m_backdropInterval = backdropRate > 0 ? std::max(1, qRound(1000.0 / backdropRate)) : 0;

    // Window-class filter (whitelist vs blacklist) — the parser below handles
    // the ``$blank`` escape used by the KCM to represent empty entries.
    m_whitelist = BlurConfig::blurMatching();
    m_windowClasses.clear();
    const auto blank = QStringLiteral("blank");
    for (const auto& line : BlurConfig::windowClasses().split("\n", Qt::SkipEmptyParts)) {
        QString unescaped = "";
        bool consumed = false;
        for (qsizetype i = 0; i < line.size(); i++) {
            const auto character = line[i];
            if (character == QChar('$') && !consumed) {
                consumed = true;
                continue;
            }
            if (consumed) {
                const qsizetype skips = blank.size();
                if (line.mid(i, skips) == blank) {
                    consumed = false;
                    i += skips - 1;
                    continue;
                }
            }
            consumed = false;
            unescaped += character;
        }
        if (consumed) {
            unescaped += QChar('$');
        }
        m_windowClasses << unescaped;
    }

    configureMaterial();

    // Re-evaluate the cached blur region of every open window. Without this,
    // a settings change that affects which region is blurred (e.g. toggling
    // BlurDecorations, or editing the window-class match list) would not take
    // effect on already-open windows until each was next moved / resized /
    // re-decorated. addRepaintFull alone only repaints — it reads the stale
    // cached frame/content. Mirrors Better Blur's reconfigure loop.
    for (EffectWindow* w : effects->stackingOrder()) {
        updateBlurRegion(w);
    }

    // Republish samples after re-enable, even when the backdrop is static.
    for (auto &[window, data] : m_windows) {
        data.contrastTimer.invalidate();
        data.contrastGrid.clear();

        data.contrastColor = {};
    }
    effects->addRepaintFull();
}


void BlurEffect::setMenuCardEnabled(int pid, const QRect &frame, bool enabled)
{
    for (auto &[window, state] : m_windows) {
        if (window->window()->pid() != pid || state.contrastBounds != frame
            || window->frameGeometry().toAlignedRect() != frame) continue;
        if (state.panelMenuCard != enabled) {
            state.panelMenuCard = enabled;
            effects->addRepaint(window->frameGeometry().toAlignedRect());
        }
        return;
    }
}

void BlurEffect::slotInkPixels(int pid, const QRect &frame, const QString &role, const QByteArray &points)
{
    if (!BlurConfig::dynamicTinting() || points.size() > 128 * 1024) return;
    const auto entries = QJsonDocument::fromJson(points).array();
    if (entries.isEmpty() || entries.size() > 2048) return;
    for (auto *w : effects->stackingOrder()) {
        if (w->window()->pid() != pid || w->frameGeometry().toAlignedRect() != frame) continue;
        const auto client = w->window()->resourceClass();
        if (client != QStringLiteral("plasmashell") && client != QStringLiteral("org.kde.plasmashell")) continue;
        if (role != w->caption() && !(role == QStringLiteral("mttkde-panel-ink") && w->isDock())
            && !(role == QStringLiteral("mttkde-shell-menu") && w->isPopupWindow())) continue;
        auto &state = m_inkRequests[w];
        if (state.inkFrame != frame || state.inkRole != role || state.inkPixels.size() + entries.size() > 2048)
            state.inkPixels.clear();
        state.inkFrame = frame;
        state.inkRole = role;
        for (const auto &entry : entries) {
            const auto xy = entry.toArray();
            if (xy.size() != 2 || !xy[0].isDouble() || !xy[1].isDouble()) continue;
            const QPointF p(xy[0].toDouble(), xy[1].toDouble());
            if (QRectF(QPointF(), frame.size()).contains(p)) state.inkPixels.insert({p.x(), p.y()}, -1);
        }
        if (!deferInkRepaint(w, state)) effects->addRepaint(w->frameGeometry().toAlignedRect());
        return;
    }
}

void BlurEffect::slotGlassWindows(const QString &json)
{
    QList<QPair<qint64, QRect>> docks;
    const auto entries = QJsonDocument::fromJson(json.toUtf8()).array();
    if (entries.size() > 64) return;
    for (const auto &entry : entries) {
        const auto v = entry.toObject();
        const qint64 pid = v.value(QStringLiteral("pid")).toInteger();
        const QRect rect(v.value(QStringLiteral("x")).toInt(), v.value(QStringLiteral("y")).toInt(),
                         v.value(QStringLiteral("width")).toInt(), v.value(QStringLiteral("height")).toInt());
        if (pid > 0 && rect.isValid()) docks.append({pid, rect});
    }
    if (docks == m_dockWindows) return;
    m_dockWindows = docks;
    for (auto *w : effects->stackingOrder()) if (w->isDock()) updateBlurRegion(w);
    effects->addRepaintFull();
}

QString BlurEffect::componentFor(EffectWindow *w) const
{
    QString caption = w->caption();
    if (w->isDock()) {
        const QRect bounds = w->frameGeometry().toRect();
        for (const auto &dock : m_dockWindows) {
            if (dock.first == w->window()->pid() && dock.second == bounds) {
                caption = QStringLiteral("mttkde-dock");
                break;
            }
        }
    }
    return GlassMaterials::classify(w->window()->resourceClass(), caption, w->isDock(),
        w->isMenu() || w->isDropdownMenu() || w->isPopupMenu() || w->isPopupWindow(),
        w->isTooltip() || (w->isAppletPopup() || w->isNotification() || w->isCriticalNotification()), m_aboutTitle);
}

void BlurEffect::configureMaterial()
{
    const KConfigGroup group(BlurConfig::self()->config(), QStringLiteral("Effect-liquidglass"));
    const auto presets = QJsonDocument::fromJson(materialPresetsJson).array();
    const auto profile = GlassMaterials::readUnified(group, GlassMaterials::activePreset(group, presets));
    const auto values = profile.value(QStringLiteral("values")).toObject();
    QJsonObject profiles = ContrastPreset::defaults();
    const auto saved = QJsonDocument::fromJson(group.readEntry("AdaptiveContrastPreset", QByteArray())).object();
    if (!saved.isEmpty()) ContrastPreset::resolve(saved, profiles);
    const auto contrast = ContrastPreset::settings(profiles.value(QStringLiteral("controlcenter.glass")).toObject());
    // Translate the white-label L* separation into a linear luminance threshold.
    m_cardContrast = QVector2D(std::pow((116. - 100. * contrast.target) / 116., 3.),
                               0.7 * contrast.maximumShift / 255.);
    m_aboutTitle = i18nd("plasma_applet_org.kde.mac.tahoe.liquid.globalmenu", "About This Computer");
    const auto aboutApp = i18nd("plasma_applet_org.kde.mac.tahoe.liquid.globalmenu", "About %1", QStringLiteral("%1"));
    m_aboutAppPrefix = aboutApp.section(QStringLiteral("%1"), 0, 0);
    m_aboutAppSuffix = aboutApp.section(QStringLiteral("%1"), 1);
    const auto multipliers = profile.value(QStringLiteral("multipliers")).toObject();
    for (const auto &component : GlassMaterials::components) {
        m_geometryCalibration[component] = qBound(0.0, multipliers.value(component).toDouble(1), GlassMaterials::maxBevelMultiplier);
    }
    const auto geometry = GlassMaterials::geometryFrom(profile.value(QStringLiteral("geometry")).toObject());
    const auto ratio = [&geometry](const char *key) { return float(geometry.value(QLatin1String(key)).toDouble()); };
    const auto n = [&values](const char *key, double fallback, double lo, double hi) {
        return float(GlassMaterials::number(values, key, fallback, lo, hi));
    };
    SharedMaterial material;
    material.shader = GlassMaterials::shaderSettings(profile);
    const auto blur = GlassMaterials::blurSettings(n("BlurStrength", 5, 0, GlassMaterials::maxBlurStrength));
    material.iterations = blur.levels;
    material.offset = blur.offset;
    material.expand = blur.repaintPadding;
    material.optics = {ratio("BevelRatio"), ratio("BezelRatio"), ratio("RefractionRatio"), ratio("HighlightRatio"),
        ratio("ChromaticShiftRatio"), n("MagnifyGlassStrength", .02, 0, .2),
        n("HighlightStrength", .1, 0, GlassMaterials::maxHighlightStrength)};
    material.grain = n("NoiseStrength", 0, 0, 100) / 100;
    material.coverage = n("BlurCoverage", 1, 0, 1);
    material.color = colorTransformMatrix(n("Saturation", 1.33, 0, 5), n("Contrast", 1, 0, 5), n("Brightness", 1, 0, 5));
    material.light = GlassMaterials::finish(values, false);
    material.dark = GlassMaterials::finish(values, true);
    m_material = material;
}

int BlurEffect::repaintExpansion(EffectWindow *w) const
{
    const auto caption = w->caption();
    if (caption == QStringLiteral("mttkde-control-center") || caption == QStringLiteral("mttkde-notification-center")) {
        const auto rect = w->frameGeometry();
        return std::max(m_material.expand, int(std::ceil(.4f * GlassMaterials::referenceSize(rect.width(), rect.height()))));
    }
    return m_material.expand;
}

// Per-window state

/// Recompute the cached blur region + colour matrix for ``w``. Pulls
/// from the X11 property, the Wayland blur/contrast interfaces, the
/// internal QWindow property fallback, and the decoration plugin in
/// that order. Erases the entry entirely when the window has neither
/// content nor frame to blur — the next paint will then fall through
/// to KWin's default opaque path for free.
void BlurEffect::updateBlurRegion(EffectWindow* w)
{
    std::optional<Region> content;
    std::optional<Region> frame;
    std::optional<qreal> saturation;
    std::optional<qreal> contrast;

    // Xwayland still advertises blur through the X11 property on KWin 6.7+,
    // even though EffectWindow::readProperty was removed from that SDK.
#if KWIN_BUILD_X11
    [[maybe_unused]] bool legacyBlurPropertyMissing = false;
    if (net_wm_blur_region != XCB_ATOM_NONE && effects->xcbConnection() && w->windowId()) {
        // Bound the response and reject malformed/truncated properties instead
        // of treating them as the empty "blur the entire window" request.
        const auto cookie = xcb_get_property(effects->xcbConnection(), false,
            xcb_window_t(w->windowId()), net_wm_blur_region, XCB_ATOM_CARDINAL, 0, 16384);
        const std::unique_ptr<xcb_get_property_reply_t, decltype(&std::free)> reply(
            xcb_get_property_reply(effects->xcbConnection(), cookie, nullptr), &std::free);
        legacyBlurPropertyMissing = reply && reply->type == XCB_ATOM_NONE;
        if (reply && reply->type == XCB_ATOM_CARDINAL && reply->format == 32
            && reply->bytes_after == 0 && reply->value_len % 4 == 0) {
            Region region;
            const auto *cardinals = static_cast<const uint32_t *>(xcb_get_property_value(reply.get()));
            for (uint32_t i = 0; i < reply->value_len; i += 4) {
                const int x = int32_t(cardinals[i]);
                const int y = int32_t(cardinals[i + 1]);
                const uint32_t width = cardinals[i + 2];
                const uint32_t height = cardinals[i + 3];
                if (width > INT_MAX || height > INT_MAX
                    || int64_t(x) + width > INT_MAX || int64_t(y) + height > INT_MAX) {
                    region = Region();
                    break;
                }
                region += Xcb::fromXNative(Rect(x, y, int(width), int(height))).toRect();
            }
            // Invalid sizes must not authorize a full-window fallback.
            if (reply->value_len == 0 || !region.isEmpty()) content = region;
        }
    }

#if defined(GLASS_X11)
    // Plasma's translucent menus do not publish the legacy blur-region
    // property on X11. Only synthesize a full-client region for alpha
    // visuals belonging to plasmashell popup windows; opaque menus and
    // application popups keep their existing rendering path.
    if (legacyBlurPropertyMissing && !content.has_value() && effects->xcbConnection() && w->windowId()
        && w->window()->resourceClass() == QStringLiteral("plasmashell")
        && (w->isMenu() || w->isDropdownMenu() || w->isPopupMenu() || (w->isAppletPopup() || w->isNotification() || w->isCriticalNotification()))) {
        const auto attributesCookie = xcb_get_window_attributes(
            effects->xcbConnection(), xcb_window_t(w->windowId()));
        const std::unique_ptr<xcb_get_window_attributes_reply_t, decltype(&std::free)> attributes(
            xcb_get_window_attributes_reply(effects->xcbConnection(), attributesCookie, nullptr), &std::free);
        if (attributes && hasAlphaVisual(effects->xcbConnection(), attributes->visual)) {
            content = Region(w->contentsRect().toRect());
        }
    }
#endif
#endif

    // Wayland: prefer the protocol-driven blur/contrast surface state.
    if (SurfaceInterface* surface = w->surface()) {
#if ACRYLIC_GLASS_WAYLAND_BACKGROUND_EFFECT_V1
        // 6.7 exposes the blur region directly as a floating-point
        // RegionF (the ext_background_effect_v1 protocol). Convert it to
        // our integer Region rect-by-rect via toAlignedRect(), matching
        // upstream kwin-effects-glass. The contrast/saturation protocol
        // was dropped, so those stay at their defaults (the global colour
        // matrix still applies).
        const RegionF surfaceBlurRegion = surface->blurRegion();
        if (!surfaceBlurRegion.isEmpty()) {
            Region region;
            for (const RectF& rect : surfaceBlurRegion.rects()) {
                region += rect.toAlignedRect();
            }
            content = region;
        }
#else
        if (surface->blur()) {
            content = surface->blur()->region();
        }
        if (surface->contrast()) {
            saturation = surface->contrast()->saturation();
            contrast = surface->contrast()->contrast();
        }
#endif
#if defined(GLASS_WAYLAND)
        // A translucent standalone popup can expose glass without publishing
        // a blur region. Use its input area to stay inside client-side shadows.
        // In-window GTK popovers have no separate compositor surface.
        const auto name = w->window()->resourceClass();
        const bool plasma = name == QStringLiteral("plasmashell") || name == QStringLiteral("org.kde.plasmashell");
        const bool popup = w->isMenu() || w->isDropdownMenu() || w->isPopupMenu()
            || w->isPopupWindow() || (plasma && w->isAppletPopup());
        if (!content.has_value() && popup && !w->isTooltip()) {
            const auto *buffer = surface->buffer();
            const RectF rect(QPointF(0, 0), surface->size());
            const auto input = surface->input() & rect;
            if (buffer && buffer->hasAlphaChannel() && !input.isEmpty()
                    && !(input - surface->opaque()).isEmpty()) {
                Region region;
                const auto origin = w->contentsRect().topLeft().toPoint();
                for (const RectF &box : input.rects()) {
                    region += box.toAlignedRect().translated(origin);
                }
                if (!region.isEmpty()) content = region;
            }
        }
#endif
    }

    // Internal QWindow fallback: Plasma's internal windows attach a
    // ``kwin_blur`` dynamic property carrying the desired region.
    if (auto internal = w->internalWindow()) {
        const auto property = internal->property("kwin_blur");
        if (property.isValid()) {
            content = property.value<Region>();
        }
    }

    // GTK does not publish a blur protocol region. Keep its client blur
    // independent of the server-side decoration setting.
    const auto isNautilus = [](const QString &name) {
        return name.compare(QStringLiteral("org.gnome.Nautilus"), Qt::CaseInsensitive) == 0
            || name.compare(QStringLiteral("nautilus"), Qt::CaseInsensitive) == 0;
    };
    if (!content.has_value() && w->isNormalWindow()
        && (isNautilus(w->window()->resourceClass()) || isNautilus(w->window()->resourceName()))) {
        // An empty request means the entire client, without applying the
        // server-decoration content offset twice. It also avoids the
        // ambiguous QRect -> Region conversion in KWin 6.6.
        content = Region();
    }

    // Decoration-side blur: opt-in via the KDecoration3 protocol, else
    // implicit for normal windows (skip docks / menus / popups so their
    // own opaque chrome doesn't double-blur).
    if (m_blurDecorations && w->decorationHasAlpha() && decorationSupportsBlurBehind(w)) {
        frame = decorationBlurRegion(w);
    } else if (m_blurDecorations && !(w->isDock() || w->isTooltip() || w->isMenu() || w->isDropdownMenu() || w->isPopupMenu() || w->isPopupWindow() || (w->isAppletPopup() || w->isNotification() || w->isCriticalNotification()))) {
        frame = Rect(w->frameGeometry().translated(-w->x(), -w->y()).toRect());
    }

    // Commit (or evict).
    if (content.has_value() || frame.has_value()) {
        BlurEffectData& data = m_windows[w];
        data.content = content;
        data.frame = frame;
        data.clientShapes.clear();
        if (!w->decoration() && content.has_value() && !frame.has_value()
            && (w->isDock() || w->isTooltip() || w->isMenu() || w->isDropdownMenu()
                || w->isPopupMenu() || (w->isAppletPopup() || w->isNotification() || w->isCriticalNotification()) || w->isPopupWindow())) {
            QRegion clientRegion;
            for (const Rect &rect : content->rects()) {
                clientRegion += QRect(rect);
            }
            const bool history = w->caption() == QStringLiteral("mttkde-notification-center")
                && isProjectNotification(w->window()->resourceClass(), w->caption());
            data.clientShapes = clientBlurShapes(clientRegion & w->contentsRect().toRect(), history);
        }
        data.colorMatrix = colorTransformMatrix(saturation.value_or(1.0), contrast.value_or(1.0), 1.0);
        data.windowEffect = ItemEffect(w->windowItem());
#if ACRYLIC_GLASS_SCENE_DAMAGE
        // KWin collects damage after prePaintWindow. Register the sampling
        // bounds in its scene so partial backdrop updates repaint the blur.
        if (!data.backgroundEffect) {
            data.backgroundEffect = std::make_unique<BackgroundEffectItem>(w->windowItem());
        }
        data.backgroundEffect->setEffectBoundingRect(RectF(blurRegion(w).boundingRect()));
        data.backgroundEffect->setPixelsToExpandRepaintsBelowOpaqueRegions(repaintExpansion(w));
#endif
    } else {
        if (auto it = m_windows.find(w); it != m_windows.end()) {
            effects->makeOpenGLContextCurrent();
            m_windows.erase(it);
        }
    }
}

/// Wire signal forwarding so any later change to ``w``'s surface,
/// frame geometry, or decoration triggers an updateBlurRegion call.
/// Also runs an initial update so the cache is primed before the first
/// paint.
void BlurEffect::slotWindowAdded(EffectWindow* w)
{
    SurfaceInterface* surf = w->surface();

    if (surf) {
        windowBlurChangedConnections[w] = connect(surf, &SurfaceInterface::blurChanged, this, [this, w]() {
            if (w) {
                updateBlurRegion(w);
            }
        });

#if !ACRYLIC_GLASS_WAYLAND_BACKGROUND_EFFECT_V1
        // contrastChanged was removed with the 6.7 protocol merge.
        windowContrastChangedConnections[w] = connect(surf, &SurfaceInterface::contrastChanged, this, [this, w]() {
            if (w) {
                updateBlurRegion(w);
            }
        });
#endif
    }

    windowFrameGeometryChangedConnections[w] = connect(w, &EffectWindow::windowFrameGeometryChanged, this, [this, w]() {
        if (w) {
            updateBlurRegion(w);
        }
    });

    if (auto internal = w->internalWindow()) {
        internal->installEventFilter(this);
    }

    setupDecorationConnections(w);
    connect(w, &EffectWindow::windowDecorationChanged, this, [this, w]() {
        setupDecorationConnections(w);
        updateBlurRegion(w);
    });

    if (!windowWobblyConnections.contains(w)) {
        WobblyConnections connections;
        connections.start = connect(w, &EffectWindow::windowStartUserMovedResized, this,
            [this](EffectWindow* window) { slotWindowStartUserMovedResized(window); });
        connections.step = connect(w, &EffectWindow::windowStepUserMovedResized, this,
            [this](EffectWindow* window, const auto&) { slotWindowStepUserMovedResized(window); });
        connections.finish = connect(w, &EffectWindow::windowFinishUserMovedResized, this,
            [this](EffectWindow* window) { slotWindowFinishUserMovedResized(window); });
        windowWobblyConnections.insert(w, connections);
    }

    updateBlurRegion(w);
}

/// Tear down all per-window state. Each connection is looked up and
/// disconnected individually — the QMap stays consistent even if some
/// of the signals were never wired in the first place.
void BlurEffect::slotWindowDeleted(EffectWindow* w)
{
    if (auto it = m_windows.find(w); it != m_windows.end()) {
        effects->makeOpenGLContextCurrent();
        m_windows.erase(it);
    }
    m_inkRequests.erase(w);
    wobblyShapes.erase(w);

    if (auto it = windowBlurChangedConnections.find(w); it != windowBlurChangedConnections.end()) {
        disconnect(*it);
        windowBlurChangedConnections.erase(it);
    }

#if !ACRYLIC_GLASS_WAYLAND_BACKGROUND_EFFECT_V1
    if (auto it = windowContrastChangedConnections.find(w); it != windowContrastChangedConnections.end()) {
        disconnect(*it);
        windowContrastChangedConnections.erase(it);
    }
#endif

    if (auto it = windowFrameGeometryChangedConnections.find(w); it != windowFrameGeometryChangedConnections.end()) {
        disconnect(*it);
        windowFrameGeometryChangedConnections.erase(it);
    }

    if (auto it = windowWobblyConnections.find(w); it != windowWobblyConnections.end()) {
        disconnect(it->start);
        disconnect(it->step);
        disconnect(it->finish);
        windowWobblyConnections.erase(it);
    }
}

/// Drop the per-view scratch buffers (textures + framebuffers) for an
/// output that just disappeared. Each window's render map is keyed by
/// RenderView*, so we walk every window once.
#if !defined(GLASS_X11)
void BlurEffect::slotViewRemoved(KWin::RenderView* view)
{
    for (auto& [window, data] : m_windows) {
        if (auto it = data.render.find(view); it != data.render.end()) {
            effects->makeOpenGLContextCurrent();
            data.render.erase(it);
        }
    }
}
#endif

#if KWIN_BUILD_X11
/// X11 only: re-read the blur-behind property when the client updates
/// it. Filters out unrelated atoms cheaply before doing any work.
void BlurEffect::slotPropertyNotify(EffectWindow* w, long atom)
{
    if (w && atom == net_wm_blur_region && net_wm_blur_region != XCB_ATOM_NONE) {
        updateBlurRegion(w);
    }
}
#endif

/// Subscribe to ``blurRegionChanged`` on the window's decoration so
/// titlebar/edge blur stays in sync. No-op for undecorated windows.
void BlurEffect::setupDecorationConnections(EffectWindow* w)
{
    if (!w->decoration()) {
        return;
    }

    connect(w->decoration(), &KDecoration3::Decoration::blurRegionChanged, this, [this, w]() { updateBlurRegion(w); });
}

std::optional<WobblyShapeParameters> BlurEffect::readWobblyParameters(bool resizing) const
{
    Effect* wobbly = effects->findEffect(QStringLiteral("wobblywindows"));
    if (!wobbly) {
        return std::nullopt;
    }

    if (!wobbly->property(resizing ? "resizeWobble" : "moveWobble").toBool()) {
        return std::nullopt;
    }

    WobblyShapeParameters parameters;
    parameters.stiffness = wobbly->property("stiffness").toReal();
    parameters.drag = wobbly->property("drag").toReal();
    parameters.moveFactor = wobbly->property("moveFactor").toReal();
    parameters.minVelocity = wobbly->property("minVelocity").toReal();
    parameters.maxVelocity = wobbly->property("maxVelocity").toReal();
    parameters.stopVelocity = wobbly->property("stopVelocity").toReal();
    parameters.minAcceleration = wobbly->property("minAcceleration").toReal();
    parameters.maxAcceleration = wobbly->property("maxAcceleration").toReal();
    parameters.stopAcceleration = wobbly->property("stopAcceleration").toReal();
    // KWin X11 and older Wayland SDKs retain the original single-s
    // property spelling. A missing property converts to zero and would
    // silently disable our mesh for every drag on those backends.
    const QVariant xTessellation = wobbly->property("xTessellation");
    const QVariant yTessellation = wobbly->property("yTessellation");
    parameters.xTessellation = xTessellation.isValid()
        ? xTessellation.toInt() : wobbly->property("xTesselation").toInt();
    parameters.yTessellation = yTessellation.isValid()
        ? yTessellation.toInt() : wobbly->property("yTesselation").toInt();

    if (parameters.xTessellation <= 0 || parameters.yTessellation <= 0) {
        return std::nullopt;
    }
    return parameters;
}

void BlurEffect::slotWindowStartUserMovedResized(EffectWindow* w)
{
    if (!w || w->isSpecialWindow()) {
        return;
    }

    const bool resizing = w->isUserResize();
    if (!w->isUserMove() && !resizing) {
        return;
    }

    const std::optional<WobblyShapeParameters> parameters = readWobblyParameters(resizing);
    if (!parameters) {
        return;
    }

    const QPointF cursorPosition = Effect::cursorPos();
    const QRectF geometry = w->frameGeometry();
    auto it = wobblyShapes.find(w);
    if (it != wobblyShapes.end() && !it->second.retirePending()) {
        // Wobbly keeps its spring model and clock when a drag is released
        // and restarted before the previous motion has settled.
        it->second.beginMovedResized(cursorPosition, geometry, resizing);
    } else {
        if (it != wobblyShapes.end()) {
            wobblyShapes.erase(it);
        }
        wobblyShapes.try_emplace(w, *parameters, geometry, cursorPosition, resizing);
    }
}

void BlurEffect::slotWindowStepUserMovedResized(EffectWindow* w)
{
    if (auto it = wobblyShapes.find(w); it != wobblyShapes.end()) {
        it->second.shape().noteGeometryStep(w->frameGeometry());
    }
}

void BlurEffect::slotWindowFinishUserMovedResized(EffectWindow* w)
{
    if (auto it = wobblyShapes.find(w); it != wobblyShapes.end()) {
        it->second.shape().noteGeometryFinished(w->frameGeometry());
    }
}

void BlurEffect::advanceWobblyShape(RenderView* view, EffectWindow* w ACRYLIC_GLASS_PRESENT_TIME_PARAM)
{
    auto it = wobblyShapes.find(w);
    if (it == wobblyShapes.end()) {
        return;
    }

#if ACRYLIC_GLASS_KWIN_6_7
    const bool active = it->second.advance(view, w->frameGeometry());
#else
    const bool active = it->second.advance(presentTime, w->frameGeometry());
#endif
    if (!active) {
        wobblyShapes.erase(it);
    }
}

/// Catch ``kwin_blur`` dynamic property changes on internal QWindows
/// (Plasma's own popups use this path instead of the Wayland blur
/// interface). Returns ``false`` so other event filters still see the
/// event.
bool BlurEffect::eventFilter(QObject* watched, QEvent* event)
{
    auto internal = qobject_cast<QWindow*>(watched);

    if (internal && event->type() == QEvent::DynamicPropertyChange) {
        QDynamicPropertyChangeEvent* pe = static_cast<QDynamicPropertyChangeEvent*>(event);

        if (pe->propertyName() == "kwin_blur") {
            if (auto w = effects->findWindow(internal)) {
                updateBlurRegion(w);
            }
        }
    }

    return false;
}

// Feature gates

/// We opt out of auto-enable so the installer's kwinrc patch is the single
/// source of truth — see ``steps/acrylic_glass.py``.
bool BlurEffect::enabledByDefault()
{
    return false;
}

/// Cheapest possible support check — anything beyond OpenGL compositing
/// would require allocating GL resources, which we'd rather defer to the
/// constructor.
bool BlurEffect::supported()
{
    return effects->isOpenGLCompositing();
}

// Region helpers

/// True iff the active KDecoration opts into the blur-behind protocol by
/// declaring a non-null blur region.
bool BlurEffect::decorationSupportsBlurBehind(const EffectWindow* w) const
{
    return w->decoration() && !w->decoration()->blurRegion().isNull();
}

/// Restrict the decoration's declared blur region to the actual frame
/// (everything outside the client content rect). Stops the content area
/// from being double-blurred when the decoration claims a region that
/// overlaps it.
Region BlurEffect::decorationBlurRegion(const EffectWindow* w) const
{
    if (!decorationSupportsBlurBehind(w)) {
        return Region();
    }

    Region decorationRegion = Region(Rect(w->decoration()->rect().toAlignedRect())) - w->contentsRect().toRect();
    return decorationRegion.intersected(Region(w->decoration()->blurRegion()));
}

/// Compose the effective blur region from the cached per-window content
/// + frame masks. An empty ``content`` is special-cased to mean "blur
/// the whole window content rect" (Wayland blur protocol semantics).
Region BlurEffect::blurRegion(EffectWindow* w) const
{
    Region region;

    if (auto it = m_windows.find(w); it != m_windows.end()) {
        const std::optional<Region>& content = it->second.content;
        const std::optional<Region>& frame = it->second.frame;
        const bool clientPopup = !w->decoration() && (w->isDock() || w->isTooltip()
            || w->isMenu() || w->isDropdownMenu() || w->isPopupMenu()
            || (w->isAppletPopup() || w->isNotification() || w->isCriticalNotification()) || w->isPopupWindow());

        if (content.has_value()) {
            if (content->isEmpty()) {
                // Empty optional → "blur everything inside the content rect".
                region = Rect(w->contentsRect().toRect());
            } else if (w->decoration()) {
                region = content->translated(w->contentsRect().topLeft().toPoint()) & w->contentsRect().toRect();
            } else {
                region = *content & w->contentsRect().toRect();
            }

            if (frame.has_value() && !clientPopup) {
                region += frame.value();
            }
        } else if (frame.has_value() && !clientPopup) {
            region = frame.value();
        }
    }

    return region;
}

// Per-frame entry points

/// Reset per-frame accumulators and remember which view we're painting
/// so prePaintWindow / blur can attribute their dirty regions correctly.
void BlurEffect::prePaintScreen(ScreenPrePaintData& data ACRYLIC_GLASS_PRESENT_TIME_PARAM)
{
    m_paintedDeviceArea = Region();
    m_currentDeviceBlur = Region();
#if defined(GLASS_X11)
    m_currentView = nullptr;
#else
    m_currentView = data.view;
#endif

    effects->prePaintScreen(data ACRYLIC_GLASS_PRESENT_TIME_ARG);
}

/// Expand the dirty / opaque regions so the Kawase chain has the
/// surrounding pixels it needs to sample, and so KWin doesn't occlude
/// (= skip) the background behind our blur area as a perf optimisation.
#if defined(GLASS_X11)
void BlurEffect::prePaintWindow(EffectWindow* w, WindowPrePaintData& data ACRYLIC_GLASS_PRESENT_TIME_PARAM)
#else
void BlurEffect::prePaintWindow(RenderView* view, EffectWindow* w, WindowPrePaintData& data ACRYLIC_GLASS_PRESENT_TIME_PARAM)
#endif
{
#if defined(GLASS_X11)
    m_currentView = w->screen();
#endif
    // The Plasma shell role may arrive after the first blur region. KWin
    // exposes no window-type change signal; discard an earlier implicit
    // rectangular frame as soon as the window becomes an applet popup.
    if (!w->decoration() && (w->isDock() || w->isTooltip() || w->isMenu()
        || w->isDropdownMenu() || w->isPopupMenu() || (w->isAppletPopup() || w->isNotification() || w->isCriticalNotification()) || w->isPopupWindow())) {
        const auto it = m_windows.find(w);
        if (it != m_windows.end() && it->second.frame.has_value()) {
            updateBlurRegion(w);
        }
    }
#if defined(GLASS_X11)
    effects->prePaintWindow(w, data ACRYLIC_GLASS_PRESENT_TIME_ARG);
    advanceWobblyShape(m_currentView, w ACRYLIC_GLASS_PRESENT_TIME_ARG);
#else
    effects->prePaintWindow(view, w, data ACRYLIC_GLASS_PRESENT_TIME_ARG);
    advanceWobblyShape(view, w ACRYLIC_GLASS_PRESENT_TIME_ARG);
#endif

#if ACRYLIC_GLASS_WAYLAND_BACKGROUND_EFFECT_V1
    // On KWin 6.7+ the ext_background_effect_v1 machinery owns the
    // dirty/opaque bookkeeping, so no manual pass is needed. The
    // WindowPrePaintData::deviceOpaque / devicePaint members it poked are
    // gone; the effect just marks the window translucent so KWin paints
    // the background we sample. Matches upstream kwin-effects-glass.
#if !defined(GLASS_X11)
    Q_UNUSED(view)
#endif
    if (!blurRegion(w).isEmpty()) {
        data.setTranslucent();
    }
#else
    // 1. The visible blur area for this window, mapped to device px.
#if defined(GLASS_X11)
    const Region blurArea = QRectF(blurRegion(w).boundingRect()).translated(w->pos()).toAlignedRect();
#else
    const Region blurArea = view->mapToDeviceCoordinatesAligned(QRectF(blurRegion(w).boundingRect()).translated(w->pos()));
#endif

    if (!blurArea.isEmpty()) {
        // 2. FORCE TRANSPARENCY: Remove the blur area from the opaque
        // region. Otherwise KWin "occludes" (= skips) the rendering of
        // whatever sits behind us, and our blur reads stale pixels.
#if defined(GLASS_X11)
        data.opaque -= blurArea;
#else
        data.deviceOpaque -= blurArea;
#endif

        // 3. EXPAND PAINT REGION: Pull in pixels from slightly outside
        // the visible bounds so refraction / Kawase taps near the rim
        // sample real content, not whatever was left in the buffer.
        Region expandedBlur = blurArea;
        const int expandSize = repaintExpansion(w);
        for (const Rect& rect : blurArea.rects()) {
            expandedBlur += rect.adjusted(-expandSize, -expandSize, expandSize, expandSize);
        }

        // Ensure the compositor actually paints the background we need to sample.
#if defined(GLASS_X11)
        data.paint += (expandedBlur - data.opaque);
#else
        data.devicePaint += (expandedBlur - data.deviceOpaque);
#endif
    }

    // Carry over the blur "damage" to windows lower in the stack so they
    // also repaint — otherwise a moving window behind a stationary glass
    // surface leaves trails.
#if defined(GLASS_X11)
    if (m_paintedDeviceArea.intersects(blurArea) || data.paint.intersects(blurArea)) {
        data.paint += blurArea;
    }
    m_currentDeviceBlur += blurArea;
    m_paintedDeviceArea -= data.opaque;
    m_paintedDeviceArea += data.paint;
#else
    if (m_paintedDeviceArea.intersects(blurArea) || data.devicePaint.intersects(blurArea)) {
        data.devicePaint += blurArea;
    }

    m_currentDeviceBlur += blurArea;
    m_paintedDeviceArea -= data.deviceOpaque;
    m_paintedDeviceArea += data.devicePaint;
#endif
#endif
}

/// Master gate: every disqualifying condition (fullscreen effect active,
/// desktop window, the xwaylandvideobridge screen-share helper, Spectacle's
/// capture overlay, class-filter mismatch, transformed window) short-
/// circuits to ``false``. ``WindowForceBlurRole`` is the per-window
/// override Plasma uses to opt specific windows in regardless.
bool BlurEffect::shouldBlur(const EffectWindow* w, int mask, const WindowPaintData& data) const
{
    if (effects->activeFullScreenEffect() && !w->data(WindowForceBlurRole).toBool()) {
        return false;
    }

    if (w->isDesktop()) {
        return false;
    }

    // Class / resource filter — whitelist OR blacklist depending on the
    // BlurMatching kcfg toggle.
    const auto windowClass = w->window()->resourceClass();
    const auto resourceName = w->window()->resourceName();

    // VirtualBox's VM surface carries the guest's fullscreen/seamless
    // content and transparent cutouts. Painting forced glass behind it
    // fills those cutouts with a desktop-sized sheet (issue #90). Keep
    // this outside the configurable match modes so existing installs
    // and custom lists are protected too. The VirtualBox manager has a
    // different class and keeps its normal appearance.
    if (windowClass.compare(QStringLiteral("VirtualBoxVM"), Qt::CaseInsensitive) == 0
        || resourceName.compare(QStringLiteral("VirtualBoxVM"), Qt::CaseInsensitive) == 0) {
        return false;
    }

    // xwaylandvideobridge is the helper that bridges Wayland windows into
    // XWayland for screen sharing (Discord / OBS / browser capture). It
    // maps an invisible, screen-sized surface that must never be blurred —
    // otherwise it paints a fullscreen glass sheet over the whole desktop.
    // This is an unconditional skip placed before the whitelist/blacklist
    // branch so it holds in either matching mode (a default config entry
    // would invert to "only blur the bridge" under whitelist mode). Matches
    // the hardcoded exclusion in upstream KWin / Better Blur — case-
    // sensitive against the lowercase resourceClass KWin reports.
    if (windowClass == QStringLiteral("xwaylandvideobridge")) {
        return false;
    }

    // Spectacle's full-screen capture / rectangular-region overlay must
    // never be blurred — otherwise the selector frosts the frozen desktop
    // and the glass can bake into the saved screenshot. Gate on the
    // overlay / active layer so Spectacle's ordinary settings window (in
    // the normal layer) still blurs. Same unconditional placement as the
    // bridge skip; mirrors the hardcoded exclusion in upstream Better Blur.
    const auto layer = w->window()->layer();
    if ((windowClass == QStringLiteral("spectacle") || windowClass == QStringLiteral("org.kde.spectacle"))
        && (layer == OverlayLayer || layer == ActiveLayer)) {
        return false;
    }
    const auto matches = m_windowClasses.contains(windowClass) || m_windowClasses.contains(resourceName);

    if ((m_whitelist && !matches) || (!m_whitelist && matches)) {
        return false;
    }

    // Skip transformed windows unless Wobbly Windows is driving this
    // particular window. Wobbly keeps WindowPaintData at 1x/identity and
    // supplies geometry through its own WindowQuadList, but still sets
    // PAINT_WINDOW_TRANSFORMED. Dropping the glass for that flag caused
    // the start/end drag flash. Overview, present-windows and other
    // transforms remain excluded.
    bool scaled = !qFuzzyCompare(data.xScale(), 1.0) || !qFuzzyCompare(data.yScale(), 1.0);
    bool translated = data.xTranslation() || data.yTranslation();
    const bool wobblyTransformed = (mask & PAINT_WINDOW_TRANSFORMED)
        && std::any_of(wobblyShapes.cbegin(), wobblyShapes.cend(), [w](const auto& entry) { return entry.first == w; });

    if ((scaled || translated) && !w->data(WindowForceBlurRole).toBool()) {
        return false;
    }

    if ((mask & PAINT_WINDOW_TRANSFORMED) && !wobblyTransformed && !w->data(WindowForceBlurRole).toBool()) {
        return false;
    }

    return true;
}

// A scrolling Apps grid changes many glyph positions between snapshots. Merge
// incoming requests and damage into one trailing repaint of the latest frame.
bool BlurEffect::deferInkRepaint(EffectWindow *w, InkRequest &request)
{
    const int interval = request.inkRole == QStringLiteral("mttkde-apps") ? 250 : 80;
    if (!request.timer.isValid()) return false;
    const auto remaining = interval - request.timer.elapsed();
    if (remaining <= 0) return false;
    if (!request.scheduled) {
        request.scheduled = true;
        QTimer::singleShot(std::chrono::milliseconds(remaining), Qt::PreciseTimer, this, [this, w] {
            const auto it = m_inkRequests.find(w);
            if (it == m_inkRequests.end()) return;
            it->second.scheduled = false;
            effects->addRepaint(w->frameGeometry().toAlignedRect());
        });
    }
    return true;
}

// Sample installed shell text even on a fully transparent surface with no blur region.
void BlurEffect::readInkPixels(const RenderTarget &renderTarget, const RenderViewport &viewport,
                                EffectWindow *w, const Region &damage)
{
    const auto found = m_inkRequests.find(w);
    if (found == m_inkRequests.end() || !BlurConfig::dynamicTinting()) return;
    auto &request = found->second;
    if (request.inkFrame != w->frameGeometry().toAlignedRect()) return;
    if (deferInkRepaint(w, request)) return;
    request.timer.start();
    auto *target = renderTarget.framebuffer();
    struct Sample { int column; QPair<double, double> key; };
    QMap<int, QList<Sample>> rows;
    for (auto it = request.inkPixels.cbegin(); target && it != request.inkPixels.cend(); ++it) {
        const auto key = it.key();
        const QPointF logical = QPointF(key.first, key.second) + w->frameGeometry().topLeft();
        const QPoint cell(qFloor(logical.x()), qFloor(logical.y()));
        if (!request.inkFrame.contains(cell) || !viewport.renderRect().contains(logical)) continue;
#if defined(GLASS_X11)
        if (!damage.contains(viewport.mapToRenderTarget(cell))) continue;
#else
        if (!damage.contains(viewport.mapToDeviceCoordinatesAligned(Rect(cell, QSize(1, 1))).topLeft())) continue;
#endif

        const QPointF device = viewport.mapToRenderTarget(logical);
        const QPoint pixel(qFloor(device.x()), qFloor(device.y()));
        if (QRect(QPoint(), target->size()).contains(pixel))
            rows[target->size().height() - 1 - pixel.y()].append({pixel.x(), key});
    }
    QJsonArray changed;
    if (!rows.isEmpty()) {
        GLFramebuffer::pushFramebuffer(target);
        GLint packBuffer = 0;
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &packBuffer);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        const std::array<GLenum, 3> names{GL_PACK_ROW_LENGTH, GL_PACK_SKIP_ROWS, GL_PACK_SKIP_PIXELS};
        std::array<GLint, 3> values{};
        for (size_t i = 0; i < names.size(); ++i) {
            glGetIntegerv(names[i], &values[i]);
            glPixelStorei(names[i], 0);
        }
        for (auto row = rows.cbegin(); row != rows.cend(); ++row) {
            int first = target->size().width(), last = 0;
            for (const auto &sample : *row) {
                first = std::min(first, sample.column);
                last = std::max(last, sample.column);
            }
            QByteArray scanline((last - first + 1) * 4, 0);
            glReadPixels(first, row.key(), last - first + 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, scanline.data());
            for (const auto &sample : *row) {
                const auto *rgb = reinterpret_cast<const uchar *>(scanline.constData()) + 4 * (sample.column - first);
                const int color = (int(rgb[0]) << 16) | (int(rgb[1]) << 8) | rgb[2];
                auto &old = request.inkPixels[sample.key];
                if (old == color) continue;
                old = color;
                changed.append(QJsonArray{sample.key.first, sample.key.second, color});
            }
        }
        for (size_t i = 0; i < names.size(); ++i) glPixelStorei(names[i], values[i]);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, packBuffer);
        GLFramebuffer::popFramebuffer();
    }
    if (!changed.isEmpty()) {
        auto reply = QDBusMessage::createTargetedSignal(QStringLiteral("org.kde.plasmashell"),
            QStringLiteral("/org/kde/MacTahoe/Glass"), QStringLiteral("org.kde.MacTahoe.Glass"),
            QStringLiteral("inkPixels"));
        reply << int(w->window()->pid()) << request.inkFrame << request.inkRole
              << QJsonDocument(changed).toJson(QJsonDocument::Compact);
        QDBusConnection::sessionBus().send(reply);
    }
}

QByteArray BlurEffect::readBackdropGrid(const RenderTarget &renderTarget, const RenderViewport &viewport,
                                       const QRect &area, int side)
{
    auto &texture = side == 8 ? m_openingTexture : m_contrastTexture;
    auto &framebuffer = side == 8 ? m_openingFramebuffer : m_contrastFramebuffer;
    if (!texture) {
        texture = GLTexture::allocate(GL_RGBA8, QSize(side, side));
        if (texture) {
            texture->setFilter(GL_LINEAR);
            texture->setWrapMode(GL_CLAMP_TO_EDGE);
            framebuffer = std::make_unique<GLFramebuffer>(texture.get());
        }
    }
    if (!framebuffer || !framebuffer->valid()) return {};
    framebuffer->blitFromRenderTarget(renderTarget, viewport, area, QRect(0, 0, side, side));
    GLFramebuffer::pushFramebuffer(framebuffer.get());
    QByteArray pixels(side * side * 4, Qt::Uninitialized);
    GLint packBuffer = 0;
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &packBuffer);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    const std::array<GLenum, 3> packNames{GL_PACK_ROW_LENGTH, GL_PACK_SKIP_ROWS, GL_PACK_SKIP_PIXELS};
    std::array<GLint, 3> packValues{};
    for (size_t i = 0; i < packNames.size(); ++i) {
        glGetIntegerv(packNames[i], &packValues[i]);
        glPixelStorei(packNames[i], 0);
    }
    glReadPixels(0, 0, side, side, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    for (size_t i = 0; i < packNames.size(); ++i) glPixelStorei(packNames[i], packValues[i]);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, packBuffer);
    GLFramebuffer::popFramebuffer();
    return pixels;
}

void BlurEffect::prepareOpening(const QString &id, const QRect &frame)
{
    if (effects->isScreenLocked() || id.isEmpty() || id.size() > 40 || frame.isEmpty()) return;
    if (m_openingFrames.size() >= 32) m_openingFrames.clear();
    m_openingFrames.insert(id, frame);
    // Reconstruct the destination behind the panel before Plasma maps the popup.
    effects->addRepaint(Rect(frame));
    for (auto *panel : effects->stackingOrder()) {
        if (!panel->isDock()) continue;
        const auto name = panel->window()->resourceClass();
        if (name != QStringLiteral("plasmashell") && name != QStringLiteral("org.kde.plasmashell")) continue;
        effects->addRepaint(panel->frameGeometry().toAlignedRect());
    }
}

void BlurEffect::readOpeningBackdrops(const RenderTarget &target, const RenderViewport &viewport, EffectWindow *w)
{
    if (m_openingFrames.isEmpty() || !w->isDock()) return;
    const auto name = w->window()->resourceClass();
    if (name != QStringLiteral("plasmashell") && name != QStringLiteral("org.kde.plasmashell")) return;
    for (auto it = m_openingFrames.begin(); it != m_openingFrames.end();) {
        const auto area = it.value().intersected(QRectF(viewport.renderRect()).toAlignedRect());
        if (!viewport.renderRect().contains(QPointF(it.value().center())) || area.isEmpty()) { ++it; continue; }
        constexpr int side = 8;
        const auto pixels = readBackdropGrid(target, viewport, area, side);
        QByteArray rgb;
        if (!pixels.isEmpty()) {
            rgb.reserve(side * side * 3);
            for (int y = side - 1; y >= 0; --y)
                for (int x = 0; x < side; ++x)
                    rgb.append(pixels.constData() + 4 * (y * side + x), 3);
        }
        auto reply = QDBusMessage::createTargetedSignal(QStringLiteral("org.kde.plasmashell"),
            QStringLiteral("/org/kde/MacTahoe/Glass"), QStringLiteral("org.kde.MacTahoe.Glass"),
            QStringLiteral("openingBackdrop"));
        reply << it.key() << area << rgb;
        QDBusConnection::sessionBus().send(reply);
        it = m_openingFrames.erase(it);
    }
}

AcrylicGlassDrawWindowResult BlurEffect::drawWindow(
    const RenderTarget& renderTarget, const RenderViewport& viewport, EffectWindow* w, int mask, const Region& deviceRegion, WindowPaintData& data)
{
    readOpeningBackdrops(renderTarget, viewport, w);
    blur(renderTarget, viewport, w, mask, deviceRegion, data);
    readInkPixels(renderTarget, viewport, w, deviceRegion);

#if ACRYLIC_GLASS_KWIN_6_8
    return effects->drawWindow(renderTarget, viewport, w, mask, deviceRegion, data);
#else
    effects->drawWindow(renderTarget, viewport, w, mask, deviceRegion, data);
#endif
}

// Noise grain texture

// Main blur pipeline

/// The whole show. Walked by drawWindow() for every blurred window in
/// the current frame. Phases (each preceded by a ``// <name>`` section
/// header below):
///
///   1. Bail-out gates (no cached data, shouldBlur says no).
///   2. Compute the effective blur shape, applying any window transform.
///   3. Reallocate per-view framebuffers if size / format changed.
///   4. Blit the background into framebuffers[0].
///   5. Upload the offscreen + onscreen vertex geometry.
///   6. Run the Kawase downsample / upsample loop (skipped at offset 0).
///   7. Resolve the per-window corner radius (window vs dock vs popup).
///   8. Configure + draw the onscreen pass — SDF, drift, lens, rim.
///   9. Optional grain pass on top of the blurred result.
void BlurEffect::blur(
    const RenderTarget& renderTarget, const RenderViewport& viewport, EffectWindow* w, int mask, const Region& deviceRegion, WindowPaintData& data)
{
    // 1. Bail-out gates
    auto it = m_windows.find(w);
    if (it == m_windows.end()) {
        return;
    }

    BlurEffectData& blurInfo = it->second;
    if (!shouldBlur(w, mask, data)) {
        return;
    }

    if (w->caption() == QStringLiteral("mttkde-control-center")) {
        // The first scaled tile regions arrive with the opening frame.
        constexpr int glassRevealRole = 0x4d54475a;
        const int duration = w->data(glassRevealRole).toInt();
        if (duration == 0) {
            blurInfo.glassReveal = 1.0f;
        } else if (blurInfo.clientShapes.isEmpty()) {
            return;
        } else if (!w->isDeleted()) {
            if (!blurInfo.glassRevealTimer.isValid()) blurInfo.glassRevealTimer.start();
            const float t = std::min(1.0f, float(blurInfo.glassRevealTimer.elapsed()) / duration);
            const float remaining = 1.0f - t;
            // Give the first enlarged frame visible glass, then resolve the
            // remaining strength along the same out-cubic curve as the zoom.
            constexpr float initialReveal = 0.35f;
            blurInfo.glassReveal = 1.0f - (1.0f - initialReveal) * remaining * remaining * remaining;
            if (t < 1.0f) effects->addRepaint(w->frameGeometry().toAlignedRect());
        }
        if (blurInfo.glassReveal == 0.0f) return;
    }

    // Decoration blur may synthesize a frame even for a fullscreen game.
    // Skip its capture and shaders only when the client covers the entire
    // frame. Recheck at draw time for opacity animations and buffer changes.
    if (w->isFullScreen() && !w->decoration() && !blurInfo.content.has_value()
        && data.opacity() == 1.0 && w->opacity() == 1.0
        && !(mask & PAINT_WINDOW_TRANSFORMED) && !w->data(WindowForceBlurRole).toBool()
        && !BlurConfig::roundCornersOfMaximizedWindows()) {
        const auto *surface = w->windowItem()->surfaceItem();
        if (surface && surface->opacity() == 1.0 && w->windowItem()->opacity() == 1.0
            && surface->mapToScene(surface->rect()) == w->frameGeometry()) {
            const auto opaque = surface->opaque();
            for (const auto &rect : opaque.rects()) {
                if (QRectF(rect).contains(QRectF(surface->rect()))) return;
            }
        }
    }
    BlurRenderData& renderInfo = blurInfo.render[m_currentView];

    // A single downsample with widely spaced finish taps splits backdrop
    // edges into copies. Reconstruct a compact pyramid instead, and avoid
    // leaking a sharp image through the centre of the blurred material.
    const auto component = componentFor(w);
    const auto &material = m_material;
    const auto &optics = material.optics;
    const float calibration = m_geometryCalibration.value(component, 1.0f);
    const float centerOpacity = material.coverage;
    // Sharp surfaces sample the full-resolution capture. The tile shadow is
    // procedural, so it has no use for a downsampled texture either.
    const float blurOffset = material.offset;
    const size_t iterationCount = blurOffset > 0.0f ? material.iterations : 0;

    // 2. Effective blur shape
    // Wobbly supplies its deformation through WindowQuadList rather than
    // WindowPaintData. Mirror its cubic surface here and expand the
    // background capture to the real, non-linear silhouette.
    const auto wobblyIt = wobblyShapes.find(w);
    const bool wobblySurface = wobblyIt != wobblyShapes.end();
    const QRectF frameRect = w->frameGeometry();

    const bool history = w->caption() == QStringLiteral("mttkde-notification-center")
        && isProjectNotification(w->window()->resourceClass(), w->caption());
    // A thin slice at the bottom of the list can also rasterize as a rectangle.
    const ClientBlurShape *header = nullptr;
    if (history && !blurInfo.clientShapes.isEmpty()) {
        const auto &first = *std::min_element(blurInfo.clientShapes.cbegin(), blurInfo.clientShapes.cend(),
            [](const auto &a, const auto &b) { return a.bounds.top() < b.bounds.top(); });
        if (first.radius == 0.0f && first.rasterClip.isEmpty()) header = &first;
    }
    const bool seamlessBackdrop = !blurInfo.clientShapes.isEmpty()
        && (history || (blurInfo.clientShapes.size() >= 2 && w->caption() == QStringLiteral("mttkde-control-center")));
    const float backdropReference = GlassMaterials::referenceSize(frameRect.width(), frameRect.height());
    const float backdropFeather = backdropReference * .4f;
    Region blurShape = blurRegion(w).translated(w->pos().toPoint());
    if (!wobblySurface && !blurInfo.clientShapes.isEmpty()) {
        // Integer scanline clipping cuts off the shader's fractional coverage.
        // Rasterize complete tile bounds; the SDF supplies the curved edge.
        blurShape = Region();
        for (const auto &shape : blurInfo.clientShapes) {
            if (shape.rasterClip.isEmpty())
                blurShape += shape.bounds.translated(w->pos().toPoint());
            else
                for (const auto &rect : shape.rasterClip)
                    blurShape += rect.translated(w->pos().toPoint());
        }
    }
    if (!wobblySurface) {
        if (data.xScale() != 1 || data.yScale() != 1) {
            QPoint pt = blurShape.boundingRect().topLeft();
            Region scaledShape;

            for (const Rect& r : blurShape.rects()) {
                const QPointF topLeft(
                    pt.x() + (r.x() - pt.x()) * data.xScale() + data.xTranslation(), pt.y() + (r.y() - pt.y()) * data.yScale() + data.yTranslation());
                const QPoint bottomRight(std::floor(topLeft.x() + r.width() * data.xScale()) - 1, std::floor(topLeft.y() + r.height() * data.yScale()) - 1);
                scaledShape += QRect(QPoint(std::floor(topLeft.x()), std::floor(topLeft.y())), bottomRight);
            }

            blurShape = scaledShape;
        } else if (data.xTranslation() || data.yTranslation()) {
            blurShape.translate(std::round(data.xTranslation()), std::round(data.yTranslation()));
        }
    }

    QRect backgroundRect;
    if (wobblySurface) {
        const QRectF mappedBounds = wobblyIt->second.shape().mappedBounds(frameRect);
        const QPointF frameOrigin(w->x(), w->y());
        const QPointF transformedTopLeft(
            frameOrigin.x() + (mappedBounds.left() - frameOrigin.x()) * data.xScale() + data.xTranslation(),
            frameOrigin.y() + (mappedBounds.top() - frameOrigin.y()) * data.yScale() + data.yTranslation());
        const QPointF transformedBottomRight(
            frameOrigin.x() + (mappedBounds.right() - frameOrigin.x()) * data.xScale() + data.xTranslation(),
            frameOrigin.y() + (mappedBounds.bottom() - frameOrigin.y()) * data.yScale() + data.yTranslation());
        backgroundRect = QRectF(transformedTopLeft, transformedBottomRight)
                            .adjusted(-2.0, -2.0, 2.0, 2.0)
                            .toAlignedRect();
    } else {
        backgroundRect = blurShape.boundingRect();
        // The seamless backdrop shadow reaches past the tiles: capture and draw
        // it over the window's transparent margin too, or it ends in a hard edge.
        if (seamlessBackdrop) {
            const int reach = int(std::ceil(backdropFeather));
            const QRectF frame = w->frameGeometry();
            const QRectF moved{w->x() + (frame.x() - w->x()) * data.xScale() + data.xTranslation(),
                               w->y() + (frame.y() - w->y()) * data.yScale() + data.yTranslation(),
                               frame.width() * data.xScale(), frame.height() * data.yScale()};
            backgroundRect = backgroundRect.adjusted(-reach, -reach, reach, reach) & moved.toAlignedRect();
        }
    }

    if (backgroundRect.isEmpty()) {
        return;
    }

#if defined(GLASS_X11)
    const QRect deviceBackgroundRect = agSnapToPixelGrid(viewport.mapToRenderTarget(backgroundRect));
    const QRect scaledBackgroundRect(QPoint(0, 0), deviceBackgroundRect.size());
#else
    const QRect scaledBackgroundRect = agSnapToPixelGrid(scaledRect(backgroundRect, viewport.scale()));
    const QRect deviceBackgroundRect = agSnapToPixelGrid(viewport.mapToDeviceCoordinates(backgroundRect));
#endif
    const auto opacity = data.opacity();

    // Intersect the shape with the deviceRegion clip — empty after the
    // intersection means everything is clipped and there's nothing to draw.
#if ACRYLIC_GLASS_WAYLAND_BACKGROUND_EFFECT_V1
    const bool finiteClip = deviceRegion != Region::infinite();
#else
    const bool finiteClip = true;
#endif
    QList<RectF> effectiveShape;
    if (!wobblySurface) {
        effectiveShape.reserve(blurShape.rects().size());
#if ACRYLIC_GLASS_WAYLAND_BACKGROUND_EFFECT_V1
        if (deviceRegion != Region::infinite()) {
#else
        {
#endif
            for (const Rect& clipRect : deviceRegion.rects()) {
                const RectF deviceClipRect = clipRect.translated(-deviceBackgroundRect.topLeft());
                for (const Rect& shapeRect : blurShape.rects()) {
#if defined(GLASS_X11)
                    const RectF deviceShapeRect = viewport.mapToRenderTarget(shapeRect)
                        .translated(-deviceBackgroundRect.topLeft());
#else
                    const RectF deviceShapeRect = shapeRect.translated(-backgroundRect.topLeft()).scaled(viewport.scale()).rounded();
#endif
                    if (const QRectF intersected = deviceClipRect.intersected(deviceShapeRect); !intersected.isEmpty()) {
                        effectiveShape.append(intersected);
                    }
                }
            }
#if ACRYLIC_GLASS_WAYLAND_BACKGROUND_EFFECT_V1
        } else {
            for (const Rect& rect : blurShape.rects()) {
#if defined(GLASS_X11)
                effectiveShape.append(viewport.mapToRenderTarget(rect).translated(-deviceBackgroundRect.topLeft()));
#else
                effectiveShape.append(rect.translated(-backgroundRect.topLeft()).scaled(viewport.scale()).rounded());
#endif
            }
        }
#else
        }
#endif
        if (effectiveShape.isEmpty()) {
            return;
        }
    } else if (finiteClip && (deviceRegion & deviceBackgroundRect).isEmpty()) {
        return;
    }

    std::vector<GLVertex2D> wobblyVertices;
    if (wobblySurface) {
        const WobblyShape& shape = wobblyIt->second.shape();
        const int xTessellation = shape.xTessellation();
        const int yTessellation = shape.yTessellation();
        std::vector<QRectF> clipRects;
        if (finiteClip) {
            const QRectF surfaceBounds(0.0, 0.0, scaledBackgroundRect.width(), scaledBackgroundRect.height());
            clipRects.reserve(deviceRegion.rects().size());
            for (const Rect& clipRect : deviceRegion.rects()) {
                const QRectF localClip(
                    clipRect.x() - deviceBackgroundRect.x(),
                    clipRect.y() - deviceBackgroundRect.y(),
                    clipRect.width(),
                    clipRect.height());
                if (const QRectF intersected = localClip.intersected(surfaceBounds); !intersected.isEmpty()) {
                    clipRects.push_back(intersected);
                }
            }
            if (clipRects.empty()) {
                return;
            }
        }
        wobblyVertices.reserve(static_cast<size_t>(xTessellation) * yTessellation * 6 * std::max<size_t>(1, clipRects.size()));

        const QPointF frameOrigin(w->x(), w->y());
#if !defined(GLASS_X11)
        const QPointF deviceBackgroundOrigin(scaledBackgroundRect.x(), scaledBackgroundRect.y());
#endif
        const auto toDeviceLocal = [&](const QPointF& globalPoint) {
            const QPointF transformed(
                frameOrigin.x() + (globalPoint.x() - frameOrigin.x()) * data.xScale() + data.xTranslation(),
                frameOrigin.y() + (globalPoint.y() - frameOrigin.y()) * data.yScale() + data.yTranslation());
#if defined(GLASS_X11)
            return QVector2D(viewport.mapToRenderTarget(transformed) - QPointF(deviceBackgroundRect.topLeft()));
#else
            return QVector2D(
                static_cast<float>(transformed.x() * viewport.scale() - deviceBackgroundOrigin.x()),
                static_cast<float>(transformed.y() * viewport.scale() - deviceBackgroundOrigin.y()));
#endif
        };

        const auto makeVertex = [&](qreal u, qreal v) {
            const QPointF sourcePoint(frameRect.x() + u * frameRect.width(), frameRect.y() + v * frameRect.height());
            return GLVertex2D{
                .position = toDeviceLocal(shape.map(u, v, frameRect)),
                .texcoord = toDeviceLocal(sourcePoint),
            };
        };

        for (int row = 0; row < yTessellation; ++row) {
            const qreal v0 = static_cast<qreal>(row) / yTessellation;
            const qreal v1 = static_cast<qreal>(row + 1) / yTessellation;
            for (int column = 0; column < xTessellation; ++column) {
                const qreal u0 = static_cast<qreal>(column) / xTessellation;
                const qreal u1 = static_cast<qreal>(column + 1) / xTessellation;

                // Preserve the client's blur region while deforming it. A
                // full-frame mesh would blur deliberately transparent holes.
                const QRectF cell(frameRect.x() + u0 * frameRect.width(),
                    frameRect.y() + v0 * frameRect.height(),
                    (u1 - u0) * frameRect.width(), (v1 - v0) * frameRect.height());
                for (const Rect& regionRect : blurShape.rects()) {
                    const QRectF part = cell.intersected(QRectF(regionRect));
                    if (part.isEmpty()) {
                        continue;
                    }
                    const qreal left = (part.left() - frameRect.x()) / frameRect.width();
                    const qreal right = (part.right() - frameRect.x()) / frameRect.width();
                    const qreal top = (part.top() - frameRect.y()) / frameRect.height();
                    const qreal bottom = (part.bottom() - frameRect.y()) / frameRect.height();
                    appendClippedTriangle(wobblyVertices,
                        {makeVertex(left, top), makeVertex(right, bottom), makeVertex(left, bottom)}, clipRects);
                    appendClippedTriangle(wobblyVertices,
                        {makeVertex(left, top), makeVertex(right, top), makeVertex(right, bottom)}, clipRects);
                }
            }
        }
        if (wobblyVertices.empty()) {
            return;
        }
    }

    // 3. Framebuffer (re)allocation
    // textures[0] holds the un-blurred capture. textures[1..N] are the
    // Kawase chain. We reallocate when the iteration count, size, or
    // texture format changed — KWin gives us the render target's own
    // format so HDR / 10-bit pipelines work without quantising to RGBA8.
    GLenum textureFormat = GL_RGBA8;
    if (renderTarget.texture()) {
        textureFormat = renderTarget.texture()->internalFormat();
    }

    // Allocate framebuffers in DEVICE pixels (scaledBackgroundRect), not
    // logical pixels (backgroundRect). KWin's render target is at the
    // active output scale (viewport.scale(), e.g. 1.5× on this HiDPI
    // setup), so allocating at logical size makes blitFromRenderTarget
    // silently resample the background DOWN to logical resolution
    // before any shader touches it. At BlurStrength=0 the user can see
    // the source content rendered at ~0.667× of native (1/scale on a
    // 1.5× display) — "looks crisp but clearly at 0.5 of original res".
    //
    // The downstream pipeline (offscreen geometry, projection matrices,
    // blit destination) all switches to scaledBackgroundRect to match.
    if (renderInfo.framebuffers.size() != (iterationCount + 1) || renderInfo.textures[0]->size() != scaledBackgroundRect.size()
        || renderInfo.textures[0]->internalFormat() != textureFormat) {
        renderInfo.framebuffers.clear();
        renderInfo.textures.clear();
        renderInfo.captureTimer.invalidate();
        renderInfo.pendingBackdrop = Region();

        glClearColor(0, 0, 0, 0);
        for (size_t i = 0; i <= iterationCount; ++i) {
            // Ensure the texture is at least 1×1 — at high iteration counts (level 5 = /32)
            // a small window could produce a zero-size texture and crash the driver.
            QSize texSize = scaledBackgroundRect.size() / (1 << i);
            texSize.setWidth(qMax(texSize.width(), 1));
            texSize.setHeight(qMax(texSize.height(), 1));
            auto texture = GLTexture::allocate(textureFormat, texSize);
            if (!texture) {
                qCWarning(KWIN_BLUR) << "Failed to allocate an offscreen texture";
                return;
            }
            texture->setFilter(GL_LINEAR);
            texture->setWrapMode(GL_CLAMP_TO_EDGE);

            auto framebuffer = std::make_unique<GLFramebuffer>(texture.get());
            if (!framebuffer->valid()) {
                qCWarning(KWIN_BLUR) << "Failed to create an offscreen framebuffer";
                return;
            }
            EglContext::currentContext()->pushFramebuffer(framebuffer.get());
            glClear(GL_COLOR_BUFFER_BIT);
            EglContext::currentContext()->popFramebuffer();
            renderInfo.textures.push_back(std::move(texture));
            renderInfo.framebuffers.push_back(std::move(framebuffer));
        }
    }

    // 4. Blit the background into framebuffers[0]
    // Source is logical (blitFromRenderTarget transforms it via viewport).
    // Destination is in the framebuffer's own pixel space — now device,
    // so map dirtyRect through viewport.scale() before translating.
    // A wobbly mesh can sample any point in its full deformed bounds even
    // when KWin only asks us to repaint the newly exposed strip. Capture the
    // complete surface, then clip the generated triangles to deviceRegion.
    // Backdrop refresh limit (BackdropRefreshRate). Between refreshes the
    // glass is redrawn from the capture and blur it already holds, so a
    // backdrop that changes every frame (a video wallpaper) costs one capture
    // and one Kawase chain per interval instead of per frame. A surface that
    // moved, resized or wobbles always refreshes at once.
    const bool refreshBackdrop = m_backdropInterval <= 0 || wobblySurface || !renderInfo.captureTimer.isValid()
        || renderInfo.captureRect != scaledBackgroundRect || renderInfo.captureTimer.elapsed() >= m_backdropInterval;
#if defined(GLASS_X11)
    // X11 captures the full background regardless of damage fragmentation.
    if (refreshBackdrop && (wobblySurface || deviceRegion.intersects(deviceBackgroundRect))) {
        renderInfo.framebuffers[0]->blitFromRenderTarget(renderTarget, viewport,
            backgroundRect, QRect(QPoint(0, 0), scaledBackgroundRect.size()));
    }
    const Region skippedBackdrop = refreshBackdrop ? Region() : Region(Rect(backgroundRect));
#else
    const Region dirtyRegion = wobblySurface ? Region(Rect(backgroundRect))
                                             : viewport.mapFromDeviceCoordinatesContained(deviceRegion) & backgroundRect;
    if (refreshBackdrop) {
        for (const Rect& dirtyRect : dirtyRegion.rects()) {
            const QRect deviceDirtyRect = agSnapToPixelGrid(scaledRect(QRectF(dirtyRect), viewport.scale()));
            renderInfo.framebuffers[0]->blitFromRenderTarget(renderTarget, viewport, dirtyRect, deviceDirtyRect.translated(-scaledBackgroundRect.topLeft()));
        }
    }
    const Region skippedBackdrop = refreshBackdrop ? Region() : dirtyRegion;
#endif
    if (refreshBackdrop) {
        // Only this frame's paint region holds fresh pixels below the glass;
        // anything skipped earlier and not repainted now stays pending.
        renderInfo.pendingBackdrop = renderInfo.pendingBackdrop - skippedBackdrop
#if !defined(GLASS_X11)
            - dirtyRegion
#else
            - Region(Rect(backgroundRect))
#endif
            ;
        renderInfo.captureTimer.start();
        renderInfo.captureRect = scaledBackgroundRect;
    } else {
        renderInfo.pendingBackdrop = renderInfo.pendingBackdrop | skippedBackdrop;
    }
    if (m_backdropInterval > 0 && !renderInfo.pendingBackdrop.isEmpty() && !blurInfo.backdropScheduled) {
        // One trailing repaint reads what was skipped, so a backdrop that
        // stops changing still ends on its final picture.
        blurInfo.backdropScheduled = true;
        const qint64 wait = std::clamp<qint64>(m_backdropInterval - renderInfo.captureTimer.elapsed(), 1, m_backdropInterval);
        QTimer::singleShot(std::chrono::milliseconds(wait), Qt::PreciseTimer, this, [this, w] {
            const auto found = m_windows.find(w);
            if (found == m_windows.end()) return;
            found->second.backdropScheduled = false;
            for (const auto &[view, render] : found->second.render) {
                for (const Rect &rect : render.pendingBackdrop.rects()) effects->addRepaint(rect);
            }
        });
    }

    // 5. Upload vertex geometry
    // First 6 vertices are the offscreen quad reused by every Kawase pass.
    // The rest are the onscreen geometry (one quad per effectiveShape rect).
    GLVertexBuffer* vbo = GLVertexBuffer::streamingBuffer();
    vbo->reset();
    vbo->setAttribLayout(std::span(GLVertexBuffer::GLVertex2DLayout), sizeof(GLVertex2D));

    const int vertexCount = wobblySurface ? static_cast<int>(wobblyVertices.size()) : effectiveShape.size() * 6;
    if (auto result = vbo->map<GLVertex2D>(6 + vertexCount)) {
        auto map = *result;

        size_t vboIndex = 0;

        // The geometry that will be blurred offscreen, in DEVICE pixels —
        // the offscreen framebuffers are now allocated at scaledBackgroundRect
        // size so the projection + geometry have to match or the blur
        // chain only fills 1/scale of each target.
        {
            const QRectF localRect = QRectF(0, 0, scaledBackgroundRect.width(), scaledBackgroundRect.height());

            const float x0 = localRect.left();
            const float y0 = localRect.top();
            const float x1 = localRect.right();
            const float y1 = localRect.bottom();

            const float u0 = x0 / scaledBackgroundRect.width();
            const float v0 = 1.0f - y0 / scaledBackgroundRect.height();
            const float u1 = x1 / scaledBackgroundRect.width();
            const float v1 = 1.0f - y1 / scaledBackgroundRect.height();

            // first triangle
            map[vboIndex++] = GLVertex2D {
                .position = QVector2D(x0, y0),
                .texcoord = QVector2D(u0, v0),
            };
            map[vboIndex++] = GLVertex2D {
                .position = QVector2D(x1, y1),
                .texcoord = QVector2D(u1, v1),
            };
            map[vboIndex++] = GLVertex2D {
                .position = QVector2D(x0, y1),
                .texcoord = QVector2D(u0, v1),
            };

            // second triangle
            map[vboIndex++] = GLVertex2D {
                .position = QVector2D(x0, y0),
                .texcoord = QVector2D(u0, v0),
            };
            map[vboIndex++] = GLVertex2D {
                .position = QVector2D(x1, y0),
                .texcoord = QVector2D(u1, v0),
            };
            map[vboIndex++] = GLVertex2D {
                .position = QVector2D(x1, y1),
                .texcoord = QVector2D(u1, v1),
            };
        }

        // Onscreen geometry. position is the final screen location used
        // for background sampling; texcoord is the undeformed local
        // coordinate used by the rounded-rect SDF, lens and highlight.
        if (wobblySurface) {
            for (const GLVertex2D& vertex : wobblyVertices) {
                map[vboIndex++] = vertex;
            }
        } else {
            for (const RectF& rect : effectiveShape) {
                const float x0 = rect.left();
                const float y0 = rect.top();
                const float x1 = rect.right();
                const float y1 = rect.bottom();

                const QVector2D topLeft(x0, y0);
                const QVector2D bottomRight(x1, y1);
                const QVector2D bottomLeft(x0, y1);
                const QVector2D topRight(x1, y0);

                map[vboIndex++] = GLVertex2D{.position = topLeft, .texcoord = topLeft};
                map[vboIndex++] = GLVertex2D{.position = bottomRight, .texcoord = bottomRight};
                map[vboIndex++] = GLVertex2D{.position = bottomLeft, .texcoord = bottomLeft};

                map[vboIndex++] = GLVertex2D{.position = topLeft, .texcoord = topLeft};
                map[vboIndex++] = GLVertex2D{.position = topRight, .texcoord = topRight};
                map[vboIndex++] = GLVertex2D{.position = bottomRight, .texcoord = bottomRight};
            }
        }

        vbo->unmap();
    } else {
        qCWarning(KWIN_BLUR) << "Failed to map vertex buffer";
        return;
    }

    vbo->bindArrays();

    // 6. Dual Kawase loop
    // At zero offset the final onscreen pass reads from framebuffers[0] (the
    // unblurred original) directly, so the Kawase chain is wasted GPU work.
    // Between backdrop refreshes the previous blur result is reused as is.
    if (blurOffset > 0.0f && refreshBackdrop) {
        // Intermediate passes replace their target; inherited blending
        // would accumulate stale translucent pixels on subsequent frames.
        glDisable(GL_BLEND);
        // The downsample pass of the dual Kawase algorithm: the background will be scaled down 50% every iteration.
        {
            ShaderManager::instance()->pushShader(m_downsamplePass.shader.get());

            QMatrix4x4 projectionMatrix;
            projectionMatrix.ortho(QRectF(0.0, 0.0, scaledBackgroundRect.width(), scaledBackgroundRect.height()));

            m_downsamplePass.shader->setUniform(m_downsamplePass.mvpMatrixLocation, projectionMatrix);
            // Scale by viewport.scale() so the Kawase tap spacing stays
            // visually constant after we moved framebuffers to device px.
            // halfpixel = 0.5/device_width is now 1/scale of what it was
            // at logical size, so without this multiplier the same
            // BlurStrength produces a tighter blur on HiDPI/fractional
            // displays.
            m_downsamplePass.shader->setUniform(m_downsamplePass.offsetLocation, float(blurOffset * viewport.scale()));

            for (size_t i = 1; i < renderInfo.framebuffers.size(); ++i) {
                const auto& read = renderInfo.framebuffers[i - 1];
                const auto& draw = renderInfo.framebuffers[i];

                const QVector2D halfpixel(0.5 / read->colorAttachment()->width(), 0.5 / read->colorAttachment()->height());
                m_downsamplePass.shader->setUniform(m_downsamplePass.halfpixelLocation, halfpixel);

                read->colorAttachment()->bind();

                GLFramebuffer::pushFramebuffer(draw.get());
                vbo->draw(GL_TRIANGLES, 0, 6);
            }

            ShaderManager::instance()->popShader();
        }

        // The upsample pass of the dual Kawase algorithm: the background will be scaled up 200% every iteration.
        {
            ShaderManager::instance()->pushShader(m_upsamplePass.shader.get());

            QMatrix4x4 projectionMatrix;
            projectionMatrix.ortho(QRectF(0.0, 0.0, scaledBackgroundRect.width(), scaledBackgroundRect.height()));

            m_upsamplePass.shader->setUniform(m_upsamplePass.mvpMatrixLocation, projectionMatrix);
            // Same scale compensation as the downsample pass — keeps the
            // upsample tap spacing consistent with the new device-px
            // framebuffer dimensions.
            m_upsamplePass.shader->setUniform(m_upsamplePass.offsetLocation, float(blurOffset * viewport.scale()));

            for (size_t i = renderInfo.framebuffers.size() - 1; i > 1; --i) {
                GLFramebuffer::popFramebuffer();
                const auto& read = renderInfo.framebuffers[i];

                const QVector2D halfpixel(0.5 / read->colorAttachment()->width(), 0.5 / read->colorAttachment()->height());
                m_upsamplePass.shader->setUniform(m_upsamplePass.halfpixelLocation, halfpixel);

                read->colorAttachment()->bind();

                vbo->draw(GL_TRIANGLES, 0, 6);
            }

            ShaderManager::instance()->popShader();
        }
    }

    const QPalette windowPalette = w->window()->palette();
    int opticalModel = GlassMaterials::Acrylic;
#if defined(GLASS_WAYLAND) && defined(GLASS_KWIN_68)
    if (material.shader.model != GlassMaterials::Acrylic && m_roundedOnscreenPass.opticalModelLocation >= 0) {
        const auto &description = renderTarget.colorDescription();
        if (description != m_opticalColorDescription) {
            m_opticalColorDescription = description;
            const auto transfer = description->transferFunction();
            const double reference = description->referenceLuminance();
            m_opticalTransfer = -1;
            if (std::isfinite(reference) && reference > 0 && transfer.maxLuminance > transfer.minLuminance
                && description->yuvCoefficients() == YUVMatrixCoefficients::Identity
                && description->range() == EncodingRange::Full) {
                switch (transfer.type) {
                case TransferFunction::sRGB: m_opticalTransfer = 0; break;
                case TransferFunction::linear: m_opticalTransfer = 1; break;
                case TransferFunction::gamma22: m_opticalTransfer = 2; break;
                case TransferFunction::PerceptualQuantizer: m_opticalTransfer = 3; break;
                default: break;
                }
                const auto &container = description->containerColorimetry();
                const auto &working = ColorDescription::sRGB->containerColorimetry();
                m_opticalToWorking = container.relativeColorimetricTo(working).toGenericMatrix<3, 3>();
                m_opticalFromWorking = working.relativeColorimetricTo(container).toGenericMatrix<3, 3>();
                m_opticalRange = QVector2D(
                    (transfer.whiteEncodedToNits(1) - transfer.whiteEncodedToNits(0)) / reference,
                    transfer.whiteEncodedToNits(0) / reference);
            }
        }
        if (m_opticalTransfer >= 0) opticalModel = material.shader.model;
    }
#endif
    // Animated materials: advance the shared clock when a tick is due and
    // ask for one repaint at the next tick. Each paint schedules at most one,
    // so the loop ends by itself once the surface is no longer drawn.
    const bool animatedMaterial = GlassMaterials::isAnimated(opticalModel);
    const float animationSeed = float(qHash(w->internalId()) % 65521u);
    if (animatedMaterial && material.shader.interval > 0 && effects->animationTimeFactor() > 0) {
        const bool ticked = m_materialClock.advance(material.shader);
        if (material.shader.model == GlassMaterials::Retro && (ticked || !m_retroTexture)) {
            // The first phase is game time; simulate what has passed since
            // the last frame and upload the frame only when it changed.
            const double elapsed = std::max(0.0, m_materialClock.phase(0) - m_retroClock);
            m_retroClock = m_materialClock.phase(0);
            if (m_retroArcade.step(elapsed, material.shader.retroGenre, material.shader.retroDensity)) {
                m_retroTexture = GLTexture::upload(m_retroArcade.image());
                if (m_retroTexture) m_retroTexture->setFilter(GL_NEAREST);
            }
        }
        if (!blurInfo.animationScheduled) {
            blurInfo.animationScheduled = true;
            QTimer::singleShot(std::chrono::milliseconds(m_materialClock.remaining(material.shader)), Qt::PreciseTimer, this, [this, w] {
                const auto found = m_windows.find(w);
                if (found == m_windows.end()) return;
                found->second.animationScheduled = false;
                effects->addRepaint(w->frameGeometry().toAlignedRect());
            });
        }
    }
    if (opticalModel == GlassMaterials::Retro && !m_retroTexture
        && m_retroArcade.step(0, material.shader.retroGenre, material.shader.retroDensity)) {
        // Frozen games still need their current frame once.
        m_retroTexture = GLTexture::upload(m_retroArcade.image());
        if (m_retroTexture) m_retroTexture->setFilter(GL_NEAREST);
    }
    const bool darkAppearance = windowPalette.color(QPalette::Window).lightnessF() < .5;
    const auto &finish = darkAppearance ? material.dark : material.light;
    const QVector3D fillTint = darkAppearance ? QVector3D(0, 0, 0) : QVector3D(1, 1, 1);
    const float modulation = opacity * opacity * blurInfo.glassReveal;

    // 7. Resolve per-window corner radius
    // KDecoration provides the client-declared corner radius; we override
    // it with kcfg values keyed by window type (dock / popup / normal).
    // Maximized full-screen apps keep sharp corners unless the user
    // opts in via RoundCornersOfMaximizedWindows.
    const QMatrix4x4 colorMatrix = material.color;

    BorderRadius cornerRadius = w->window()->borderRadius();
    float topCornerRadius = 0.0;
    float bottomCornerRadius = 0.0;

    if (w->isDock()) {
        topCornerRadius = BlurConfig::dockCornerRadius();
        bottomCornerRadius = BlurConfig::dockCornerRadius();

    } else if (w->isTooltip() || w->isPopupWindow() || w->isMenu() || w->isDropdownMenu() || w->isPopupMenu() || (w->isAppletPopup() || w->isNotification() || w->isCriticalNotification())) {
        topCornerRadius = BlurConfig::popupCornerRadius();
        bottomCornerRadius = BlurConfig::popupCornerRadius();

    } else {
        // A window is "maximized" when its frame fills the maximize area of
        // its own screen / desktop — checked live each frame (no cached
        // state to lag a maximize/restore). isFullScreen() alone misses
        // this, so without it a maximized window keeps rounded corners even
        // when the user opted out via RoundCornersOfMaximizedWindows.
        // Uses the per-window clientArea overload so multi-monitor setups
        // resolve against the window's actual screen. Mirrors Better Blur.
        const bool isMaximized = effects->clientArea(MaximizeArea, w).toRect() == w->frameGeometry().toRect();
        if ((!w->isFullScreen() && !isMaximized) || BlurConfig::roundCornersOfMaximizedWindows()) {
            topCornerRadius = BlurConfig::windowCornerRadius();
            bottomCornerRadius = BlurConfig::windowCornerRadius();
        }
    }

    QRectF surfaceRect = w->frameGeometry();
    if (blurInfo.clientShapes.size() == 1) {
        const auto &shape = blurInfo.clientShapes.front();
        topCornerRadius = bottomCornerRadius = shape.cornerRadius();
        surfaceRect = shape.surfaceRect().translated(w->pos());
        cornerRadius = BorderRadius(topCornerRadius, topCornerRadius,
                                    bottomCornerRadius, bottomCornerRadius);
    }


    // ShapeCorners publishes its animated geometry during prePaintWindow.
    // Follow the actual cutout, including inactive/maximized/excluded states,
    // without changing either effect's saved preferences (#89).
    float cornerSquircle = 0.0f;
    const auto shape = w->property("_mttkde_corner_shape_v1").toList();
    if (shape.size() == 2) {
        surfaceRect = w->frameGeometry();
        topCornerRadius = bottomCornerRadius = std::max(0.0f, shape[0].toFloat());
        cornerSquircle = std::clamp(shape[1].toFloat(), 0.0f, 1.0f);
        cornerRadius = BorderRadius(topCornerRadius, topCornerRadius,
                                    bottomCornerRadius, bottomCornerRadius);
    }

    // Clamp the radius for narrow / short windows so the SDF doesn't
    // wrap around onto itself when r > half-dimension.
    if (topCornerRadius > 0 || bottomCornerRadius > 0) {
        const QRectF frame = surfaceRect;
        const float winWidth = frame.width();
        const float winHeight = frame.height();
        bool isOverRounded = (topCornerRadius + bottomCornerRadius) > winHeight || (topCornerRadius * 2) > winWidth;

        if (isOverRounded) {
            float minRadius = std::min(winWidth, winHeight) / 2.0f;
            topCornerRadius = std::min(topCornerRadius, minRadius);
            bottomCornerRadius = std::min(bottomCornerRadius, minRadius);
        }

        cornerRadius = BorderRadius(topCornerRadius, // top left
            topCornerRadius, // top right
            bottomCornerRadius, // bottom right
            bottomCornerRadius // bottom left
        );
    }

    // 8. Onscreen pass

    QMatrix4x4 projectionMatrix = viewport.projectionMatrix();
#if defined(GLASS_X11)
    projectionMatrix.translate(deviceBackgroundRect.x(), deviceBackgroundRect.y());
#else
    projectionMatrix.translate(scaledBackgroundRect.x(), scaledBackgroundRect.y());
#endif

    // Balance the final downsample push from the Kawase loop above. Skipped
    // alongside it when offset=0 so the framebuffer stack stays balanced.
    if (blurOffset > 0.0f && refreshBackdrop) {
        GLFramebuffer::popFramebuffer();
    }

    // framebuffers[0] is the original unblurred background capture (full res).
    // framebuffers[1] is the Kawase-blurred result (half res).
    // At offset 0 (no blur) read the full-res original to avoid downscaling artifacts.
    const auto& read = (blurOffset > 0.0f && renderInfo.framebuffers.size() > 1) ? renderInfo.framebuffers[1] : renderInfo.framebuffers[0];

    const QVector2D halfpixel(0.5 / read->colorAttachment()->width(), 0.5 / read->colorAttachment()->height());

    const QString resourceClass = w->window()->resourceClass();
    const bool plasma = resourceClass == QStringLiteral("plasmashell") || resourceClass == QStringLiteral("org.kde.plasmashell");
    const auto caption = w->caption();
    const bool notification = isProjectNotification(resourceClass, caption);
    const bool predictedPopup = notification || (plasma && (caption == QStringLiteral("mttkde-control-center")
        || caption == QStringLiteral("mttkde-wifi") || caption == QStringLiteral("mttkde-bluetooth")
        || caption == QStringLiteral("mttkde-battery")));
    const bool inPlace = qFuzzyIsNull(data.xTranslation()) && qFuzzyIsNull(data.yTranslation())
        && qFuzzyCompare(data.xScale(), 1.0) && qFuzzyCompare(data.yScale(), 1.0);
    const QRect sampleRect = backgroundRect.intersected(w->frameGeometry().toAlignedRect());
    constexpr int settledInterval = 500;
    const bool cardMenu = blurInfo.panelMenuCard;
    // Feed the client the untinted resting backdrop. Reading our own adjusted
    // output here would toggle the correction on and off over a white page.
    const bool cardDue = (predictedPopup || cardMenu) && BlurConfig::dynamicTinting() && inPlace && !sampleRect.isEmpty()
        && (!blurInfo.contrastTimer.isValid() || blurInfo.contrastTimer.elapsed() >= settledInterval);
    const QByteArray naturalGrid = cardDue ? readBackdropGrid(renderTarget, viewport, sampleRect, 64) : QByteArray();
    QVector4D cardContrast;
    if ((cardMenu || (predictedPopup && !blurInfo.clientShapes.isEmpty())) && BlurConfig::dynamicTinting() && !wobblySurface) {
        const bool light = w->window()->palette().color(QPalette::WindowText).lightnessF() < 0.5;
        const float transmission = 1 - finish.fill;
        // Use the darker possible fill in dark mode. The client knows its
        // exact theme and handles the remaining correction.
        const float whiteFill = light ? 1.f - transmission : 0.f;
        cardContrast = QVector4D(m_cardContrast.x(), m_cardContrast.y(), transmission, whiteFill);
    }

    // Seamless backdrop: one pass over the captured quad beneath all surfaces.
    if (!wobblySurface && seamlessBackdrop) {
        constexpr int maxShapes = 24;
        std::array<float, maxShapes * 4> boxes{};
        std::array<float, maxShapes> radii{};
        float topFade = backdropReference * .04f * viewport.scale();
        int count = 0;
        for (const auto &shape : blurInfo.clientShapes) {
            if (count >= maxShapes) break;
            const QRectF rect = shape.surfaceRect().translated(w->pos());
            const QRectF moved{w->x() + (rect.x() - w->x()) * data.xScale() + data.xTranslation(),
                               w->y() + (rect.y() - w->y()) * data.yScale() + data.yTranslation(),
                               rect.width() * data.xScale(), rect.height() * data.yScale()};
            const QRectF box = scaledRect(moved, viewport.scale())
    #if defined(GLASS_X11)
                .translated(-deviceBackgroundRect.topLeft());
    #else
                .translated(-scaledBackgroundRect.topLeft());
    #endif
            // Feather through the floating history header. Its flat sample region
            // ends above the first card, or below the empty-state label.
            if (&shape == header && topFade > 0.0f)
                topFade = std::max(topFade, float(box.bottom()));
            boxes[count * 4 + 0] = box.center().x();
            boxes[count * 4 + 1] = box.center().y();
            boxes[count * 4 + 2] = box.width() * 0.5;
            boxes[count * 4 + 3] = box.height() * 0.5;
            radii[count] = shape.cornerRadius() * viewport.scale();
            ++count;
        }
        GLShader *shader = m_roundedOnscreenPass.shader.get();
        ShaderManager::instance()->pushShader(shader);
        shader->setUniform(m_roundedOnscreenPass.mvpMatrixLocation, projectionMatrix);
        shader->setUniform(m_roundedOnscreenPass.opacityLocation, modulation);
        shader->setUniform(m_roundedOnscreenPass.backgroundSizeLocation, QVector2D(scaledBackgroundRect.width(), scaledBackgroundRect.height()));
        const bool blurBackdrop = BlurConfig::backdropBlurMix();
        glUniform1i(shader->uniformLocation("backdropBlurMix"), blurBackdrop);
        if (blurBackdrop) {
            shader->setUniform(m_roundedOnscreenPass.colorMatrixLocation, colorMatrix);
            shader->setUniform(m_roundedOnscreenPass.halfpixelLocation, halfpixel);
            shader->setUniform(m_roundedOnscreenPass.offsetLocation, float(blurOffset * viewport.scale()));
            read->colorAttachment()->bind();
        }
        glUniform1i(shader->uniformLocation("backdropMode"), 1);
        glUniform1i(shader->uniformLocation("backdropCount"), count);
        glUniform4fv(shader->uniformLocation("backdropShapes"), count, boxes.data());
        glUniform1fv(shader->uniformLocation("backdropRadii"), count, radii.data());
        glUniform1f(shader->uniformLocation("backdropGap"), 0);
        glUniform1f(shader->uniformLocation("backdropFeather"), backdropFeather * viewport.scale());
        glUniform1f(shader->uniformLocation("backdropShadow"), .07f);
        glUniform1f(shader->uniformLocation("backdropCurve"), 1.1f);
        glUniform1f(shader->uniformLocation("backdropTopFade"), topFade);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        vbo->draw(GL_TRIANGLES, 0, 6);
        glDisable(GL_BLEND);
        glUniform1i(shader->uniformLocation("backdropMode"), 0);
        ShaderManager::instance()->popShader();
    }

    // Level zero retains the sharp capture throughout the Kawase passes.
    if (blurInfo.glassReveal < 1.0f) {
        glActiveTexture(GL_TEXTURE1);
        renderInfo.textures.front()->bind();
        glActiveTexture(GL_TEXTURE0);
    }
    const qsizetype surfaceCount = wobblySurface ? 1 : std::max(qsizetype(1), blurInfo.clientShapes.size());
    for (qsizetype surfaceIndex = 0; surfaceIndex < surfaceCount; ++surfaceIndex) {
        if (!wobblySurface && !blurInfo.clientShapes.isEmpty()) {
            const auto &shape = blurInfo.clientShapes[surfaceIndex];
            // The flat header defines background coverage only. Its text floats
            // directly over the feathered backdrop, without a lens or rim.
            if (&shape == header) continue;
            surfaceRect = shape.surfaceRect().translated(w->pos());
            const float radius = shape.cornerRadius();
            cornerRadius = BorderRadius(radius, radius, radius, radius);
        }
        const QRectF transformedRect = QRectF {
            w->x() + (surfaceRect.x() - w->x()) * data.xScale() + data.xTranslation(),
            w->y() + (surfaceRect.y() - w->y()) * data.yScale() + data.yTranslation(),
            surfaceRect.width() * data.xScale(),
            surfaceRect.height() * data.yScale(),
        };
        // Floor to integer device pixels so the SDF rounded corners are always
        // pixel-aligned — prevents subpixel border artifacts that shift with
        // window position.
        const QRectF nativeBoxF = agSnapToPixelGridF(scaledRect(transformedRect, viewport.scale()))
    #if defined(GLASS_X11)
            .translated(-deviceBackgroundRect.topLeft());
    #else
            .translated(-scaledBackgroundRect.topLeft());
    #endif
        const QRectF nativeBox(std::floor(nativeBoxF.x()), std::floor(nativeBoxF.y()), std::floor(nativeBoxF.width()), std::floor(nativeBoxF.height()));
        const BorderRadius nativeCornerRadius = cornerRadius.scaled(viewport.scale()).rounded();
        // Use the full visual shape before raster snapping or dirty-region
        // clipping. A multi-island window gets a band for each island.
        const float reference = GlassMaterials::referenceSize(transformedRect.width(), transformedRect.height()) * viewport.scale();
        const auto width = [reference, calibration](float ratio) { return GlassMaterials::bandWidth(reference, ratio, calibration); };
        const float bevelWidth = width(optics.bevelRatio);
        const float refractionWidth = width(optics.refractionRatio);
        const float bezelWidth = width(optics.bezelRatio);
        const float highlightWidth = width(optics.highlightRatio);
        const bool opticsEnabled = refractionWidth > 0.0f;

        ShaderManager::instance()->pushShader(m_roundedOnscreenPass.shader.get());
        glUniform1i(m_roundedOnscreenPass.opticalModelLocation, opticalModel);
#if defined(GLASS_WAYLAND) && defined(GLASS_KWIN_68)
        if (opticalModel != GlassMaterials::Acrylic) {
            auto *shader = m_roundedOnscreenPass.shader.get();
            glUniform1i(m_roundedOnscreenPass.opticalTransferLocation, m_opticalTransfer);
            shader->setUniform(m_roundedOnscreenPass.opticalRangeLocation, m_opticalRange);
            shader->setUniform(m_roundedOnscreenPass.opticalToWorkingLocation, m_opticalToWorking);
            shader->setUniform(m_roundedOnscreenPass.opticalFromWorkingLocation, m_opticalFromWorking);
            glUniform1i(m_roundedOnscreenPass.opticalLightInkLocation,
                        windowPalette.color(QPalette::WindowText).lightnessF() >= 0.5);
            shader->setUniform(m_roundedOnscreenPass.opticalScaleLocation, float(viewport.scale()));
            shader->setUniform(m_roundedOnscreenPass.opticalParametersLocation, material.shader.optics);
            shader->setUniform(m_roundedOnscreenPass.opticalDetailLocation, material.shader.detail);
            shader->setUniform(m_roundedOnscreenPass.opticalSurfaceLocation, material.shader.surface);
            shader->setUniform(m_roundedOnscreenPass.opticalFlecksLocation, material.shader.flecks);
            shader->setUniform(m_roundedOnscreenPass.opticalGemstoneLocation, material.shader.gemstone);
            if (animatedMaterial || GlassMaterials::hasDetail(opticalModel)) {
                // Eyes and wildlife live on one surface, the dock or panel,
                // so the desktop has a single pair of eyes and one shoal.
                const bool host = w->isDock();
                const QVector2D surface(nativeBox.width() / viewport.scale(), nativeBox.height() / viewport.scale());
                QMatrix4x4 hostUniform = GlassMaterials::hostUniform(animationSeed, host && material.shader.wildlife);
                if (host && material.shader.model == GlassMaterials::Slime && material.shader.eyeActivity > 0) {
                    const auto spot = m_eyeRoaming.spot();
                    const QVector2D centre(surface.x() * spot.position, surface.y() * .5f);
                    // The second surface value fades the eyes while they move.
                    QVector4D slimeSurface = material.shader.surface;
                    slimeSurface.setY(spot.fade);
                    shader->setUniform(m_roundedOnscreenPass.opticalSurfaceLocation, slimeSurface);
                    const float radius = std::min({24.f, surface.y() * .32f, surface.x() / 11});
                    QVector2D look;
                    if (material.shader.cursorAware) {
                        const QPointF cursor = Effect::cursorPos();
                        const QVector2D delta(float(cursor.x() - transformedRect.x()) - centre.x(),
                                              float(cursor.y() - transformedRect.y()) - centre.y());
                        look = delta / std::max(48.f, delta.length());
                    }
                    hostUniform = GlassMaterials::hostUniform(animationSeed, false, centre, radius,
                        GlassMaterials::slimeEyePose(m_materialClock.phase(2), material.shader.eyeActivity,
                                                     material.shader.cursorAware ? &look : nullptr));
                }
                shader->setUniform(m_roundedOnscreenPass.opticalExtraLocation, material.shader.extra);
                shader->setUniform(m_roundedOnscreenPass.opticalTimeLocation, m_materialClock.time(material.shader));
                shader->setUniform(m_roundedOnscreenPass.opticalHostLocation, hostUniform);
                if (material.shader.model == GlassMaterials::Retro && m_retroTexture) {
                    glActiveTexture(GL_TEXTURE2);
                    m_retroTexture->bind();
                    glActiveTexture(GL_TEXTURE0);
                    glUniform1i(shader->uniformLocation("retroFrame"), 2);
                }
            }
        }
#endif
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.mvpMatrixLocation, projectionMatrix);
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.colorMatrixLocation, colorMatrix);
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.halfpixelLocation, halfpixel);

        // The Gaussian finish is a fixed reconstruction filter in source texels.
        // Scale compensation belongs to the Kawase passes; offset gates bypass.
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.offsetLocation, float(blurOffset * viewport.scale()));
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.boxLocation,
            QVector4D(nativeBox.x() + nativeBox.width() * 0.5, nativeBox.y() + nativeBox.height() * 0.5, nativeBox.width() * 0.5, nativeBox.height() * 0.5));

        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.cornerSquircleLocation, cornerSquircle);
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.cornerRadiusLocation, nativeCornerRadius.toVector());
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.opacityLocation, float(opacity * opacity));
        glUniform1f(m_roundedOnscreenPass.shader->uniformLocation("glassReveal"), blurInfo.glassReveal);
        glUniform1i(m_roundedOnscreenPass.shader->uniformLocation("sharpBackdrop"), 1);
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.blurSizeLocation, QVector2D(nativeBox.width(), nativeBox.height()));
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.rgbDriftStrengthLocation,
            opticsEnabled ? width(optics.chromaticShiftRatio) : 0.0f);
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.magnifyGlassStrengthLocation, opticsEnabled ? optics.refraction : 0.0f);
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.refractionWidthLocation, refractionWidth);
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.bevelWidthLocation, bevelWidth);
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.edgeLensDepthLocation, bezelWidth);
        glUniform1i(m_roundedOnscreenPass.dockSurfaceLocation, component == QStringLiteral("dock"));
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.highlightWidthLocation, highlightWidth);
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.highlightStrengthLocation, highlightWidth > 0 ? optics.highlightStrength : 0.0f);
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.finishFillLocation, finish.fill);
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.finishTintLocation, fillTint);
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.grainStrengthLocation, material.grain);
        glUniform1i(m_roundedOnscreenPass.adaptiveContrastLocation, BlurConfig::dynamicTinting());
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.centerOpacityLocation, centerOpacity);
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.cardContrastLocation,
            cardContrast.y() > 0 && (cardMenu || blurInfo.clientShapes[surfaceIndex].cornerRadius() > 0) ? cardContrast : QVector4D());
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.backgroundSizeLocation,
            QVector2D(scaledBackgroundRect.width(), scaledBackgroundRect.height()));
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.gradientTopLocation,
            finish.top);
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.gradientCenterLocation,
            finish.center);
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.gradientCenterPositionLocation, finish.midpoint);
        m_roundedOnscreenPass.shader->setUniform(m_roundedOnscreenPass.gradientBottomLocation,
            finish.bottom);

        read->colorAttachment()->bind();

        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

        vbo->draw(GL_TRIANGLES, 6, vertexCount);

        glDisable(GL_BLEND);

        ShaderManager::instance()->popShader();

    }

    vbo->unbindArrays();

    // Foreground contrast uses the captured backdrop, never the notification's
    // own pixels. The existing blur/material passes and saved optics are unchanged.
    // Native QMenus are xdg_popups on Wayland and have no client title.
    const bool namedPopup = GlassMaterials::isControlPanel(w->caption()) || w->caption() == QStringLiteral("mttkde-apps")
        || w->caption() == QStringLiteral("mttkde-search") || w->caption() == QStringLiteral("mttkde-options");
    const bool shellMenu = plasma && !namedPopup && !notification && (w->isPopupMenu() || w->isDropdownMenu() || w->isMenu()
        || (w->isPopupWindow() && !w->isAppletPopup() && !w->isTooltip()));
    const bool aboutApp = (!m_aboutAppPrefix.isEmpty() || !m_aboutAppSuffix.isEmpty())
        && caption.startsWith(m_aboutAppPrefix) && caption.endsWith(m_aboutAppSuffix)
        && caption.size() > m_aboutAppPrefix.size() + m_aboutAppSuffix.size();
    const bool about = plasma && (aboutApp || caption == m_aboutTitle || caption == QStringLiteral("About This Computer"));
    const bool panel = plasma && w->isDock() && component == QStringLiteral("panel");
    const bool spatialBackdrop = (plasma && namedPopup) || shellMenu || about || notification || panel;
    if (BlurConfig::dynamicTinting() && spatialBackdrop && !sampleRect.isEmpty() && (!predictedPopup || inPlace)) {
        constexpr int movingAboutInterval = 250;
        const int sampleInterval = about && w->isUserMove() ? movingAboutInterval : settledInterval;
        if ((predictedPopup || cardMenu) ? cardDue : (!blurInfo.contrastTimer.isValid() || blurInfo.contrastTimer.elapsed() >= sampleInterval)) {
            blurInfo.contrastTimer.start();
            // Keep the spatial resolution independent of the sampling interval.
            constexpr int side = 64;
            const auto pixels = (predictedPopup || cardMenu) ? naturalGrid : readBackdropGrid(renderTarget, viewport, sampleRect, side);
            if (!pixels.isEmpty()) {
                const bool sameGrid = blurInfo.contrastGrid.size() == side * side * 3
                    && blurInfo.sampleBounds == sampleRect
                    && blurInfo.contrastBounds == w->frameGeometry().toAlignedRect();
                QByteArray colors = sameGrid ? blurInfo.contrastGrid : QByteArray(side * side * 3, 0);
                QVector3D total;
                bool complete = true;
                for (int row = 0; row < side; ++row) {
                    for (int col = 0; col < side; ++col) {
                        const QPoint point(sampleRect.x() + (col + .5) * sampleRect.width() / side,
                                           sampleRect.y() + (row + .5) * sampleRect.height() / side);
#if defined(GLASS_X11)
                        const bool painted = deviceRegion.contains((point * viewport.scale()));
#else
                        const bool painted = dirtyRegion.contains(point);
#endif
                        const int index = (row * side + col) * 3;
                        if (painted) {
                            const auto *rgb = reinterpret_cast<const uchar *>(pixels.constData()) + ((side - 1 - row) * side + col) * 4;
                            for (int c = 0; c < 3; ++c) colors[index + c] = char(rgb[c]);
                        } else if (!sameGrid) {
                            complete = false;
                        }
                        if (notification) {
                            for (int c = 0; c < 3; ++c) total[c] += uchar(colors[index + c]) / 255.f;
                        }
                    }
                }
                if (complete) {
                    const QRect frame = w->frameGeometry().toAlignedRect();
                    if (colors != blurInfo.contrastGrid || sampleRect != blurInfo.sampleBounds || frame != blurInfo.contrastBounds) {
                        blurInfo.contrastGrid = colors;
                        blurInfo.sampleBounds = sampleRect;
                        blurInfo.contrastBounds = frame;
                        const auto path = QStringLiteral("/org/kde/MacTahoe/Glass");
                        const auto interface = QStringLiteral("org.kde.MacTahoe.Glass");
                        // Mark only this sample. The Wayland compositor owns the pointer
                        // during a system move, so clients cannot infer its end from a release.
                        if (about && w->isUserMove()) {
                            auto moving = QDBusMessage::createTargetedSignal(QStringLiteral("org.kde.plasmashell"),
                                path, interface, QStringLiteral("movingControlSample"));
                            moving << int(w->window()->pid()) << frame << caption;
                            QDBusConnection::sessionBus().send(moving);
                        }
                        const auto signal = QStringLiteral("controlBackdrop");
                        auto message = (shellMenu || about || panel)
                            ? QDBusMessage::createTargetedSignal(QStringLiteral("org.kde.plasmashell"), path, interface, signal)
                            : QDBusMessage::createSignal(path, interface, signal);
                        message << int(w->window()->pid()) << frame << sampleRect << colors
                                << (panel ? QStringLiteral("mttkde-panel-ink")
                                    : shellMenu ? QStringLiteral("mttkde-shell-menu") : w->caption());
                        QDBusConnection::sessionBus().send(message);
                    }
                }
                if (complete && notification) {
                    const auto average = total / (side * side);
                    const QColor color = QColor::fromRgbF(average.x(), average.y(), average.z());
                    const QRect bounds = w->frameGeometry().toAlignedRect();
                    if (color != blurInfo.contrastColor || bounds != blurInfo.contrastBounds) {
                        blurInfo.contrastColor = color;
                        blurInfo.contrastBounds = bounds;
                        auto message = QDBusMessage::createSignal(QStringLiteral("/org/kde/MacTahoe/Glass"),
                            QStringLiteral("org.kde.MacTahoe.Glass"), QStringLiteral("backdropSample"));
                        const QJsonObject sample{{QStringLiteral("pid"), w->window()->pid()},
                            {QStringLiteral("x"), bounds.x()}, {QStringLiteral("y"), bounds.y()},
                            {QStringLiteral("width"), bounds.width()}, {QStringLiteral("height"), bounds.height()},
                            {QStringLiteral("rgb"), QJsonArray{color.redF(), color.greenF(), color.blueF()}}};
                        message << QString::fromUtf8(QJsonDocument(sample).toJson(QJsonDocument::Compact));
                        QDBusConnection::sessionBus().send(message);
                    }
                }
            }
        } else if (!blurInfo.contrastScheduled) {
            // One trailing repaint catches the settled frame of a transition;
            // unchanged notifications do not keep a polling repaint loop alive.
            blurInfo.contrastScheduled = true;
            QTimer::singleShot(sampleInterval - blurInfo.contrastTimer.elapsed(), this, [this, w] {
                const auto found = m_windows.find(w);
                if (found == m_windows.end()) return;
                found->second.contrastScheduled = false;
                effects->addRepaint(w->frameGeometry().toAlignedRect());
            });
        }
    }
}

// Status queries

/// Only "active" once every shader compiled + the screen is unlocked.
/// Screen-lock blocks all blur for both perf and visual reasons (the
/// lock screen has its own opaque background).
bool BlurEffect::isActive() const
{
    return m_valid && !effects->isScreenLocked();
}

/// We always need GL compositing, never direct scanout.
bool BlurEffect::blocksDirectScanout() const
{
    return false;
}

} // namespace KWin

#include "moc_effect.cpp"
