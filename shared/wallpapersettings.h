// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "materialclock.h"
#include "retroarcade.h"
#include <QQuickPaintedItem>
#include <QFileSystemWatcher>
#include <QMatrix4x4>
#include <QVector4D>
#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <qqmlregistration.h>

class WallpaperSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantMap wallpaperOptics READ wallpaperOptics NOTIFY changed)
    // Animated materials: one clock for every widget, ticking at the
    // material's update rate and stopped for static materials.
    Q_PROPERTY(QVector4D opticalTime READ opticalTime NOTIFY tick)
    // RetroGL: counts arcade frames, so items showing the frame know when to repaint.
    Q_PROPERTY(int retroRevision READ retroRevision NOTIFY retroFrameChanged)

public:
    explicit WallpaperSettings(QObject *parent = nullptr);
    QVariantMap wallpaperOptics() const { return m_optics; }
    QVector4D opticalTime() const { return m_clock.time(m_shader); }
    int retroRevision() const { return m_retroRevision; }
    const QImage &retroImage() const { return m_arcade.image(); }
    static WallpaperSettings *instance() { return s_instance; }
    // Per-surface uniform: a stable seed from the widget's position. Widgets
    // host neither the eyes nor the wildlife; those belong to the dock.
    Q_INVOKABLE QMatrix4x4 opticalHost(qreal x, qreal y) const
    {
        return GlassMaterials::hostUniform(float(qHash(qRound(x)) ^ (qHash(qRound(y)) * 31u)) / 65536.f, false);
    }

Q_SIGNALS:
    void changed();
    void tick();
    void retroFrameChanged();

private Q_SLOTS:
    void reload();

private:
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_configPath;
    QVariantMap m_optics;
    GlassMaterials::ShaderSettings m_shader;
    GlassMaterials::MaterialClock m_clock;
    QTimer m_animation;
    RetroArcade m_arcade;
    double m_retroClock = 0;
    int m_retroRevision = 0;
    void stepArcade();
    static inline WallpaperSettings *s_instance = nullptr;
};

// The RetroGL arcade frame as a Qt Quick texture source. Keep it 160x90 and
// unsmoothed; the material shader reads one texel per virtual pixel.
class RetroFrame : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit RetroFrame(QQuickItem *parent = nullptr);
    void paint(QPainter *painter) override;
};
