// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QFileSystemWatcher>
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

public:
    explicit WallpaperSettings(QObject *parent = nullptr);
    QVariantMap wallpaperOptics() const { return m_optics; }

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void reload();

private:
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_configPath;
    QVariantMap m_optics;
};
