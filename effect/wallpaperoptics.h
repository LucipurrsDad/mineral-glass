// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "materialmodels.h"
#include "materialfinish.h"
#include "blursettings.h"
#include <QVariantMap>
#include <QVector3D>

namespace GlassMaterials {

inline QVariantMap wallpaperOptics(const QJsonObject &profile, bool adaptive)
{
    const auto shared = profile.value(QStringLiteral("values")).toObject();
    const auto shader = shaderSettings(profile);
    const auto geometry = geometryFrom(profile.value(QStringLiteral("geometry")).toObject());
    const auto ratio = [&](const char *name) { return float(geometry.value(QLatin1String(name)).toDouble()); };
    const auto n = [&](const char *name, double fallback, double limit) {
        return float(number(shared, name, fallback, 0, limit));
    };
    const auto finishMap = [](const Finish &finish) {
        return QVariantMap{{QStringLiteral("top"), QVariant::fromValue(finish.top)},
            {QStringLiteral("center"), QVariant::fromValue(finish.center)},
            {QStringLiteral("bottom"), QVariant::fromValue(finish.bottom)},
            {QStringLiteral("midpoint"), finish.midpoint}, {QStringLiteral("fill"), finish.fill}};
    };
    const auto blur = blurSettings(n("BlurStrength", 5, maxBlurStrength));
    return {
        {QStringLiteral("model"), shader.model},
        {QStringLiteral("parameters"), QVariant::fromValue(shader.optics)},
        {QStringLiteral("detail"), QVariant::fromValue(shader.detail)},
        {QStringLiteral("surface"), QVariant::fromValue(shader.surface)},
        {QStringLiteral("flecks"), QVariant::fromValue(shader.flecks)},
        {QStringLiteral("gemstone"), QVariant::fromValue(shader.gemstone)},
        {QStringLiteral("extra"), QVariant::fromValue(shader.extra)},
        {QStringLiteral("animated"), isAnimated(shader.model)},
        {QStringLiteral("materialLightness"), materialLightness(shader.model)},
        {QStringLiteral("ratios"), QVariant::fromValue(QVector4D(ratio("BevelRatio"), ratio("BezelRatio"),
             ratio("RefractionRatio"), ratio("ChromaticShiftRatio")))},
        {QStringLiteral("highlightRatio"), ratio("HighlightRatio")},
        {QStringLiteral("highlightStrength"), n("HighlightStrength", .1, maxHighlightStrength)},
        {QStringLiteral("refraction"), n("MagnifyGlassStrength", .02, .2)},
        {QStringLiteral("blurLevels"), blur.levels},
        {QStringLiteral("blurOffset"), blur.offset},
        {QStringLiteral("coverage"), n("BlurCoverage", 1, 1)},
        {QStringLiteral("grain"), n("NoiseStrength", 0, 100) / 100},
        {QStringLiteral("adaptive"), adaptive},
        {QStringLiteral("light"), finishMap(finish(shared, false))},
        {QStringLiteral("dark"), finishMap(finish(shared, true))},
        {QStringLiteral("calibration"), number(profile.value(QStringLiteral("multipliers")).toObject(),
                                               "widgets", 1, 0, maxBevelMultiplier)},
        {QStringLiteral("color"), QVariant::fromValue(QVector3D(n("Saturation", 1.33, 5),
             n("Contrast", 1, 5), n("Brightness", 1, 5)))},
    };
}

}
