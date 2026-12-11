/*
    SPDX-FileCopyrightText: 2010 Fredrik Höglund <fredrik@kde.org>
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#include "config.h"
#include <QSaveFile>
#include "glassconfig.h"
#include "presets.h"
#include "../componentmaterials.h"
#include "../materialmodels.h"
#include <KLocalizedString>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QDir>
#include <QApplication>
#include <QCheckBox>
#include <QPalette>
#include <QProcess>
#include <QStandardPaths>
#include <QLabel>
#include <QDBusMessage>
#include <QScrollArea>

#include "kwineffects_interface.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <KPluginFactory>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace KWin {

K_PLUGIN_CLASS(LiquidGlassEffectConfig)

LiquidGlassEffectConfig::LiquidGlassEffectConfig(QObject* parent, const KPluginMetaData& data)
    : KCModule(qobject_cast<QWidget *>(parent), data)
{
    if (this->parent() != parent)
        setParent(parent);
    ui.setupUi(widget());
    const auto presets = QJsonDocument::fromJson(materialPresetsJson).array();
    int row = 0;
    for (const auto &entry : presets) {
        const int value = entry.toObject().value(QStringLiteral("value")).toInt();
        ui.kcfg_MaterialPreset->addItem(entry.toObject().value(QStringLiteral("title")).toString(), value);
        ui.kcfg_MaterialPreset->setItemData(row++, entry.toObject().value(QStringLiteral("variant")).toInt(), Qt::UserRole + 1);
    }
    connect(ui.kcfg_BackingTint, &QSpinBox::valueChanged,
            ui.kcfg_MaterialPreset, &PresetComboBox::setBackingTint);
    const QStringList labels = {i18n("Application windows"), i18n("File manager"), i18n("Menus"),
        i18n("Plasma widget popups"), i18n("Launcher and clipboard"), i18n("Search"),
        i18n("Quick settings"), i18n("System information"), i18n("Dock"), i18n("Panels"), i18n("Desktop widgets")};
    for (const auto &field : GlassMaterials::geometryFields) {
        if (auto *control = widget()->findChild<QWidget *>(QStringLiteral("kcfg_") + QLatin1String(field.legacy)))
            ui.opticsGroupForm->removeRow(control);
    }
    const auto scrollTab = [this](QWidget *page, int index, const QString &title) {
        const int previous = ui.settingsTabs->indexOf(page);
        if (previous >= 0) ui.settingsTabs->removeTab(previous);
        auto *scroll = new QScrollArea(ui.settingsTabs);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        scroll->setWidget(page);
        ui.settingsTabs->insertTab(index, scroll, title);
    };
    auto *tip = new QLabel(i18n("Apply updates the glass on menus, desktop widgets and translucent windows."), ui.tabGlass);
    tip->setWordWrap(true);
    ui.glassLayout->insertWidget(0, tip);
    auto *finish = new QWidget(ui.settingsTabs);
    auto *finishLayout = new QVBoxLayout(finish);
    ui.opticsGroup->setTitle(i18n("Color and grain"));
    finishLayout->addWidget(ui.opticsGroup);
    finishLayout->addWidget(ui.gradientGroup);
    finishLayout->addStretch();
    ui.settingsTabs->removeTab(ui.settingsTabs->indexOf(ui.tabOptics));
    delete ui.tabOptics;
    scrollTab(ui.tabGlass, 0, i18n("Glass"));
    scrollTab(finish, 1, i18n("Color & tint"));
    auto *error = new QLabel(widget());
    error->setObjectName(QStringLiteral("applyError"));
    error->setWordWrap(true);
    error->hide();
    ui.verticalLayoutMain->insertWidget(0, error);
    for (const auto &entry : {QStringLiteral("BlurCoverage"), QStringLiteral("SurfaceTransparencyLight"), QStringLiteral("SurfaceTransparencyDark")}) {
        auto *number = new QDoubleSpinBox(widget());
        number->setObjectName(QStringLiteral("kcfg_") + entry);
        number->setDecimals(2);
        if (entry == QStringLiteral("BlurCoverage")) {
            number->setRange(0, 1);
            number->setSingleStep(.01);
            number->setToolTip(i18n("Amount of blurred backdrop in the centre. 1 keeps full blur; lower values reveal more sharp background."));
            ui.surfaceGroupForm->addRow(i18n("Blur coverage"), number);
        } else {
            number->setRange(0, 100);
            number->setSuffix(QStringLiteral(" %"));
            number->setToolTip(i18n("Transparency of the glass tint. The client’s background, text and icons keep their own opacity."));
            ui.surfaceGroupForm->addRow(entry.endsWith(QStringLiteral("Light")) ? i18n("Transparency (Light)") : i18n("Transparency (Dark)"), number);
        }
    }
    auto *darkGradient = new QDoubleSpinBox(ui.gradientGroup);
    darkGradient->setObjectName(QStringLiteral("kcfg_DarkGradientStrength"));
    darkGradient->setRange(0, 1);
    darkGradient->setSingleStep(.05);
    const int gradientRow = ui.gradientGroupForm->rowCount();
    ui.gradientGroupForm->addWidget(new QLabel(i18n("Dark gradient strength"), ui.gradientGroup), gradientRow, 0);
    ui.gradientGroupForm->addWidget(darkGradient, gradientRow, 1);
    auto keys = GlassMaterials::factoryValues(presetAt(0)).keys();
    for (const auto &key : keys) {
        if (key == QStringLiteral("BlurDecorations")) continue;
        auto *control = widget()->findChild<QWidget *>(QStringLiteral("kcfg_") + key);
        if (!control) continue;
        m_controls.insert(key, control);
        // Only compatibility settings bind to the old KConfig skeleton.
        control->setObjectName(QStringLiteral("glass_") + key);
    }
    BlurConfig::instance("kwinrc");
    addConfig(BlurConfig::self(), widget());
    for (auto it = m_controls.begin(); it != m_controls.end(); ++it) {
        auto *control = it.value();
        control->setObjectName(QStringLiteral("kcfg_") + it.key());
        const auto changed = [this] { if (!m_loading) setNeedsSave(true); };
        if (auto *number = qobject_cast<QDoubleSpinBox *>(control)) connect(number, &QDoubleSpinBox::valueChanged, this, changed);
        else if (auto *integer = qobject_cast<QSpinBox *>(control)) connect(integer, &QSpinBox::valueChanged, this, changed);
        else if (auto *toggle = qobject_cast<QCheckBox *>(control)) connect(toggle, &QCheckBox::toggled, this, changed);
        else if (auto *color = qobject_cast<GradientColorButton *>(control)) connect(color, &GradientColorButton::colorChanged, this, changed);
    }
    auto *materials = new QWidget(ui.settingsTabs);
    materials->setObjectName(QStringLiteral("tabMaterials"));
    auto *materialLayout = new QVBoxLayout(materials);
    setupShaderControls(materialLayout, materials);
    materialLayout->addStretch();
    scrollTab(materials, 2, i18n("Material detail"));
    setupGeometry(labels);
    ui.settingsTabs->setCurrentIndex(0);

    // Appearance presets seed the shared controls and keep the selected shader.
    connect(ui.kcfg_MaterialPreset, &QComboBox::activated, this, &LiquidGlassEffectConfig::applyPreset);
    connect(ui.resetPreset, &QPushButton::clicked, this, [this] {
        applyPreset(ui.kcfg_MaterialPreset->currentIndex());
    });
    const auto updateGradient = [this](bool enabled) {
        ui.kcfg_GradientTopColor->setEnabled(enabled);
        ui.kcfg_GradientTopDarkColor->setEnabled(enabled);
        ui.kcfg_GradientCenterColor->setEnabled(enabled);
        ui.kcfg_GradientCenterDarkColor->setEnabled(enabled);
        ui.kcfg_GradientCenterOpacity->setEnabled(enabled);
        ui.kcfg_GradientCenterPosition->setEnabled(enabled);
        ui.kcfg_GradientBottomColor->setEnabled(enabled);
        ui.kcfg_GradientBottomDarkColor->setEnabled(enabled);
        ui.kcfg_GradientTopOpacity->setEnabled(enabled);
        ui.kcfg_GradientBottomOpacity->setEnabled(enabled);
    };
    connect(ui.kcfg_DarkGradientOverlay, &QCheckBox::toggled, this, updateGradient);
    connect(ui.kcfg_DarkGradientOverlay, &QCheckBox::toggled, darkGradient, &QWidget::setEnabled);
    updateGradient(ui.kcfg_DarkGradientOverlay->isChecked());

    // Keep the filtering mode deterministic even if older configs had both unset.
    if (!ui.kcfg_BlurMatching->isChecked() && !ui.kcfg_BlurNonMatching->isChecked()) {
        ui.kcfg_BlurNonMatching->setChecked(true);
    }
}

LiquidGlassEffectConfig::~LiquidGlassEffectConfig() { }

void LiquidGlassEffectConfig::applyPreset(int index)
{
    if (index < 0 || index >= ui.kcfg_MaterialPreset->count()) return;
    const auto preset = presetAt(index);
    const int variant = preset.value(QStringLiteral("variant")).toInt();
    auto next = profile();
    ui.kcfg_BackingTint->setValue(variant);
    const auto values = GlassMaterials::factoryValues(preset);
    next[QStringLiteral("values")] = values;
    next[QStringLiteral("geometry")] = GlassMaterials::geometryFrom({}, values);
    showProfile(next);
    setNeedsSave(true);
}

QJsonObject LiquidGlassEffectConfig::presetAt(int index) const
{
    const auto presets = QJsonDocument::fromJson(materialPresetsJson).array();
    return presets.at(index).toObject();
}

static QJsonObject valuesFrom(const QMap<QString, QWidget *> &controls)
{
    QJsonObject values;
    for (auto it = controls.begin(); it != controls.end(); ++it) {
        if (auto *number = qobject_cast<QDoubleSpinBox *>(it.value())) values[it.key()] = number->value();
        else if (auto *integer = qobject_cast<QSpinBox *>(it.value())) values[it.key()] = integer->value();
        else if (auto *toggle = qobject_cast<QCheckBox *>(it.value())) values[it.key()] = toggle->isChecked();
        else if (auto *color = qobject_cast<GradientColorButton *>(it.value())) values[it.key()] = color->color().name(QColor::HexRgb);
    }
    return values;
}

static void showValues(const QMap<QString, QWidget *> &controls, const QJsonObject &values)
{
    for (auto it = controls.begin(); it != controls.end(); ++it) {
        const auto value = values.value(it.key());
        if (auto *number = qobject_cast<QDoubleSpinBox *>(it.value())) number->setValue(value.toDouble());
        else if (auto *integer = qobject_cast<QSpinBox *>(it.value())) integer->setValue(value.toInt());
        else if (auto *toggle = qobject_cast<QCheckBox *>(it.value())) toggle->setChecked(value.toBool());
        else if (auto *color = qobject_cast<GradientColorButton *>(it.value())) color->setColor(QColor(value.toString()));
    }
}

void LiquidGlassEffectConfig::setupGeometry(const QStringList &componentLabels)
{
    auto *tab = new QWidget(ui.settingsTabs);
    auto *layout = new QVBoxLayout(tab);
    auto *description = new QLabel(i18n("Leave these at 1× to use the same proportional edge on every surface."), tab);
    description->setWordWrap(true);
    layout->addWidget(description);
    auto *scroll = new QScrollArea(tab);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    layout->addWidget(scroll);
    auto *content = new QWidget(scroll);
    auto *body = new QVBoxLayout(content);
    body->setContentsMargins(0, 0, 0, 0);

    auto *geometry = new QGroupBox(i18n("Edges & light"), ui.tabGlass);
    auto *geometryRows = new QFormLayout(geometry);
    const QStringList labels{i18n("Bevel width"), i18n("Bezel thickness"), i18n("Refraction region"),
                             i18n("Highlight width"), i18n("Color separation")};
    int row = 0;
    for (const auto &field : GlassMaterials::geometryFields) {
        const auto key = QString::fromLatin1(field.key);
        auto *number = new QDoubleSpinBox(geometry);
        number->setObjectName(QStringLiteral("global_") + key);
        number->setRange(0, 100 * field.maximum);
        number->setDecimals(2);
        number->setSingleStep(.25);
        number->setSuffix(QStringLiteral(" %"));
        number->setToolTip(i18n("Percent of the surface’s shorter side. Set to 0% to turn this band off."));
        m_geometry[key] = number;
        geometryRows->addRow(labels.at(row++), number);
        connect(number, &QDoubleSpinBox::valueChanged, this, [this] { if (!m_loading) setNeedsSave(true); });
    }
    const auto moveControl = [geometryRows](QFormLayout *from, QLabel *label, QWidget *control, int row) {
        const auto previous = from->takeRow(control);
        delete previous.labelItem;
        delete previous.fieldItem;
        geometryRows->insertRow(row, label, control);
    };
    moveControl(ui.surfaceGroupForm, ui.labelMagnifyGlassStrength, ui.kcfg_MagnifyGlassStrength, 3);
    moveControl(ui.opticsGroupForm, ui.labelHighlightStrength, ui.kcfg_HighlightStrength, 5);
    ui.labelHighlightStrength->setText(i18n("Highlight intensity"));
    ui.kcfg_HighlightStrength->setToolTip(i18n("Set the width above 0% to show the highlight."));
    auto *highlightWidth = m_geometry.value(QStringLiteral("HighlightRatio"));
    highlightWidth->setSpecialValueText(i18n("Off"));
    connect(highlightWidth, &QDoubleSpinBox::valueChanged, ui.kcfg_HighlightStrength,
            [control = ui.kcfg_HighlightStrength](double width) { control->setEnabled(width > 0); });
    ui.kcfg_HighlightStrength->setEnabled(highlightWidth->value() > 0);
    ui.glassLayout->insertWidget(ui.glassLayout->count() - 1, geometry);

    auto *components = new QGroupBox(i18n("Component geometry multipliers"), content);
    auto *rows = new QFormLayout(components);
    for (int i = 0; i < GlassMaterials::components.size(); ++i) {
        const auto &component = GlassMaterials::components.at(i);
        auto *multiplier = new QDoubleSpinBox(components);
        multiplier->setObjectName(QStringLiteral("bevelMultiplier_") + component);
        multiplier->setDecimals(2);
        multiplier->setRange(0, GlassMaterials::maxBevelMultiplier);
        multiplier->setSingleStep(0.1);
        multiplier->setValue(1);
        multiplier->setSuffix(QStringLiteral(" ×"));
        m_bevelMultipliers[component] = multiplier;
        auto *calibration = new QWidget(components);
        auto *calibrationLayout = new QHBoxLayout(calibration);
        calibrationLayout->setContentsMargins(0, 0, 0, 0);
        calibrationLayout->addWidget(multiplier);
        auto *sample = new QLabel(calibration);
        calibrationLayout->addWidget(sample);
        calibrationLayout->addStretch();
        auto *bevel = m_geometry.value(QStringLiteral("BevelRatio"));
        const auto updateSample = [sample, multiplier, bevel] {
            const auto width = GlassMaterials::bandWidth(100, bevel->value() / 100, multiplier->value());
            sample->setText(i18n("%1 px per 100 px", QString::number(width, 'f', 2)));
        };
        connect(bevel, &QDoubleSpinBox::valueChanged, calibration, updateSample);
        connect(multiplier, &QDoubleSpinBox::valueChanged, calibration, updateSample);
        updateSample();
        rows->addRow(componentLabels.at(i), calibration);
        connect(multiplier, &QDoubleSpinBox::valueChanged, this, [this] { if (!m_loading) setNeedsSave(true); });
    }
    auto *reset = new QPushButton(i18n("Reset multipliers"), components);
    reset->setObjectName(QStringLiteral("resetBevelMultipliers"));
    rows->addRow(reset);
    connect(reset, &QPushButton::clicked, this, [this] {
        for (auto *multiplier : std::as_const(m_bevelMultipliers)) multiplier->setValue(1);
    });
    body->addWidget(components);
    scroll->setWidget(content);
    ui.settingsTabs->addTab(tab, i18n("Calibration"));
}

void LiquidGlassEffectConfig::setupShaderControls(QVBoxLayout *layout, QWidget *parent)
{
    auto *group = new QGroupBox(i18n("Optical material"), parent);
    auto *form = new QFormLayout(group);
    m_shaderSelector = new QComboBox(group);
    m_shaderSelector->setObjectName(QStringLiteral("globalShader"));
    const QStringList names{ i18n("Classic glass"), QStringLiteral("LiquidGL"), i18n("Milky OpalGL"),
        i18n("Black OpalGL"), QStringLiteral("JadeGL"), QStringLiteral("PatinaGL"), QStringLiteral("SapphireGL"),
        QStringLiteral("AmberGL"), QStringLiteral("LabradoriteGL"), QStringLiteral("ObsidianGL"),
        QStringLiteral("FluoriteGL"), QStringLiteral("AgateGL"), QStringLiteral("RubyGL"),
        QStringLiteral("SlimeGL"), QStringLiteral("RiptideGL"), QStringLiteral("RetroGL") };
    for (int i = 0; i < names.size(); ++i)
        m_shaderSelector->addItem(names.at(i), GlassMaterials::shaderKeys.at(i));
    ui.presetGroupForm->insertRow(0, i18n("Material"), m_shaderSelector);
    m_matchScheme = new QCheckBox(i18n("Match the color scheme to the material"), group);
    m_matchScheme->setObjectName(QStringLiteral("matchColorScheme"));
    m_matchScheme->setToolTip(i18n("The glass cannot recolor text drawn by panels and applications. When you apply a light material such as Milky OpalGL, switch the desktop to a light color scheme so that text turns dark; switch to a dark scheme for a dark material. Materials without a fixed lightness leave the scheme alone."));
    ui.presetGroupForm->insertRow(1, QString(), m_matchScheme);
    connect(m_matchScheme, &QCheckBox::toggled, this, [this] { if (!m_loading) setNeedsSave(true); });
    m_autoUpdate = new QCheckBox(i18n("Automatic updates"), group);
    m_autoUpdate->setObjectName(QStringLiteral("automaticUpdates"));
    ui.presetGroupForm->insertRow(2, QString(), m_autoUpdate);
    connect(m_autoUpdate, &QCheckBox::toggled, this, [this] { if (!m_loading) setNeedsSave(true); });
    auto *note = new QLabel(i18n("Mineral, liquid and animated profiles are available on widgets and in KWin 6.8 Wayland. Other compositor backends use Classic glass. SlimeGL and RiptideGL repaint the surfaces they cover at their update rate."), group);
    note->setWordWrap(true);
    form->addRow(note);
    const auto addParameters = [&](const QString &family, const auto &parameters, const QStringList &labels) {
        auto *fields = new QWidget(group);
        auto *rows = new QFormLayout(fields);
        rows->setContentsMargins(0, 0, 0, 0);
        for (int i = 0; i < labels.size(); ++i) {
            const auto &parameter = parameters.at(i);
            const auto key = QString::fromLatin1(parameter.key);
            auto *number = new QDoubleSpinBox(fields);
            number->setObjectName(QStringLiteral("optical_") + family + QLatin1Char('_') + key);
            number->setDecimals(2);
            number->setRange(parameter.minimum, parameter.maximum);
            number->setSingleStep(parameter.step);
            number->setValue(parameter.initial);
            m_shaderFields[family][key] = number;
            rows->addRow(labels.at(i), number);
            connect(number, &QDoubleSpinBox::valueChanged, this, [this] { if (!m_loading) setNeedsSave(true); });
        }
        form->addRow(fields);
        return fields;
    };
    auto *liquid = addParameters(QStringLiteral("liquid"), GlassMaterials::liquidParameters,
        {i18n("Liquid refraction gain"), i18n("Liquid bezel gain"), i18n("Chromatic aberration"),
         i18n("Magnification"), i18n("Specular intensity")});
    auto *opal = addParameters(QStringLiteral("opal"), GlassMaterials::opalParameters,
        {i18n("Substrate density"), i18n("Index of refraction"), i18n("Opal refraction"), i18n("Internal scattering"),
         i18n("Optical depth"), i18n("Spectral intensity"), i18n("Mineral scale (px)"), i18n("Mineral complexity"),
         i18n("Internal parallax"), i18n("Surface reflectivity"), i18n("Edge highlight intensity")});
    auto *mineral = addParameters(QStringLiteral("mineral"), GlassMaterials::mineralParameters,
        {i18n("Mineral refraction"), i18n("View angle")});
    m_mineralTint = new QDoubleSpinBox(mineral);
    m_mineralTint->setObjectName(QStringLiteral("mineralTintLightness"));
    m_mineralTint->setRange(-100, 100);
    m_mineralTint->setDecimals(0);
    m_mineralTint->setSingleStep(5);
    m_mineralTint->setSuffix(QStringLiteral(" %"));
    m_mineralTint->setToolTip(i18n("Darken or lighten the selected mineral’s tint. 0% keeps its original tint. Transparency and text are unchanged."));
    static_cast<QFormLayout *>(mineral->layout())->addRow(i18n("Tint lightness"), m_mineralTint);
    connect(m_mineralTint, &QDoubleSpinBox::valueChanged, this, [this](double tint) {
        if (m_loading) return;
        m_mineralTints[m_shaderSelector->currentData().toString()] = tint / 100;
        setNeedsSave(true);
    });
    auto *amber = addParameters(QStringLiteral("amber"), GlassMaterials::amberParameters,
        {i18n("Inclusion density"), i18n("Inclusion size"), i18n("Inclusion depth")});
    auto *ruby = addParameters(QStringLiteral("ruby"), GlassMaterials::rubyParameters, {i18n("Transparency")});
    // Animated materials: a preset row, then every control. Switches are
    // stored as numbers, so they use the same fields (0 = off, 1 = on).
    const auto addPresets = [&](QWidget *fields, const QString &family, const auto &parameters, const auto &presets) {
        auto *choice = new QComboBox(fields);
        choice->setObjectName(QStringLiteral("optical_") + family + QStringLiteral("_preset"));
        choice->addItem(i18n("Custom"));
        for (const auto &preset : presets) choice->addItem(QString::fromLatin1(preset.name));
        static_cast<QFormLayout *>(fields->layout())->insertRow(0, i18n("Preset"), choice);
        connect(choice, &QComboBox::activated, this, [this, family, &parameters, &presets](int index) {
            if (index < 1) return;
            const auto fieldsFor = m_shaderFields.value(family);
            for (const auto &parameter : parameters)
                fieldsFor.value(QString::fromLatin1(parameter.key))->setValue(parameter.initial);
            for (const auto &value : presets[index - 1].values)
                fieldsFor.value(QString::fromLatin1(value.key))->setValue(value.value);
        });
    };
    auto *slime = addParameters(QStringLiteral("slime"), GlassMaterials::slimeParameters,
        {i18n("Transparency"), i18n("Refraction"), i18n("Slime motion"), i18n("Swirl strength"), i18n("Viscosity"),
         i18n("Drips"), i18n("Bubbles"), i18n("Bubble size"), i18n("Bubble size randomness"), i18n("Glow"),
         i18n("Eye activity"), i18n("Living eyes"), i18n("Cursor awareness"),
         i18n("Animate"), i18n("Updates per second")});
    addPresets(slime, QStringLiteral("slime"), GlassMaterials::slimeParameters, GlassMaterials::slimePresets);
    auto *riptide = addParameters(QStringLiteral("riptide"), GlassMaterials::riptideParameters,
        {i18n("Transparency"), i18n("Refraction"), i18n("Water depth"), i18n("Water clarity"),
         i18n("Water color (turquoise to indigo)"), i18n("Reflection strength"), i18n("Surface roughness"),
         i18n("Ocean motion"), i18n("Wave height"), i18n("Wave scale (px)"), i18n("Wave steepness"),
         i18n("Current speed"), i18n("Current direction (°)"), i18n("Turbulence"), i18n("Ripples"),
         i18n("Caustic intensity"), i18n("Caustic scale (px)"), i18n("Caustic motion"),
         i18n("Wildlife"), i18n("Wildlife density"), i18n("Bioluminescence"),
         i18n("Plankton density"), i18n("Plankton glow"), i18n("Seafoam density"), i18n("Seafoam intensity"),
         i18n("Sunlight"), i18n("Moonlight"), i18n("Light direction (°)"), i18n("Lightning"),
         i18n("Lightning frequency"), i18n("Lightning intensity"), i18n("Animate"),
         i18n("Updates per second")});
    addPresets(riptide, QStringLiteral("riptide"), GlassMaterials::riptideParameters, GlassMaterials::riptidePresets);
    auto *retro = addParameters(QStringLiteral("retro"), GlassMaterials::retroParameters,
        {i18n("Game"),
         i18n("Color depth"), i18n("Palette"), i18n("Pixel size (px)"),
         i18n("Simulation speed"), i18n("Entity density"), i18n("Scanlines"), i18n("Phosphor persistence"),
         i18n("Screen curvature"), i18n("Transparency"), i18n("Refraction"), i18n("Run the games"),
         i18n("Updates per second")});
    addPresets(retro, QStringLiteral("retro"), GlassMaterials::retroParameters, GlassMaterials::retroPresets);
    auto *jade = addParameters(QStringLiteral("jade"), GlassMaterials::jadeParameters,
        {i18n("Primary green hue"), i18n("Milky white color"), i18n("Dark inclusion color"), i18n("White mineral coverage"),
         i18n("Inclusion density"), i18n("Inclusion size"), i18n("Inclusion complexity"), i18n("Mineral boundary sharpness"),
         i18n("Vein intensity"), i18n("Internal depth"), i18n("Translucency"), i18n("Light scattering"),
         i18n("Material opacity"), i18n("Refraction"), i18n("Frost (px)"), i18n("Green saturation"),
         i18n("Surface polish")});
    auto *patina = addParameters(QStringLiteral("patina"), GlassMaterials::patinaParameters,
        {i18n("Patina coverage"), i18n("Copper color (red to golden)"), i18n("Patina color (green to turquoise)"),
         i18n("Pale mineral deposits"), i18n("Fine grain intensity"), i18n("Grain scale (px)"),
         i18n("Large-scale pattern size (px)"), i18n("Boundary sharpness"), i18n("Boundary complexity"),
         i18n("Surface relief"), i18n("Copper reflectivity"), i18n("Patina roughness"), i18n("Material opacity"),
         i18n("Background refraction"), i18n("Frost (px)")});
    // Switches and named choices keep their number field as the stored value
    // (presets and saved profiles write to it) and show a proper control.
    const auto replaceField = [this](const QString &family, const QString &key, QWidget *control) {
        auto *number = m_shaderFields.value(family).value(key);
        auto *rows = static_cast<QFormLayout *>(number->parentWidget()->layout());
        int row = 0;
        QFormLayout::ItemRole role = QFormLayout::FieldRole;
        rows->getWidgetPosition(number, &row, &role);
        rows->removeWidget(number);
        number->hide();
        control->setParent(number->parentWidget());
        control->setObjectName(number->objectName() + QStringLiteral("_control"));
        rows->setWidget(row, QFormLayout::FieldRole, control);
        return number;
    };
    const auto asSwitch = [&](const QString &family, const QString &key) {
        auto *box = new QCheckBox;
        auto *number = replaceField(family, key, box);
        box->setChecked(number->value() >= .5);
        connect(box, &QCheckBox::toggled, number, [number](bool on) { number->setValue(on ? 1 : 0); });
        connect(number, &QDoubleSpinBox::valueChanged, box, [box](double value) {
            const QSignalBlocker blocker(box);
            box->setChecked(value >= .5);
        });
    };
    const auto asChoice = [&](const QString &family, const QString &key, const QStringList &names, int first) {
        auto *choice = new QComboBox;
        choice->addItems(names);
        auto *number = replaceField(family, key, choice);
        choice->setCurrentIndex(qRound(number->value()) - first);
        connect(choice, &QComboBox::currentIndexChanged, number, [number, first](int index) { number->setValue(index + first); });
        connect(number, &QDoubleSpinBox::valueChanged, choice, [choice, first](double value) {
            const QSignalBlocker blocker(choice);
            choice->setCurrentIndex(qRound(value) - first);
        });
    };
    for (const auto *key : {"eyes", "cursor", "animated"}) asSwitch(QStringLiteral("slime"), QLatin1String(key));
    for (const auto *key : {"wildlife", "bioluminescence", "lightning", "animated"}) asSwitch(QStringLiteral("riptide"), QLatin1String(key));
    asSwitch(QStringLiteral("retro"), QStringLiteral("animated"));
    asChoice(QStringLiteral("retro"), QStringLiteral("genre"), {i18n("Space shooter"), i18n("Platformer"), i18n("Racing"),
        i18n("Dungeon crawler"), i18n("Pong"), i18n("Survivors-like"), i18n("City builder"), i18n("Artillery"),
        i18n("Rotate through all")}, 0);
    asChoice(QStringLiteral("retro"), QStringLiteral("depth"), {i18n("1-bit monochrome"), i18n("2-bit, four tones")}, 1);
    asChoice(QStringLiteral("retro"), QStringLiteral("palette"), {i18n("Handheld green"), i18n("Amber terminal"), i18n("Ice"), i18n("Paper white")}, 0);
    m_fleckGroup = new QWidget(group);
    auto *fleckRows = new QFormLayout(m_fleckGroup);
    fleckRows->setContentsMargins(0, 0, 0, 0);
    m_fleckStriations = new QCheckBox(m_fleckGroup);
    m_fleckStriations->setObjectName(QStringLiteral("fleckStriations"));
    fleckRows->addRow(i18n("Fleck striations"), m_fleckStriations);
    const auto saveFlecks = [this] {
        if (m_loading) return;
        const QString material = m_shaderSelector->currentData().toString();
        auto flecks = m_flecks.value(material).toObject();
        flecks[QStringLiteral("striations")] = m_fleckStriations->isChecked();
        for (size_t i = 0; i < m_fleckFields.size(); ++i) {
            flecks[QLatin1String(GlassMaterials::fleckParameters[i].key)] = m_fleckFields[i]->value() / 100.;
        }
        m_flecks[material] = flecks;
        setNeedsSave(true);
    };
    connect(m_fleckStriations, &QCheckBox::toggled, this, saveFlecks);
    const QStringList fleckLabels{i18n("Stripe contrast"), i18n("Stripe spacing"), i18n("Iridescence"),
        i18n("Grain Size"), i18n("Grain Size Randomness"), i18n("Inclusions")};
    for (size_t i = 0; i < m_fleckFields.size(); ++i) {
        const auto &parameter = GlassMaterials::fleckParameters[i];
        auto *field = new QDoubleSpinBox(m_fleckGroup);
        m_fleckFields[i] = field;
        field->setObjectName(QStringLiteral("fleck_") + QLatin1String(parameter.key));
        field->setDecimals(0);
        field->setRange(parameter.minimum * 100, parameter.maximum * 100);
        field->setSingleStep(parameter.step * 100);
        field->setSuffix(QStringLiteral(" %"));
        fleckRows->addRow(fleckLabels.at(i), field);
        connect(field, &QDoubleSpinBox::valueChanged, this, saveFlecks);
        if (i < 2) connect(m_fleckStriations, &QCheckBox::toggled, field, &QWidget::setEnabled);
    }
    m_fleckFields[1]->setToolTip(i18n("Distance between stripes, as a percentage of the fleck width."));
    m_fleckFields[2]->setToolTip(i18n("Angle-dependent color and reflected light on the flecks. 0% turns it off."));
    form->addRow(m_fleckGroup);
    const auto showFields = [=, this](int model) {
        if (!m_loading) switchMaterial(model);
        liquid->setVisible(model == GlassMaterials::Liquid);
        opal->setVisible(model == GlassMaterials::MilkyOpal || model == GlassMaterials::BlackOpal);
        mineral->setVisible(GlassMaterials::isMineral(model));
        slime->setVisible(model == GlassMaterials::Slime);
        riptide->setVisible(model == GlassMaterials::Riptide);
        retro->setVisible(model == GlassMaterials::Retro);
        jade->setVisible(model == GlassMaterials::Jade);
        patina->setVisible(model == GlassMaterials::Patina);
        amber->setVisible(model == GlassMaterials::Amber);
        ruby->setVisible(model == GlassMaterials::Ruby);
        showFleckSettings(model);
        const QSignalBlocker blocker(m_mineralTint);
        m_mineralTint->setValue(100 * GlassMaterials::mineralTintLightness(m_mineralTints, m_shaderSelector->currentData().toString()));
        if (!m_loading) setNeedsSave(true);
    };
    connect(m_shaderSelector, &QComboBox::currentIndexChanged, this, showFields);
    m_loading = true;
    showFields(GlassMaterials::Acrylic);
    m_loading = false;
    layout->addWidget(group);
}

void LiquidGlassEffectConfig::showFleckSettings(int model)
{
    const bool visible = GlassMaterials::hasFlecks(model);
    m_fleckGroup->setVisible(visible);
    if (!visible) return;
    const auto values = m_flecks.value(GlassMaterials::shaderKeys.at(model)).toObject();
    const auto parameters = GlassMaterials::fleckDefaults(model);
    const QSignalBlocker toggleBlocker(m_fleckStriations);
    m_fleckStriations->setChecked(values.value(QStringLiteral("striations")).toBool(true));
    for (size_t i = 0; i < m_fleckFields.size(); ++i) {
        const QSignalBlocker fieldBlocker(m_fleckFields[i]);
        m_fleckFields[i]->setValue(100 * parameters[i].read(values));
        m_fleckFields[i]->setEnabled(i >= 2 || m_fleckStriations->isChecked());
    }
}

static QStringList familiesFor(int model)
{
    using namespace GlassMaterials;
    QStringList families;
    if (model == Liquid) families << QStringLiteral("liquid");
    if (model == MilkyOpal || model == BlackOpal) families << QStringLiteral("opal");
    if (isMineral(model)) families << QStringLiteral("mineral");
    for (const auto &[own, key] : {std::pair{Jade, "jade"}, {Patina, "patina"}, {Amber, "amber"}, {Ruby, "ruby"},
                                   {Slime, "slime"}, {Riptide, "riptide"}, {Retro, "retro"}})
        if (model == own) families << QString::fromLatin1(key);
    return families;
}

QJsonObject LiquidGlassEffectConfig::materialSnapshot(int model) const
{
    QJsonObject geometry, fields;
    for (auto it = m_geometry.cbegin(); it != m_geometry.cend(); ++it)
        geometry[it.key()] = it.value()->value() / 100;
    for (const auto &family : familiesFor(model)) {
        QJsonObject values;
        const auto numbers = m_shaderFields.value(family);
        for (auto field = numbers.cbegin(); field != numbers.cend(); ++field)
            values[field.key()] = field.value()->value();
        fields[family] = values;
    }
    return {{QStringLiteral("values"), GlassMaterials::merge(m_values, valuesFrom(m_controls))},
            {QStringLiteral("geometry"), geometry}, {QStringLiteral("fields"), fields}};
}

void LiquidGlassEffectConfig::switchMaterial(int model)
{
    const auto next = GlassMaterials::shaderKeys.at(model);
    if (next == m_shownShader) return;
    if (!m_shownShader.isEmpty())
        m_perMaterial[m_shownShader] = materialSnapshot(GlassMaterials::shaderKeys.indexOf(m_shownShader));
    m_shownShader = next;
    // A material that has not been tuned yet starts from what is on screen.
    const auto saved = m_perMaterial.value(next).toObject();
    if (saved.isEmpty()) return;
    m_loading = true;
    m_values = GlassMaterials::materialValues(GlassMaterials::merge(m_values, saved.value(QStringLiteral("values")).toObject()));
    showValues(m_controls, m_values);
    const auto geometry = saved.value(QStringLiteral("geometry")).toObject();
    for (auto it = m_geometry.cbegin(); it != m_geometry.cend(); ++it)
        if (geometry.contains(it.key())) it.value()->setValue(100 * geometry.value(it.key()).toDouble());
    const auto fields = saved.value(QStringLiteral("fields")).toObject();
    for (auto family = fields.constBegin(); family != fields.constEnd(); ++family) {
        const auto numbers = m_shaderFields.value(family.key());
        const auto values = family.value().toObject();
        for (auto value = values.constBegin(); value != values.constEnd(); ++value)
            if (auto *number = numbers.value(value.key())) number->setValue(value.value().toDouble());
    }
    m_loading = false;
}

QJsonObject LiquidGlassEffectConfig::shaderProfiles() const
{
    QJsonObject profiles;
    for (auto family = m_shaderFields.cbegin(); family != m_shaderFields.cend(); ++family) {
        QJsonObject values;
        for (auto field = family->cbegin(); field != family->cend(); ++field)
            values[field.key()] = field.value()->value();
        profiles[family.key()] = values;
    }
    profiles[QStringLiteral("mineralTints")] = m_mineralTints;
    profiles[QStringLiteral("flecks")] = m_flecks;
    return profiles;
}

QJsonObject LiquidGlassEffectConfig::profile() const
{
    QJsonObject geometry;
    for (auto it = m_geometry.cbegin(); it != m_geometry.cend(); ++it)
        geometry[it.key()] = it.value()->value() / 100;
    auto materials = m_perMaterial;
    const auto shown = m_shaderSelector->currentData().toString();
    materials[shown] = materialSnapshot(m_shaderSelector->currentIndex());
    return {{QStringLiteral("version"), GlassMaterials::unifiedVersion},
            {QStringLiteral("materials"), materials},
            {QStringLiteral("values"), GlassMaterials::merge(m_values, valuesFrom(m_controls))},
            {QStringLiteral("geometry"), geometry}, {QStringLiteral("multipliers"), bevelMultipliers()},
            {GlassMaterials::shaderKey, m_shaderSelector->currentData().toString()},
            {QStringLiteral("shaderProfiles"), shaderProfiles()}};
}

QJsonObject LiquidGlassEffectConfig::bevelMultipliers() const
{
    QJsonObject result;
    for (auto it = m_bevelMultipliers.cbegin(); it != m_bevelMultipliers.cend(); ++it)
        result[it.key()] = it.value()->value();
    return result;
}

void LiquidGlassEffectConfig::showProfile(const QJsonObject &profile)
{
    m_loading = true;
    m_values = GlassMaterials::materialValues(profile.value(QStringLiteral("values")).toObject());
    showValues(m_controls, m_values);
    const auto geometry = GlassMaterials::geometryFrom(profile.value(QStringLiteral("geometry")).toObject());
    for (auto it = m_geometry.cbegin(); it != m_geometry.cend(); ++it)
        it.value()->setValue(100 * geometry.value(it.key()).toDouble());
    const auto multipliers = profile.value(QStringLiteral("multipliers")).toObject();
    for (auto it = m_bevelMultipliers.cbegin(); it != m_bevelMultipliers.cend(); ++it)
        it.value()->setValue(multipliers.value(it.key()).toDouble(1));
    const auto restore = [&profile, this](const QString &family, const auto &parameters) {
        const auto values = profile.value(QStringLiteral("shaderProfiles")).toObject().value(family).toObject();
        const auto fields = m_shaderFields.value(family);
        for (const auto &parameter : parameters)
            fields.value(QString::fromLatin1(parameter.key))->setValue(parameter.read(values));
    };
    restore(QStringLiteral("liquid"), GlassMaterials::liquidParameters);
    restore(QStringLiteral("opal"), GlassMaterials::opalParameters);
    restore(QStringLiteral("mineral"), GlassMaterials::mineralParameters);
    restore(QStringLiteral("amber"), GlassMaterials::amberParameters);
    restore(QStringLiteral("ruby"), GlassMaterials::rubyParameters);
    restore(QStringLiteral("slime"), GlassMaterials::slimeParameters);
    restore(QStringLiteral("riptide"), GlassMaterials::riptideParameters);
    restore(QStringLiteral("retro"), GlassMaterials::retroParameters);
    restore(QStringLiteral("jade"), GlassMaterials::jadeParameters);
    restore(QStringLiteral("patina"), GlassMaterials::patinaParameters);
    m_mineralTints = profile.value(QStringLiteral("shaderProfiles")).toObject().value(QStringLiteral("mineralTints")).toObject();
    m_flecks = profile.value(QStringLiteral("shaderProfiles")).toObject().value(QStringLiteral("flecks")).toObject();
    m_shaderSelector->setCurrentIndex(std::max(0, m_shaderSelector->findData(profile.value(GlassMaterials::shaderKey).toString())));
    m_shownShader = m_shaderSelector->currentData().toString();
    showFleckSettings(m_shaderSelector->currentIndex());
    m_mineralTint->setValue(100 * GlassMaterials::mineralTintLightness(m_mineralTints, m_shaderSelector->currentData().toString()));
    m_loading = false;
}

void LiquidGlassEffectConfig::load()
{
    m_loading = true;
    KCModule::load();
    const KConfigGroup group(BlurConfig::self()->config(), QStringLiteral("Effect-liquidglass"));
    const int index = ui.kcfg_MaterialPreset->currentIndex();
    const auto current = GlassMaterials::readUnified(group, presetAt(index));
    m_perMaterial = current.value(QStringLiteral("materials")).toObject();
    showProfile(current);
    m_loading = true;
    m_matchScheme->setChecked(group.readEntry("MatchColorScheme", true));
    loadAutoUpdate();
    m_loading = false;
    setNeedsSave(false);
}

static const QString updateTimer = QStringLiteral("mineralgl-update.timer");

static QString systemctlUser(const QStringList &arguments, int *exitCode)
{
    QProcess process;
    process.start(QStringLiteral("systemctl"), QStringList{QStringLiteral("--user")} + arguments);
    const bool finished = process.waitForFinished(15000);
    *exitCode = finished && process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
    return QString::fromUtf8(process.readAllStandardOutput() + process.readAllStandardError()).trimmed();
}

// The installer always writes the timer and leaves it off; this checkbox is the switch. Without the timer (built
// and installed by hand) there is nothing to switch, and the checkbox says so.
void LiquidGlassEffectConfig::loadAutoUpdate()
{
    auto units = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (units.isEmpty()) units = QDir::homePath() + QStringLiteral("/.config");
    const bool installed = QFile::exists(units + QStringLiteral("/systemd/user/") + updateTimer)
        && !QStandardPaths::findExecutable(QStringLiteral("systemctl")).isEmpty();
    int code = 0;
    m_autoUpdateEnabled = installed && systemctlUser({QStringLiteral("is-enabled"), updateTimer}, &code) == QStringLiteral("enabled");
    m_autoUpdate->setEnabled(installed);
    m_autoUpdate->setChecked(m_autoUpdateEnabled);
    m_autoUpdate->setToolTip(installed
        ? i18n("Check once a day for a new version of Mineral Glass. A new version is built in the background and then installed after you enter your password; it takes effect at your next login. Updates come from the main branch of the Mineral Glass repository. Off by default.")
        : i18n("Automatic updates are available when Mineral Glass is installed with its installer (install.sh). This copy was installed another way."));
}

bool LiquidGlassEffectConfig::applyAutoUpdate(QString *error)
{
    if (!m_autoUpdate->isEnabled() || m_autoUpdate->isChecked() == m_autoUpdateEnabled) return true;
    const bool on = m_autoUpdate->isChecked();
    int code = 0;
    const auto output = systemctlUser({on ? QStringLiteral("enable") : QStringLiteral("disable"), QStringLiteral("--now"), updateTimer}, &code);
    if (code != 0) {
        *error = (on ? i18n("Could not turn on automatic updates: %1", output) : i18n("Could not turn off automatic updates: %1", output));
        return false;
    }
    m_autoUpdateEnabled = on;
    return true;
}

// Reset to Default restores the selected material only. The other materials
// keep their tuning, and the settings that are not part of a material (window
// rules, corner radii, calibration multipliers) are left alone.
void LiquidGlassEffectConfig::defaults()
{
    const int model = m_shaderSelector->currentIndex();
    const auto key = m_shaderSelector->currentData().toString();
    const auto values = GlassMaterials::factoryValues(presetAt(ui.kcfg_MaterialPreset->currentIndex()));
    auto next = profile();
    next[QStringLiteral("values")] = values;
    next[QStringLiteral("geometry")] = GlassMaterials::geometryFrom({}, values);
    auto profiles = next.value(QStringLiteral("shaderProfiles")).toObject();
    for (const auto &family : familiesFor(model)) profiles.remove(family);
    for (const auto &perShader : {QStringLiteral("mineralTints"), QStringLiteral("flecks")}) {
        auto entries = profiles.value(perShader).toObject();
        entries.remove(key);
        profiles[perShader] = entries;
    }
    next[QStringLiteral("shaderProfiles")] = profiles;
    m_perMaterial.remove(key);
    showProfile(next);
    setNeedsSave(true);
}

static bool backupMigratingMaterial(const KConfigGroup &group)
{
    auto state = qEnvironmentVariable("XDG_STATE_HOME");
    if (state.isEmpty()) state = QDir::homePath() + QStringLiteral("/.local/state");
    const QDir directory(state + QStringLiteral("/mineralgl"));
    const auto backup = directory.filePath(QStringLiteral("pre-unified-material.json"));
    if (QFile::exists(backup)) {
        QFile old(backup);
        return old.open(QIODevice::ReadOnly) && QJsonDocument::fromJson(old.readAll()).isObject();
    }
    if (!directory.mkpath(QStringLiteral("."))) return false;
    QJsonObject entries;
    const auto settings = group.entryMap();
    for (auto it = settings.cbegin(); it != settings.cend(); ++it) entries[it.key()] = it.value();
    QSaveFile file(backup);
    const auto bytes = QJsonDocument(entries).toJson(QJsonDocument::Indented);
    if (!file.open(QIODevice::WriteOnly)) return false;
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return file.write(bytes) == bytes.size() && file.commit();
}

void LiquidGlassEffectConfig::save()
{
    auto *error = widget()->findChild<QLabel *>(QStringLiteral("applyError"));
    error->hide();
    const auto fail = [this, error](const QString &message) {
        error->setText(message);
        error->show();
        setNeedsSave(true);
    };
    auto *config = BlurConfig::self()->config();
    auto group = config->group(QStringLiteral("Effect-liquidglass"));
    if (group.isImmutable() || group.isEntryImmutable(GlassMaterials::unifiedKey) || !config->isConfigWritable(false)) {
        fail(i18n("Could not write the shared material to KWin’s configuration."));
        return;
    }
    const bool migrating = GlassMaterials::storedMaterial(group).isEmpty();
    if (migrating && (group.hasKey(GlassMaterials::unifiedKey) || !backupMigratingMaterial(group))) {
        fail(i18n("Could not safely migrate the saved glass settings. No material changes were applied."));
        return;
    }
    const auto current = profile();
    // KConfigSkeleton removes entries equal to schema defaults. Retain the
    // selection explicitly, using stable IDs rather than combo-box positions.
    group.writeEntry("MaterialPreset", ui.kcfg_MaterialPreset->presetValue());
    group.writeEntry(GlassMaterials::unifiedKey, QJsonDocument(current).toJson(QJsonDocument::Compact));
    group.writeEntry("MatchColorScheme", m_matchScheme->isChecked());
    if (migrating) {
        for (const auto *key : {"ComponentMaterials", "ComponentMaterialProfiles", "GlobalMaterialProfile"})
            group.deleteEntry(key);
        for (const auto &key : GlassMaterials::factoryValues(presetAt(0)).keys())
            if (key != QStringLiteral("BlurDecorations")) group.deleteEntry(key);
    }
    if (!group.sync()) {
        config->markAsClean();
        config->reparseConfiguration();
        fail(i18n("Could not write the shared material to KWin’s configuration."));
        return;
    }
    KCModule::save();
    QDBusConnection::sessionBus().send(QDBusMessage::createSignal(QStringLiteral("/org/mineralgl/Settings"),
        QStringLiteral("org.mineralgl.Settings"), QStringLiteral("changed")));

    OrgKdeKwinEffectsInterface interface(QStringLiteral("org.kde.KWin"), QStringLiteral("/Effects"), QDBusConnection::sessionBus());

    // An XWayland settings window still controls the Wayland compositor.
    for (const QString &effect : {QStringLiteral("liquidglass"), QStringLiteral("liquidglass_x11")}) {
        auto loaded = interface.isEffectLoaded(effect);
        loaded.waitForFinished();
        if (!loaded.isError() && loaded.value()) interface.reconfigureEffect(effect);
    }
    if (m_matchScheme->isChecked()) matchColorScheme(m_shaderSelector->currentIndex());
    QString updateError;
    if (!applyAutoUpdate(&updateError)) fail(updateError);
}

// Text on panels and in applications belongs to the color scheme, not to the
// glass. Runs only on Apply, so nothing changes the scheme behind the user.
void LiquidGlassEffectConfig::matchColorScheme(int model)
{
    const int lightness = GlassMaterials::materialLightness(model);
    if (lightness < 0) return;
    const bool light = lightness == 1;
    const bool isLight = qApp->palette().color(QPalette::Window).lightnessF() >= .5;
    if (light == isLight) return;
    // Remember the scheme being left, so returning to this polarity later
    // restores the user's own choice (for example a custom dark scheme).
    auto group = BlurConfig::self()->config()->group(QStringLiteral("Effect-liquidglass"));
    const QString current = KSharedConfig::openConfig(QStringLiteral("kdeglobals"))
        ->group(QStringLiteral("General")).readEntry("ColorScheme", QString());
    if (!current.isEmpty()) group.writeEntry(isLight ? "SchemeBeforeDark" : "SchemeBeforeLight", current);
    group.sync();
    const QString remembered = group.readEntry(light ? "SchemeBeforeDark" : "SchemeBeforeLight", QString());
    const QString target = light ? QStringLiteral("light") : QStringLiteral("dark");
    const QString apply = QStandardPaths::findExecutable(QStringLiteral("plasma-apply-colorscheme"));
    // The Tahoe shell's switcher also moves Kvantum, GTK and the Plasma theme.
    QString switcher = QStandardPaths::findExecutable(QStringLiteral("mac-tahoe-theme-switch"),
        {QDir::homePath() + QStringLiteral("/.local/bin")});
    if (switcher.isEmpty()) switcher = QStandardPaths::findExecutable(QStringLiteral("mac-tahoe-theme-switch"));
    const QString scheme = !remembered.isEmpty() ? remembered
        : switcher.isEmpty() ? (light ? QStringLiteral("BreezeLight") : QStringLiteral("BreezeDark")) : QString();
    // Run in order: the switcher first, then the remembered scheme on top.
    // Arguments are passed as positional parameters, never spliced into the script.
    QProcess::startDetached(QStringLiteral("/bin/sh"), {QStringLiteral("-c"),
        QStringLiteral("[ -n \"$1\" ] && \"$1\" \"$2\"; [ -n \"$3\" ] && [ -n \"$4\" ] && \"$3\" \"$4\"; true"),
        QStringLiteral("mineralgl-scheme"), switcher, target, apply, scheme});
}

} // namespace KWin

#include "config.moc"
#include "moc_config.cpp"
