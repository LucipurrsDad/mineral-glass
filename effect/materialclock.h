// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "materialmodels.h"
#include <QElapsedTimer>
#include <QMatrix4x4>
#include <QRandomGenerator>
#include <QVector2D>
#include <algorithm>
#include <array>
#include <cmath>

// Time source for the animated materials, shared by the KWin effect and the
// widget module. It follows FabGUI's scheduler: phases advance in whole ticks
// at the material's update rate, a long gap is clamped instead of replayed,
// and a frozen material keeps the phases it had.
namespace GlassMaterials {

class MaterialClock
{
public:
    // Advances the phases if a tick is due. Returns true when they changed.
    bool advance(const ShaderSettings &shader)
    {
        if (shader.interval <= 0) {
            m_last = -1;
            return false;
        }
        if (!m_timer.isValid()) m_timer.start();
        const qint64 now = m_timer.elapsed();
        if (m_last < 0) {
            m_last = now;
            return false;
        }
        if (now - m_last < shader.interval) return false;
        const double elapsed = std::min<qint64>(now - m_last, std::max(50, shader.interval * 2)) / 1000.0;
        m_last = now;
        m_phases[0] += elapsed * shader.speeds.x();
        m_phases[1] += elapsed * shader.speeds.y();
        m_phases[2] += elapsed * shader.speeds.z();
        return true;
    }

    // Milliseconds until the next tick, for scheduling one repaint.
    int remaining(const ShaderSettings &shader) const
    {
        if (shader.interval <= 0 || m_last < 0 || !m_timer.isValid()) return shader.interval;
        return int(std::clamp<qint64>(shader.interval - (m_timer.elapsed() - m_last), 1, shader.interval));
    }

    double phase(int index) const { return m_phases[index]; }

    // The opticalTime uniform.
    QVector4D time(const ShaderSettings &shader) const
    {
        // Phases enter trigonometric terms; wrap them where single precision
        // still resolves a frame. 4096 s is a multiple of no visible period,
        // so one small discontinuity happens about once an hour.
        const auto wrapped = [this](int i) { return float(std::fmod(m_phases[i], 4096.0)); };
        if (shader.model == Riptide) {
            return {wrapped(0), wrapped(1), wrapped(2),
                    shader.interval > 0 ? shader.lightningIntensity * lightning(m_phases[0], shader.lightningFrequency) : 0};
        }
        return {wrapped(0), wrapped(1), 0, 0};
    }

    // One pulse in each long slot, with margins that keep pulses apart.
    static float lightning(double time, double frequency)
    {
        if (frequency <= 0) return 0;
        const double period = 54 - 36 * frequency;
        const double slot = std::floor(time / period);
        const double hash = std::sin(slot * 125.53 + 16.31) * 43758.5453;
        const double delay = period * (.22 + .54 * (hash - std::floor(hash)));
        const double age = time - slot * period - delay;
        if (age < 0 || age > 1.8) return 0;
        const double fade = std::min({1.0, age / .24, (1.8 - age) / .6});
        return float(fade * fade * (3 - 2 * fade) * std::exp(-std::max(0.0, age - .24) * 2.8));
    }

private:
    QElapsedTimer m_timer;
    qint64 m_last = -1;
    std::array<double, 3> m_phases{};
};

// Where the SlimeGL eyes sit on their host surface. They stay at a random
// spot for 20 to 60 seconds, fade out, and fade back in somewhere else.
class EyeRoaming
{
public:
    struct Spot {
        float position; // along the surface, 0 = left end, 1 = right end
        float fade;     // 0 hidden, 1 fully visible
    };

    Spot spot()
    {
        constexpr double fadeSeconds = 1.4;
        if (!m_timer.isValid()) {
            m_timer.start();
            move(0);
        }
        const double now = m_timer.elapsed() / 1000.0;
        if (now >= m_leave + fadeSeconds) move(now);
        const double in = (now - m_arrive) / fadeSeconds, out = (m_leave + fadeSeconds - now) / fadeSeconds;
        const double t = std::clamp(std::min(in, out), 0.0, 1.0);
        return {m_position, float(t * t * (3 - 2 * t))};
    }

private:
    void move(double now)
    {
        auto *random = QRandomGenerator::global();
        // Keep clear of the rounded ends, and move far enough to be noticed.
        float next = m_position;
        for (int tries = 0; tries < 8 && std::abs(next - m_position) < .15f; ++tries)
            next = .08f + .84f * float(random->generateDouble());
        m_position = next;
        m_arrive = now;
        m_leave = now + 20 + 40 * random->generateDouble();
    }

    QElapsedTimer m_timer;
    float m_position = -1;
    double m_arrive = 0, m_leave = 0;
};

// SlimeGL eye poses: deterministic glances at irregular intervals, the same
// sequence FabGUI produces for a given eye clock.
struct SlimeEyes {
    QVector4D left, right;  // position xy in eye radii from the host centre, gaze xy
    QVector4D shape;        // left open, left stretch, right open, right stretch
};

namespace detail {
inline double eyeSeed(qint32 index, qint32 salt)
{
    quint32 value = quint32(index ^ salt) * 0x9e3779b1u;
    value ^= value >> 16;
    return value / 4294967296.0;
}
inline double ease(double x)
{
    x = std::clamp(x, 0.0, 1.0);
    return x * x * (3 - 2 * x);
}
inline double mix(double from, double to, double t) { return from + (to - from) * t; }
}

inline SlimeEyes slimeEyePose(double time, double activity, const QVector2D *cursor)
{
    using namespace detail;
    const double t = time * 1.17 + 1.6;
    const auto beat = qint32(std::floor(t / 4.6));
    const double phase = t - beat * 4.6;
    const double travel = ease((phase - .2 - .54 * eyeSeed(beat, 39)) / (1.2 + .9 * eyeSeed(beat, 63)));
    const double glance = ease((phase - .28 - .75 * eyeSeed(beat, 82)) / .43);
    const auto position = [&](qint32 salt) { return mix(eyeSeed(beat - 1, salt), eyeSeed(beat, salt), travel) - .5; };
    const auto gaze = [&](qint32 salt) { return mix(eyeSeed(beat - 1, salt), eyeSeed(beat, salt), glance) * 2 - 1; };
    const double cross = eyeSeed(beat, 817) > .72 ? ease((phase - 2.3) * 4) * ease((3.8 - phase) * 3) : 0;
    const double notice = cursor && eyeSeed(beat, 331) < .49 ? ease((phase - 1.6) * 2) * ease((4.15 - phase) * 2.5) : 0;
    const double blinkStart = .55 + eyeSeed(beat, 421) * 3.35;
    const double amplitude = .35 + .65 * activity;
    const double lookX = cursor ? cursor->x() : 0, lookY = cursor ? cursor->y() : 0;

    SlimeEyes eyes;
    for (int index = 0; index < 2; ++index) {
        const double side = index == 0 ? -1 : 1;
        const double blink = phase - blinkStart - .068 * index;
        const double lid = ease(blink / .09) * ease((.29 - blink) / .19);
        const double wobble = std::sin(t * 2.1 + index * 3.3) * (.023 + .031 * travel * (1 - travel));
        const QVector4D pose(
            float(position(127) * amplitude * 1.85 + side * (1.12 + position(6) * .20) + wobble),
            float(position(781) * amplitude * .57 + side * .09 + position(51 + index * 11) * .28 + wobble),
            float(mix(gaze(521) * .68 + gaze(741 + index * 23) * .25, lookX, notice) * (1 - cross) - side * cross * .98),
            float(mix(gaze(621) * .63 + gaze(847 + index * 15) * .21, lookY, notice) * (1 - cross) + cross * .18));
        const float open = float(1 - lid * .97);
        const float stretch = float(1 + position(405 + index * 11) * .14 + wobble);
        if (index == 0) {
            eyes.left = pose;
            eyes.shape.setX(open);
            eyes.shape.setY(stretch);
        } else {
            eyes.right = pose;
            eyes.shape.setZ(open);
            eyes.shape.setW(stretch);
        }
    }
    return eyes;
}

// The opticalHost uniform. `seed` keeps each surface's pattern stable.
// `eyeCentre` and `eyeRadius` are logical pixels in the surface; a radius of
// zero means the surface hosts no eyes.
inline QMatrix4x4 hostUniform(float seed, bool wildlifeHost, const QVector2D &eyeCentre = {},
                              float eyeRadius = 0, const SlimeEyes &eyes = {})
{
    QMatrix4x4 host; // column-major: column(n) is opticalHost[n] in GLSL
    host.setColumn(0, eyeRadius > 0 ? QVector4D(eyeCentre.x(), eyeCentre.y(), eyeRadius, seed)
                                     : QVector4D(wildlifeHost ? 1 : 0, 0, 0, seed));
    host.setColumn(1, eyes.left);
    host.setColumn(2, eyes.right);
    host.setColumn(3, eyes.shape);
    return host;
}

}
