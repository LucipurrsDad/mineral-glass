// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <KConfigGroup>
#include <QColor>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <algorithm>
#include <cmath>

namespace GlassMaterials {
inline const QStringList components = {QStringLiteral("general"), QStringLiteral("finder"),
    QStringLiteral("menus"), QStringLiteral("popups"), QStringLiteral("apps"), QStringLiteral("search"),
    QStringLiteral("control-center"), QStringLiteral("about"), QStringLiteral("dock"), QStringLiteral("panel"),
    QStringLiteral("widgets")};

inline constexpr double maxGlobalBevel = 300;
inline constexpr double maxBevelMultiplier = 4;
inline const auto globalOpticsKey = QStringLiteral("GlobalOptics");
inline constexpr auto unifiedKey = "UnifiedMaterial";
inline constexpr int unifiedVersion = 1;
inline constexpr double legacyReferenceSize = 640.0;

inline QJsonObject activePreset(const KConfigGroup &group, const QJsonArray &presets)
{
    const int id = std::max(1, group.readEntry("MaterialPreset", 1));
    const int variant = group.readEntry("BackingTint", 0);
    auto fallback = presets.first().toObject();
    bool matched = false;
    for (const auto &entry : presets) {
        const auto preset = entry.toObject();
        if (preset.value(QStringLiteral("value")).toInt() != id) continue;
        if (preset.value(QStringLiteral("variant")).toInt() == variant) return preset;
        if (!matched) fallback = preset;
        matched = true;
    }
    return fallback;
}

struct GeometryField {
    const char *key;
    const char *legacy;
    double initial;
    double maximum;
};

inline constexpr GeometryField geometryFields[] = {
    {"BevelRatio", "RefractionWidth", .10, .40},
    {"BezelRatio", "EdgeLensDepth", .025, .40},
    {"RefractionRatio", "RefractionWidth", .10, .40},
    {"HighlightRatio", "HighlightWidth", .025, .40},
    {"ChromaticShiftRatio", "RgbDriftStrength", .0125, .20},
};

inline QJsonObject merge(QJsonObject base, const QJsonObject &overrides)
{
    for (auto i = overrides.begin(); i != overrides.end(); ++i) base.insert(i.key(), i.value());
    return base;
}

inline QJsonObject defaults(const QJsonObject &preset, bool tinted)
{
    auto base = preset.value(QStringLiteral("values")).toObject();
    if (tinted) base = merge(base, preset.value(QStringLiteral("tinted_values")).toObject());
    QJsonObject result;
    const auto overrides = preset.value(QStringLiteral("components")).toObject();
    for (const auto &component : components)
        result.insert(component, merge(base, overrides.value(component).toObject()));
    return result;
}

inline QJsonObject readLegacy(const KConfigGroup &group, QJsonObject values)
{
    for (auto i = values.begin(); i != values.end(); ++i) {
        if (i.value().isBool()) i.value() = group.readEntry(i.key(), i.value().toBool());
        else if (i.value().isDouble()) i.value() = group.readEntry(i.key(), i.value().toDouble());
        else i.value() = group.readEntry(i.key(), QColor(i.value().toString())).name(QColor::HexRgb);
    }
    for (const QString &stop : {QStringLiteral("Top"), QStringLiteral("Center"), QStringLiteral("Bottom")}) {
        const auto dark = QStringLiteral("Gradient") + stop + QStringLiteral("DarkColor");
        const auto light = QStringLiteral("Gradient") + stop + QStringLiteral("Color");
        if (!group.hasKey(dark) && group.hasKey(light)) values[dark] = values.value(light);
    }
    return values;
}

// Missing component settings inherit the old active material, including user
// overrides. Dock and Control Center retain their historical exceptions.
inline QJsonObject read(const KConfigGroup &group, const QJsonObject &preset, bool tinted, const QJsonObject &legacyDefaults)
{
    Q_UNUSED(tinted);
    const auto legacy = readLegacy(group, legacyDefaults);
    const auto saved = QJsonDocument::fromJson(group.readEntry("ComponentMaterials", QString()).toUtf8()).object();
    const auto exceptions = preset.value(QStringLiteral("components")).toObject();
    QJsonObject result;
    for (const auto &component : components) {
        auto values = merge(legacy, exceptions.value(component).toObject());
        // General remains in its historical keys for existing installers and tools.
        auto stored = saved.value(component).toObject();
        if (component == QStringLiteral("general")) {
            for (const auto &key : legacy.keys()) stored.remove(key);
        }
        values = merge(values, stored);
        result.insert(component, values);
    }
    return result;
}

inline double number(const QJsonObject &v, const char *key, double fallback, double lo, double hi)
{
    const double value = v.value(QLatin1String(key)).toDouble(fallback);
    return std::isfinite(value) ? qBound(lo, value, hi) : fallback;
}

inline QJsonObject readObject(const KConfigGroup &group, const char *key)
{
    return QJsonDocument::fromJson(group.readEntry(key, QByteArray())).object();
}

inline QJsonObject storedMaterial(const KConfigGroup &group)
{
    const auto document = readObject(group, unifiedKey);
    return document.value(QStringLiteral("version")).toInt() == unifiedVersion ? document : QJsonObject{};
}

inline QJsonObject factoryValues(const QJsonObject &preset)
{
    return merge({{QStringLiteral("DarkGradientStrength"), 1}}, preset.value(QStringLiteral("values")).toObject());
}

inline QJsonObject geometryFrom(const QJsonObject &saved, const QJsonObject &legacy = {})
{
    QJsonObject result;
    for (const auto &field : geometryFields) {
        const double migrated = number(legacy, field.legacy, field.initial * legacyReferenceSize,
                                       0, field.maximum * legacyReferenceSize) / legacyReferenceSize;
        result[QLatin1String(field.key)] = number(saved, field.key, migrated, 0, field.maximum);
    }
    return result;
}

inline QJsonObject legacySource(const KConfigGroup &group)
{
    const auto global = readObject(group, "GlobalMaterialProfile");
    const auto general = readObject(group, "ComponentMaterials").value(QStringLiteral("general")).toObject();
    return general.value(globalOpticsKey).toBool() ? global.value(QStringLiteral("values")).toObject() : general;
}

inline QJsonObject materialValues(QJsonObject values)
{
    for (const auto &field : geometryFields) values.remove(QLatin1String(field.legacy));
    for (const auto &key : {globalOpticsKey, QStringLiteral("OpticalShader"), QStringLiteral("OpticalShaderParameters"),
                           QStringLiteral("BlurDecorations"), QStringLiteral("BackdropGap"), QStringLiteral("BackdropFeather"),
                           QStringLiteral("BackdropShadow"), QStringLiteral("BackdropCurve"), QStringLiteral("BackdropTopFade"),
                           QStringLiteral("SurfaceBlur")})
        values.remove(key);
    return values;
}

inline QJsonObject readUnified(const KConfigGroup &group, const QJsonObject &preset)
{
    const auto factory = factoryValues(preset);
    auto document = storedMaterial(group);
    if (document.isEmpty()) {
        const auto global = readObject(group, "GlobalMaterialProfile");
        auto legacy = merge(factory, legacySource(group));
        const auto general = readObject(group, "ComponentMaterials").value(QStringLiteral("general")).toObject();
        if (!general.value(globalOpticsKey).toBool()) {
            const auto keys = readLegacy(group, factory);
            for (auto it = keys.begin(); it != keys.end(); ++it) {
                if (group.hasKey(it.key()) || !general.contains(it.key())) legacy[it.key()] = it.value();
            }
        }
        // Black OpalGL is the material of a fresh install. Settings from
        // before the materials existed keep the classic glass they had.
        bool fresh = global.isEmpty() && general.isEmpty();
        for (const auto &key : factory.keys()) fresh = fresh && !group.hasKey(key);
        const auto shader = global.value(QStringLiteral("OpticalShader")).toString(
            general.value(QStringLiteral("OpticalShader")).toString(fresh ? QStringLiteral("black-opal") : QStringLiteral("acrylic")));
        auto profiles = global.value(QStringLiteral("shaderProfiles")).toObject();
        if (profiles.isEmpty()) {
            const auto parameters = general.value(QStringLiteral("OpticalShaderParameters")).toObject();
            if (shader == QStringLiteral("liquid")) profiles[QStringLiteral("liquid")] = parameters;
            else if (shader.endsWith(QStringLiteral("-opal"))) profiles[QStringLiteral("opal")] = parameters;
            else if (shader != QStringLiteral("acrylic")) {
                profiles[QStringLiteral("mineral")] = parameters;
                if (shader == QStringLiteral("amber")) profiles[QStringLiteral("amber")] = parameters;
            }
        }
        const auto liquidKey = QStringLiteral("liquid");
        auto liquid = profiles.value(liquidKey).toObject();
        if (liquid.contains(QStringLiteral("refraction"))) {
            liquid[QStringLiteral("refractionGain")] = liquid.take(QStringLiteral("refraction")).toDouble(8) / 8;
        }
        if (liquid.contains(QStringLiteral("bevelDepth"))) {
            liquid[QStringLiteral("bezelGain")] = liquid.take(QStringLiteral("bevelDepth")).toDouble(64) / 16;
        }
        if (!liquid.isEmpty()) profiles[liquidKey] = liquid;
        document = {{QStringLiteral("version"), unifiedVersion}, {QStringLiteral("values"), legacy},
            {QStringLiteral("geometry"), geometryFrom({}, legacy)},
            {QStringLiteral("multipliers"), global.value(QStringLiteral("multipliers")).toObject()},
            {QStringLiteral("OpticalShader"), shader}, {QStringLiteral("shaderProfiles"), profiles}};
    }
    document[QStringLiteral("values")] = materialValues(merge(factory, document.value(QStringLiteral("values")).toObject()));
    return document;
}

inline float referenceSize(float width, float height)
{
    return std::max(0.0f, std::min(width, height));
}

inline float bandWidth(float reference, float ratio, float calibration)
{
    // A zero-width band is disabled. Leave room for a flat center even
    // with a high calibration. No minimum pixel size or size thresholds.
    return std::min(reference * ratio * calibration, reference * 0.40f);
}

inline bool isControlPanel(const QString &caption)
{
    return caption == QStringLiteral("mttkde-control-center") || caption == QStringLiteral("mttkde-launcher-options")
        || caption == QStringLiteral("mttkde-wifi")
        || caption == QStringLiteral("mttkde-bluetooth") || caption == QStringLiteral("mttkde-battery") || caption == QStringLiteral("mttkde-calendar");
}

inline QString classify(const QString &resource, const QString &caption, bool dock, bool popup, bool applet,
                        const QString &aboutTitle)
{
    const QString name = resource.toLower();
    if (name == QStringLiteral("plasmashell") || name == QStringLiteral("org.kde.plasmashell")) {
        if (isControlPanel(caption) || caption == QStringLiteral("mttkde-notifications") || caption == QStringLiteral("mttkde-notification-center")) return QStringLiteral("control-center");
        if (caption == QStringLiteral("mttkde-apps")) return QStringLiteral("apps");
        if (caption == QStringLiteral("mttkde-search")) return QStringLiteral("search");
        if (caption == aboutTitle || caption == QStringLiteral("About This Computer")) return QStringLiteral("about");
    }
    if (name == QStringLiteral("mac-tahoe-clipboard") && caption == QStringLiteral("Clipboard")) return QStringLiteral("apps");
    if (dock) return caption == QStringLiteral("mttkde-dock") ? QStringLiteral("dock") : QStringLiteral("panel");
    if (applet && (name == QStringLiteral("plasmashell") || name == QStringLiteral("org.kde.plasmashell"))) return QStringLiteral("popups");
    if (popup || applet) return QStringLiteral("menus");
    if (name == QStringLiteral("dolphin") || name == QStringLiteral("org.kde.dolphin")
        || name == QStringLiteral("nautilus") || name == QStringLiteral("org.gnome.nautilus")) return QStringLiteral("finder");
    return QStringLiteral("general");
}
}
