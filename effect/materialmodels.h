// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "componentmaterials.h"
#include <QVector3D>
#include <QVector4D>
#include <cmath>
#include <initializer_list>
#include <array>

namespace GlassMaterials {
// The order is part of the shader uniform interface. Config stores these
// names, independently of Acrylic Glass's existing appearance preset IDs.
inline const QStringList shaderKeys = {
    QStringLiteral("acrylic"), QStringLiteral("liquid"), QStringLiteral("milky-opal"), QStringLiteral("black-opal"),
    QStringLiteral("jade"), QStringLiteral("patina"), QStringLiteral("sapphire"), QStringLiteral("amber"),
    QStringLiteral("labradorite"), QStringLiteral("obsidian"), QStringLiteral("fluorite"), QStringLiteral("agate"),
    QStringLiteral("ruby"), QStringLiteral("slime"), QStringLiteral("riptide"),
    QStringLiteral("retro"),
};
inline const auto shaderKey = QStringLiteral("OpticalShader");
enum ShaderModel { Acrylic, Liquid, MilkyOpal, BlackOpal, Jade, Patina, Sapphire, Amber, Labradorite, Obsidian, Fluorite, Agate, Ruby, Slime, Riptide, Retro };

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

// Animated materials. Keys, ranges and defaults match FabGUI's SlimeGL and
// RiptideGL settings; switches are stored as 0 or 1.
inline constexpr std::array slimeParameters{
    Parameter{"transparency", .30, 0, 1, .01},
    Parameter{"refraction", 0, 0, 1, .01},
    Parameter{"motion", .65, 0, 2, .01},
    Parameter{"swirl", .63, 0, 1, .01},
    Parameter{"viscosity", .69, 0, 1, .01},
    Parameter{"drips", .55, 0, 1, .01},
    Parameter{"bubbles", .62, 0, 1, .01},
    Parameter{"bubbleSize", 1, .5, 1.6, .01},
    Parameter{"bubbleRandomness", .74, 0, 1, .01},
    Parameter{"glow", .57, 0, 1, .01},
    Parameter{"eyeActivity", .52, 0, 1, .01},
    Parameter{"eyes", 1, 0, 1, 1},
    Parameter{"cursor", 0, 0, 1, 1},
    Parameter{"animated", 1, 0, 1, 1},
    Parameter{"rate", 30, 5, 60, 5},
};
inline constexpr std::array riptideParameters{
    Parameter{"transparency", .42, 0, 1, .01},
    Parameter{"refraction", 0, 0, 1, .01},
    Parameter{"depth", .56, 0, 1, .01},
    Parameter{"clarity", .70, 0, 1, .01},
    Parameter{"color", .48, 0, 1, .01},
    Parameter{"reflection", .60, 0, 1, .01},
    Parameter{"roughness", .31, 0, 1, .01},
    Parameter{"motion", .66, 0, 2, .01},
    Parameter{"waveHeight", .56, 0, 1, .01},
    Parameter{"waveScale", 76, 28, 152, 1},
    Parameter{"steepness", .46, 0, 1, .01},
    Parameter{"currentSpeed", .52, 0, 2, .01},
    Parameter{"currentDirection", 28, 0, 360, 1},
    Parameter{"turbulence", .40, 0, 1, .01},
    Parameter{"ripples", .56, 0, 1, .01},
    Parameter{"caustics", .56, 0, 1, .01},
    Parameter{"causticScale", 49, 15, 126, 1},
    Parameter{"causticMotion", .54, 0, 2, .01},
    Parameter{"wildlife", 1, 0, 1, 1},
    Parameter{"wildlifeDensity", .56, 0, 1, .01},
    Parameter{"bioluminescence", 0, 0, 1, 1},
    Parameter{"planktonDensity", .36, 0, 1, .01},
    Parameter{"planktonGlow", .46, 0, 1, .01},
    Parameter{"foamDensity", .43, 0, 1, .01},
    Parameter{"foamIntensity", .61, 0, 1, .01},
    Parameter{"sunlight", .65, 0, 1, .01},
    Parameter{"moonlight", 0, 0, 1, .01},
    Parameter{"lightDirection", 232, 0, 360, 1},
    Parameter{"lightning", 0, 0, 1, 1},
    Parameter{"lightningFrequency", .46, 0, 1, .01},
    Parameter{"lightningIntensity", .42, 0, 1, .01},
    Parameter{"animated", 1, 0, 1, 1},
    Parameter{"rate", 30, 5, 60, 5},
};

// JadeGL and PatinaGL detail. Order follows the MineralDetail block in
// mineral-material.glsl: five groups of four, the last ones unused.
inline constexpr std::array jadeParameters{
    Parameter{"hue", .5, 0, 1, .01}, Parameter{"milk", .5, 0, 1, .01},
    Parameter{"inclusionTone", .5, 0, 1, .01}, Parameter{"whiteCoverage", .42, 0, 1, .01},
    Parameter{"inclusionDensity", .5, 0, 1, .01}, Parameter{"inclusionSize", .5, 0, 1, .01},
    Parameter{"inclusionComplexity", .6, 0, 1, .01}, Parameter{"sharpness", .62, 0, 1, .01},
    Parameter{"veins", .5, 0, 1, .01}, Parameter{"depth", .6, 0, 1, .01},
    Parameter{"translucency", .55, 0, 1, .01}, Parameter{"scattering", .5, 0, 1, .01},
    Parameter{"opacity", .88, 0, 1, .01}, Parameter{"refraction", 1, 0, 2, .01},
    Parameter{"frost", 0, 0, 12, .1}, Parameter{"saturation", 1, 0, 2, .01},
    Parameter{"polish", .6, 0, 1, .01},
};
inline constexpr std::array patinaParameters{
    Parameter{"coverage", .58, 0, 1, .01}, Parameter{"copper", .5, 0, 1, .01},
    Parameter{"hue", .5, 0, 1, .01}, Parameter{"pale", .45, 0, 1, .01},
    Parameter{"grain", .55, 0, 1, .01}, Parameter{"grainScale", 2.6, 1, 8, .1},
    Parameter{"pattern", 120, 40, 260, 1}, Parameter{"sharpness", .72, 0, 1, .01},
    Parameter{"complexity", .7, 0, 1, .01}, Parameter{"relief", .55, 0, 1, .01},
    Parameter{"reflectivity", .6, 0, 1, .01}, Parameter{"roughness", .7, 0, 1, .01},
    Parameter{"opacity", .9, 0, 1, .01}, Parameter{"refraction", 1, 0, 2, .01},
    Parameter{"frost", 0, 0, 12, .1},
};
inline bool hasDetail(int model) { return model == Jade || model == Patina; }

inline constexpr std::array retroParameters{
    Parameter{"genre", 8, 0, 8, 1},          // 0..7 one game, 8 rotates through all
    Parameter{"depth", 2, 1, 2, 1},          // bits per pixel
    Parameter{"palette", 0, 0, 3, 1},        // green, amber, ice, paper
    Parameter{"pixel", 3, 2, 8, .5},
    Parameter{"speed", 1, .25, 3, .05},
    Parameter{"density", .5, 0, 1, .01},
    Parameter{"scanlines", .35, 0, 1, .01},
    Parameter{"persistence", .4, 0, 1, .01},
    Parameter{"curvature", 0, 0, 1, .01},
    Parameter{"transparency", .35, 0, 1, .01},
    Parameter{"refraction", 0, 0, 1, .01},
    Parameter{"animated", 1, 0, 1, 1},
    Parameter{"rate", 30, 5, 60, 5},
};

// A preset resets its material to the defaults above, then applies these.
struct PresetValue { const char *key; double value; };
struct AnimatedPreset { const char *name; std::initializer_list<PresetValue> values; };
inline const std::array<AnimatedPreset, 4> slimePresets{{
    {"Classic Ectoplasm", {}},
    {"Radioactive Ooze", {{"transparency", .22}, {"refraction", .36}, {"motion", 1.2}, {"swirl", .95},
        {"viscosity", .48}, {"drips", .92}, {"bubbles", .96}, {"bubbleSize", 1.23}, {"bubbleRandomness", .9},
        {"glow", 1}, {"eyeActivity", .81}}},
    {"Lazy Slime", {{"transparency", .42}, {"motion", .24}, {"swirl", .29}, {"viscosity", .94}, {"drips", .28},
        {"bubbles", .34}, {"glow", .38}, {"eyeActivity", .19}, {"rate", 15}}},
    {"Extremely Suspicious Slime", {{"transparency", .25}, {"motion", .42}, {"viscosity", .83},
        {"eyeActivity", .94}, {"cursor", 1}}},
}};
inline const std::array<AnimatedPreset, 5> riptidePresets{{
    {"Tropical Lagoon", {{"depth", .10}, {"clarity", .95}, {"color", .03}, {"transparency", .47},
        {"waveHeight", .35}, {"waveScale", 84}, {"steepness", .3}, {"motion", .59}, {"turbulence", .19},
        {"ripples", .38}, {"caustics", .92}, {"causticScale", 43}, {"sunlight", .94}, {"foamDensity", .11},
        {"reflection", .49}}},
    {"Open Ocean", {}},
    {"Midnight Ocean", {{"depth", .73}, {"color", .81}, {"transparency", .22}, {"clarity", .54},
        {"sunlight", .04}, {"moonlight", .84}, {"reflection", .76}, {"roughness", .25}, {"motion", .52},
        {"waveScale", 96}, {"waveHeight", .51}, {"caustics", .27}, {"foamDensity", .24}, {"wildlife", 0},
        {"bioluminescence", 1}, {"planktonDensity", .47}, {"planktonGlow", .78}}},
    {"Raging Riptide", {{"depth", .77}, {"color", .37}, {"transparency", .19}, {"refraction", .48},
        {"clarity", .34}, {"sunlight", .22}, {"moonlight", .31}, {"reflection", .77}, {"roughness", .57},
        {"motion", 1.08}, {"waveHeight", 1}, {"waveScale", 61}, {"steepness", .91}, {"currentSpeed", 1.2},
        {"turbulence", .91}, {"ripples", .84}, {"foamDensity", .92}, {"foamIntensity", .88}, {"caustics", .24},
        {"wildlife", 0}, {"lightning", 1}}},
    {"Glassy Sea", {{"depth", .38}, {"color", .49}, {"transparency", .49}, {"clarity", .81}, {"motion", .29},
        {"waveHeight", .31}, {"waveScale", 145}, {"steepness", .16}, {"turbulence", .05}, {"currentSpeed", .19},
        {"ripples", .09}, {"foamDensity", 0}, {"reflection", .94}, {"roughness", .06}, {"caustics", .30},
        {"wildlifeDensity", .27}}},
}};

inline const std::array<AnimatedPreset, 4> retroPresets{{
    {"Pocket Arcade", {}},
    {"Amber Mainframe", {{"palette", 1}, {"depth", 1}, {"scanlines", .7}, {"persistence", .8}, {"curvature", .45}, {"pixel", 4}}},
    {"Frantic Cabinet", {{"palette", 2}, {"speed", 2.4}, {"density", 1}, {"pixel", 2.5}, {"scanlines", .2}, {"persistence", .65}}},
    {"Mosaic Lens", {{"palette", 3}, {"transparency", .8}, {"refraction", 1}, {"pixel", 6}, {"scanlines", 0}, {"persistence", .2}}},
}};

inline bool isAnimated(int model) { return model == Slime || model == Riptide || model == Retro; }
inline bool isMineral(int model) { return model >= Jade && model <= Ruby; }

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
    case BlackOpal: case Sapphire: case Ruby: case Slime: case Riptide: case Retro: return 0;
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
    QVector4D extra;
    // Animated materials: phase speeds (x, y, z), update interval in
    // milliseconds (0 = frozen) and the features computed by the host.
    QVector3D speeds;
    int interval = 0;
    float eyeActivity = 0;      // SlimeGL; 0 hides the eyes
    bool cursorAware = false;   // SlimeGL
    float lightningFrequency = 0, lightningIntensity = 0; // RiptideGL; frequency 0 = off
    bool wildlife = false;      // RiptideGL
    int retroGenre = 8;         // RetroGL
    float retroDensity = .5f;   // RetroGL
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
    } else if (result.model == Slime) {
        const auto values = profiles.value(QStringLiteral("slime")).toObject();
        const auto v = [&](size_t i) { return slimeParameters[i].read(values); };
        result.optics = {v(0), v(1), v(3), v(4)};
        result.detail = {v(5), v(6), v(7), v(8)};
        result.surface.setX(v(9));
        const bool eyes = v(11) >= .5f;
        result.eyeActivity = eyes ? std::max(v(10), .001f) : 0;
        result.cursorAware = v(12) >= .5f;
        result.speeds = {(v(2) > 0 || v(5) > 0 || v(6) > 0) ? 1.f : 0.f, v(2), eyes ? v(10) * 2 : 0};
        if (v(13) >= .5f && !result.speeds.isNull()) result.interval = qRound(1000 / v(14));
    } else if (result.model == Riptide) {
        const auto values = profiles.value(QStringLiteral("riptide")).toObject();
        const auto v = [&](size_t i) { return riptideParameters[i].read(values); };
        const float radians = float(M_PI / 180);
        result.optics = {v(0), v(1), v(2), v(3)};
        result.detail = {v(8), v(9), v(10), v(13)};
        result.surface = {v(25), v(26), v(27) * radians, 0};
        result.flecks = {v(4), v(5), v(6), v(19)};
        result.gemstone = {v(12) * radians, v(14), v(15), v(16)};
        result.extra = {v(23), v(24), v(20) >= .5f ? v(21) : 0, v(22)};
        result.wildlife = v(18) >= .5f && v(19) > 0;
        if (v(28) >= .5f) {
            result.lightningFrequency = v(29);
            result.lightningIntensity = v(30);
        }
        result.speeds = {v(7), v(7) * v(17), v(7) * v(11)};
        if (v(31) >= .5f && !result.speeds.isNull()) result.interval = qRound(1000 / v(32));
    } else if (result.model == Retro) {
        const auto values = profiles.value(QStringLiteral("retro")).toObject();
        const auto v = [&](size_t i) { return retroParameters[i].read(values); };
        result.optics = {v(3), v(1), v(2), v(9)};
        result.detail = {v(6), v(7), v(8), v(10)};
        result.extra = {160, 90, 0, 0};
        result.retroGenre = qRound(v(0));
        result.retroDensity = v(5);
        result.speeds = {v(4), 0, 0};
        if (v(11) >= .5f) result.interval = qRound(1000 / v(12));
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
        if (result.model == Jade) {
            const auto values = profiles.value(QStringLiteral("jade")).toObject();
            const auto v = [&](size_t i) { return jadeParameters[i].read(values); };
            result.detail = {v(0), v(1), v(2), v(3)};
            result.surface = {v(4), v(5), v(6), v(7)};
            result.flecks = {v(8), v(9), v(10), v(11)};
            result.gemstone = {v(12), v(13), v(14), 0};
            result.extra = {v(15), v(16), 0, 0};
        } else if (result.model == Patina) {
            const auto values = profiles.value(QStringLiteral("patina")).toObject();
            const auto v = [&](size_t i) { return patinaParameters[i].read(values); };
            result.detail = {v(0), v(1), v(2), v(3)};
            result.surface = {v(4), v(5), v(6), v(7)};
            result.flecks = {v(8), v(9), v(10), v(11)};
            result.gemstone = {v(12), v(13), v(14), 0};
        }
    }
    return result;
}
}
