/*
    SPDX-FileCopyrightText: 2010 Fredrik Höglund <fredrik@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include "ui_config.h"
#include <KCModule>
#include <QWidget>
#include <QJsonObject>
#include <QMap>
#include <QComboBox>
#include <array>

namespace KWin {

class LiquidGlassEffectConfig : public KCModule
{
    Q_OBJECT

public:
    explicit LiquidGlassEffectConfig(QObject* parent, const KPluginMetaData& data);
    ~LiquidGlassEffectConfig() override;

    void load() override;
    void save() override;
    void defaults() override;

private:
    void applyPreset(int index);
    void setupGeometry(const QStringList &componentLabels);
    void setupShaderControls(QVBoxLayout *layout, QWidget *parent);
    void showFleckSettings(int model);
    void showProfile(const QJsonObject &profile);
    QJsonObject profile() const;
    QJsonObject shaderProfiles() const;
    // Each material keeps its own tuning: leaving one stores its values,
    // geometry and parameters, returning to it brings them back.
    QJsonObject materialSnapshot(int model) const;
    void switchMaterial(int model);
    QJsonObject m_perMaterial;
    QString m_shownShader;
    QJsonObject bevelMultipliers() const;
    QJsonObject presetAt(int index) const;
    QJsonObject m_values;
    QMap<QString, QWidget *> m_controls;
    QMap<QString, QDoubleSpinBox *> m_geometry;
    QMap<QString, QDoubleSpinBox *> m_bevelMultipliers;
    QComboBox *m_shaderSelector = nullptr;
    QCheckBox *m_matchScheme = nullptr;
    // Automatic updates: the installer's daily systemd user timer, off until the user turns it on here.
    QCheckBox *m_autoUpdate = nullptr;
    bool m_autoUpdateEnabled = false;
    void loadAutoUpdate();
    bool applyAutoUpdate(QString *error);
    void matchColorScheme(int model);
    QDoubleSpinBox *m_mineralTint = nullptr;
    QJsonObject m_mineralTints;
    QWidget *m_fleckGroup = nullptr;
    QCheckBox *m_fleckStriations = nullptr;
    std::array<QDoubleSpinBox *, 6> m_fleckFields{};
    QJsonObject m_flecks;
    QMap<QString, QMap<QString, QDoubleSpinBox *>> m_shaderFields;
    bool m_loading = false;
    ::Ui::GlassEffectConfig ui;
};

} // namespace KWin
