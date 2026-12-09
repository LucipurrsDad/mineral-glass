// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "retrogames.h"
#include <QDateTime>
#include <QImage>
#include <QJSEngine>
#include <QJSValue>
#include <QString>
#include <QVariant>
#include <cstring>
#include <memory>

// Runs the RetroGL games. The simulations are the JavaScript shared with
// FabGUI, executed by Qt's engine; only the finished 160x90 frame crosses
// into C++. One instance serves every surface of a process.
class RetroArcade
{
public:
    static constexpr int Width = 160, Height = 90;

    // Advances the games by `seconds` of game time. Returns true when the
    // frame changed. `genre` is 0..7, or 8 to rotate through all of them.
    bool step(double seconds, int genre, double density)
    {
        if (!ready()) return false;
        QJSValue settings = m_engine->newObject();
        settings.setProperty(QStringLiteral("genre"), genre);
        settings.setProperty(QStringLiteral("speed"), 1);
        settings.setProperty(QStringLiteral("density"), density);
        const QJSValue changed = m_step.callWithInstance(m_arcade, {seconds, settings});
        if (changed.isError()) {
            fail(changed);
            return false;
        }
        if (!changed.toBool() && !m_image.isNull()) return false;
        const QByteArray pixels = m_arcade.property(QStringLiteral("frame")).property(QStringLiteral("buffer"))
            .toVariant().toByteArray();
        if (pixels.size() != Width * Height * 4) {
            m_error = QStringLiteral("unexpected frame size %1").arg(pixels.size());
            m_failed = true;
            return false;
        }
        QImage image(Width, Height, QImage::Format_RGBA8888);
        for (int y = 0; y < Height; ++y)
            std::memcpy(image.scanLine(y), pixels.constData() + y * Width * 4, Width * 4);
        m_image = image;
        return true;
    }

    // RGBA: red is the palette index (0, 85, 170, 255), green the phosphor trail.
    const QImage &image() const { return m_image; }
    QString error() const { return m_error; }

private:
    bool ready()
    {
        if (m_failed) return false;
        if (m_engine) return true;
        m_engine = std::make_unique<QJSEngine>();
        // The file is an ECMAScript module for the browser. Its exports are
        // plain declarations, so it also runs as a script without them.
        QString source = QString::fromUtf8(retroGamesSource);
        source.replace(QStringLiteral("\nexport "), QStringLiteral("\n"));
        const QJSValue loaded = m_engine->evaluate(source + QStringLiteral("\ncreateArcade;"), QStringLiteral("retro-games.js"));
        if (loaded.isError() || !loaded.isCallable()) {
            fail(loaded);
            return false;
        }
        m_arcade = loaded.call({double(QDateTime::currentMSecsSinceEpoch() % 65521 + 1)});
        m_step = m_arcade.property(QStringLiteral("step"));
        if (m_arcade.isError() || !m_step.isCallable()) {
            fail(m_arcade);
            return false;
        }
        return true;
    }

    void fail(const QJSValue &value)
    {
        m_failed = true;
        m_error = QStringLiteral("%1 (line %2)").arg(value.toString()).arg(value.property(QStringLiteral("lineNumber")).toInt());
        qWarning("Mineral Glass RetroGL: %s", qPrintable(m_error));
    }

    std::unique_ptr<QJSEngine> m_engine;
    QJSValue m_arcade, m_step;
    QImage m_image;
    QString m_error;
    bool m_failed = false;
};
