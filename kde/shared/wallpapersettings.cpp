// SPDX-License-Identifier: GPL-3.0-or-later
#include "wallpapersettings.h"
#include "wallpaperoptics.h"
#include "presets.h"
#include <KSharedConfig>
#include <QDBusConnection>
#include <QFileInfo>
#include <QStandardPaths>

WallpaperSettings::WallpaperSettings(QObject *parent)
    : QObject(parent)
    , m_configPath(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/kwinrc"))
{
    m_watcher.addPath(QFileInfo(m_configPath).absolutePath());
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(40);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_debounce, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_debounce, qOverload<>(&QTimer::start));
    connect(&m_debounce, &QTimer::timeout, this, &WallpaperSettings::reload);
    QDBusConnection::sessionBus().connect(QString(), QStringLiteral("/org/mineralgl/Settings"),
        QStringLiteral("org.mineralgl.Settings"), QStringLiteral("changed"), this, SLOT(reload()));
    m_animation.setTimerType(Qt::PreciseTimer);
    connect(&m_animation, &QTimer::timeout, this, [this] {
        if (m_clock.advance(m_shader)) Q_EMIT tick();
    });
    reload();
}

void WallpaperSettings::reload()
{
    if (QFileInfo::exists(m_configPath) && !m_watcher.files().contains(m_configPath)) {
        m_watcher.addPath(m_configPath);
    }
    const auto config = KSharedConfig::openConfig(QStringLiteral("kwinrc"));
    config->reparseConfiguration();
    const KConfigGroup group(config, QStringLiteral("Effect-liquidglass"));
    const auto presets = QJsonDocument::fromJson(materialPresetsJson).array();
    const auto profile = GlassMaterials::readUnified(group, GlassMaterials::activePreset(group, presets));
    const auto optics = GlassMaterials::wallpaperOptics(profile, group.readEntry("DynamicTinting", true));
    m_shader = GlassMaterials::shaderSettings(profile);
    if (m_shader.interval > 0) {
        m_animation.start(m_shader.interval);
    } else {
        m_animation.stop();
        m_clock.advance(m_shader); // forget the last tick so a resume does not jump
    }
    if (optics == m_optics) return;
    m_optics = optics;
    Q_EMIT changed();
}
