// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "componentmaterials.h"
#include <QVector4D>
#include <array>

namespace GlassMaterials {
// The order is part of the shader uniform interface. Config stores these
// names, independently of Acrylic Glass's existing appearance preset IDs.
inline const QStringList shaderKeys = {
    QStringLiteral("acrylic"), QStringLiteral("liquid"), QStringLiteral("milky-opal"), QStringLiteral("black-opal"),
    QStringLiteral("jade"), QStringLiteral("patina"), QStringLiteral("sapphire"), QStringLiteral("amber"),
    QStringLiteral("labradorite"), QStringLiteral("obsidian"), QStringLiteral("fluorite"), QStringLiteral("agate"),
    QStringLiteral("ruby"),
};
inline const auto shaderKey = QStringLiteral("OpticalShader");
enum ShaderModel { Acrylic, Liquid, MilkyOpal, BlackOpal, Jade, Patina, Sapphire, Amber, Labradorite, Obsidian, Fluorite, Agate, Ruby };

struct Parameter {
    const char *key;
    double initial;
    double minimum;
    double maximum;
    double step;

    float read(const QJsonObject &values) const {
        return number(values, key, initial, minimum, maximum);
    }
};

inline constexpr std::array liquidParameters{
    Parameter{"refractionGain", 1, 0, 4, 0.05},
    Parameter{"bezelGain", 4, 0, 6, 0.05},
    Parameter{"aberration", 0, 0, 1, 0.05},
    Parameter{"magnification", 1, 0.8, 1.2, 0.01},
    Parameter{"specular", 1, 0, 2, 0.05},
};
inline constexpr std::array opalParameters{
    Parameter{"density", 1, 0, 1, 0.05},
    Parameter{"ior", 1.45, 1, 2, 0.01},
    Parameter{"refraction", .86, 0, 2, 0.05},
    Parameter{"scattering", .48, 0, 1, 0.05},
    Parameter{"depth", 1, 0.1, 2, 0.05},
    Parameter{"spectral", .84, 0, 2, 0.05},
    Parameter{"scale", 62, 12, 160, 1},
    Parameter{"complexity", .78, 0, 1, 0.05},
    Parameter{"parallax", .80, 0, 1.5, 0.05},
    Parameter{"reflectivity", .80, 0, 1.5, 0.05},
    Parameter{"highlight", .88, 0, 2, 0.05},
};
inline constexpr std::array mineralParameters{
    Parameter{"refraction", 1, 0, 2, 0.05},
    Parameter{"viewAngle", 0, -1, 1, 0.05},
};
inline constexpr std::array amberParameters{
    Parameter{"inclusionDensity", 1, 0, 2, 0.05},
    Parameter{"inclusionSize", 1, 0.5, 1.55, 0.05},
    Parameter{"inclusionDepth", .72, 0, 1, 0.05},
};
inline constexpr std::array rubyParameters{Parameter{"transparency", 0, 0, 1, .01}};

inline constexpr std::array fleckParameters{
    Parameter{"stripeContrast", .12, 0, 1, .05},
    Parameter{"stripeSpacing", .28, .12, 1, .02},
    Parameter{"iridescence", .35, 0, 1, .05},
    Parameter{"grainSize", 1, .5, 1.5, .01},
    Parameter{"grainSizeRandomness", 0, 0, 1, .01},
    Parameter{"inclusions", 0, 0, 1, .01},
};

inline bool hasFlecks(int model)
{
    return model == MilkyOpal || model == BlackOpal || model == Sapphire || model == Ruby;
}

inline auto fleckDefaults(int model)
{
    auto parameters = fleckParameters;
    if (model == BlackOpal) {
        parameters[0].initial = .15;
        parameters[1].initial = .30;
        parameters[2].initial = .40;
    } else if (model == Sapphire) {
        parameters[0].initial = .34;
        parameters[1].initial = .24;
        parameters[2].initial = .24;
    } else if (model == Ruby) {
        parameters[0].initial = .24;
        parameters[1].initial = .26;
        parameters[4].initial = .25;
        parameters[5].initial = .44;
    }
    return parameters;
}

// -1 keeps adaptive palette behavior for materials without a fixed polarity.
inline int materialLightness(int model)
{
    switch (model) {
    case MilkyOpal: case Jade: case Fluorite: case Agate: return 1;
    case BlackOpal: case Sapphire: case Ruby: return 0;
    default: return -1;
    }
}

inline double mineralTintLightness(const QJsonObject &tints, const QString &material)
{
    const double tint = tints.value(material).toDouble();
    return std::isfinite(tint) ? std::clamp(tint, -1.0, 1.0) : 0.0;
}

struct ShaderSettings {
    int model = Acrylic;
    QVector4D optics;
    QVector4D detail;
    QVector4D surface;
    QVector4D flecks;
    QVector4D gemstone;
};

inline ShaderSettings shaderSettings(const QJsonObject &profile)
{
    ShaderSettings result;
    result.model = std::max(0, int(shaderKeys.indexOf(profile.value(shaderKey).toString())));
    const float refraction = number(profile.value(QStringLiteral("values")).toObject(),
                                   "MagnifyGlassStrength", .02, 0, .2) / .032f;
    const auto profiles = profile.value(QStringLiteral("shaderProfiles")).toObject();
    if (hasFlecks(result.model)) {
        const auto values = profiles.value(QStringLiteral("flecks")).toObject().value(shaderKeys.at(result.model)).toObject();
        const auto p = fleckDefaults(result.model);
        const float iridescence = p[2].read(values);
        result.flecks = {values.value(QStringLiteral("striations")).toBool(true) ? 1.f : 0.f,
                         p[0].read(values), p[1].read(values), iridescence};
        result.gemstone = {p[3].read(values), p[4].read(values), iridescence, p[5].read(values)};
    }
    if (result.model == Liquid) {
        const auto &p = liquidParameters;
        const auto values = profiles.value(QStringLiteral("liquid")).toObject();
        result.optics = {p[0].read(values) * refraction, p[1].read(values) * refraction, p[2].read(values), p[3].read(values)};
        result.surface.setX(p[4].read(values));
    } else if (result.model == MilkyOpal || result.model == BlackOpal) {
        const auto &p = opalParameters;
        const auto values = profiles.value(QStringLiteral("opal")).toObject();
        result.optics = {p[0].read(values), p[1].read(values), p[2].read(values) * refraction, p[3].read(values)};
        result.detail = {p[4].read(values), p[5].read(values), p[6].read(values), p[7].read(values)};
        result.surface = {p[8].read(values), p[9].read(values), 0, p[10].read(values)};
    } else if (result.model >= Jade) {
        const auto &p = mineralParameters;
        const auto values = profiles.value(QStringLiteral("mineral")).toObject();
        const float tint = mineralTintLightness(profiles.value(QStringLiteral("mineralTints")).toObject(),
                                                shaderKeys.at(result.model));
        result.optics = {p[0].read(values) * refraction, p[1].read(values), tint, 0};
        if (result.model == Ruby)
            result.optics.setW(rubyParameters[0].read(profiles.value(QStringLiteral("ruby")).toObject()));
        const auto &a = amberParameters;
        const auto amber = profiles.value(QStringLiteral("amber")).toObject();
        result.detail = {a[0].read(amber), a[1].read(amber), a[2].read(amber), 0};
    }
    return result;
}
}
