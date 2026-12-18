// Output tab widget construction. Persistence, backend publishing, control
// connections and independently collapsible card wrappers stay in ViperWindow.
#pragma once
#include "widgets/safe-combo-box.h"
#include "widgets/effect-widgets.h"
#include "viper-channel-gain.h"
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QPushButton>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QWidget>

namespace viper_panels {

template<typename Slider>
struct OutputPanels {
    QGroupBox* limiterGroup{};
    QGroupBox* agcGroup{};
    QGroupBox* lufsGroup{};
    EffectSwitch* limiter_indicator{};
    Slider limiter_threshold{};
    Slider limiter_gain{};
    Slider limiter_pan{};
    Slider limiter_left_gain{}, limiter_right_gain{};
    QDoubleSpinBox* limiter_left_db{};
    QDoubleSpinBox* limiter_right_db{};
    EffectSwitch* agc_enabled{};
    Slider agc_strength{};
    Slider agc_max_gain{};
    Slider agc_threshold{};
    EffectSwitch* lufs_enabled{};
    Slider lufs_target{};
    Slider lufs_gain{};
    QComboBox* lufs_speed{};
    QLabel* output_warning{};
};

template<typename AddSlider>
auto createOutputPanels(QWidget* parent, AddSlider addSlider) {
    using Slider = decltype(addSlider(static_cast<QFormLayout*>(nullptr), "", 0, 0));
    OutputPanels<Slider> out;

    // The native limiter is mandatory while Master is ON. Its indicator is
    // fixed ON, but Master OFF bypasses the entire ViPER processing stage.
    auto* limiter_group = new QGroupBox("Master Limiter", parent);
    auto* limiter_form = new QFormLayout(limiter_group);
    out.limiter_indicator = new EffectSwitch(limiter_group);
    out.limiter_indicator->setChecked(true);
    out.limiter_indicator->setEnabled(false);
    out.limiter_indicator->setToolTip("The Master Limiter is always active while ViPER Master is ON. Master OFF bypasses the limiter, output gain, balance and independent channel gains.");
    limiter_form->addRow("Limiter active with Master ON", out.limiter_indicator);
    out.limiter_threshold = addSlider(limiter_form, "Peak threshold", 300, 1000); // thousandths
    out.limiter_threshold.slider->setToolTip("Linear peak threshold, -10.46 to 0 dBFS; default -6.02 dBFS.");
    out.limiter_gain = addSlider(limiter_form, "Output gain", 1, 200); // percent
    out.limiter_gain.slider->setToolTip("Final output gain, 1–200%. Raising gain can cause more limiting.");
    out.limiter_pan = addSlider(limiter_form, "Channel balance", -100, 100);
    out.limiter_pan.slider->setToolTip("-100 left; 0 center; +100 right. Attenuates the opposite channel.");
    auto* correction = new QWidget(limiter_group);
    auto* gainPair = new QHBoxLayout(correction);
    gainPair->setContentsMargins(0, 0, 0, 0);
    gainPair->setSpacing(16);
    const auto addChannel = [&](const char* name, Slider& row, QDoubleSpinBox*& db) {
        auto* column = new QWidget(correction);
        auto* form = new QFormLayout(column);
        form->setContentsMargins(0, 0, 0, 0);
        row = addSlider(form, name, viper_channel_gain::sliderMinimum, viper_channel_gain::sliderMaximum);
        row.slider->setValue(viper_channel_gain::sliderUnity);
        row.slider->setSingleStep(1000); // 1 percentage point per key/wheel step
        row.slider->setPageStep(10000);
        row.slider->setToolTip("Independent output gain before the limiter, 1–200%. 100% (0 dB) is unity. Boosting may cause more limiting.");
        row.slider->setAccessibleName(QString::fromUtf8(name));
        db = new QDoubleSpinBox(column);
        db->setDecimals(2);
        db->setRange(-40.0, 6.02);
        db->setSingleStep(0.1);
        db->setSuffix(" dB");
        db->setKeyboardTracking(false);
        db->setAccessibleName(QString::fromUtf8(name) + " (dB)");
        db->setToolTip("Enter gain from -40.00 to +6.02 dB in 0.01 dB increments; 0 dB is unity.");
        auto* reset = new QPushButton("Reset", column);
        reset->setToolTip("Reset this channel to unity gain (0 dB).");
        auto* editRow = new QHBoxLayout();
        editRow->addWidget(db, 1);
        editRow->addWidget(reset);
        form->addRow(editRow);
        QObject::connect(db, &QDoubleSpinBox::valueChanged, row.slider, [slider = row.slider](double value) {
            slider->setValue(viper_channel_gain::toSlider(static_cast<int>(std::lround(value * 100.0))));
        });
        QObject::connect(reset, &QPushButton::clicked, row.slider, [slider = row.slider] {
            slider->setValue(viper_channel_gain::sliderUnity);
        });
        gainPair->addWidget(column, 1);
    };
    addChannel("Left gain", out.limiter_left_gain, out.limiter_left_db);
    addChannel("Right gain", out.limiter_right_gain, out.limiter_right_db);
    limiter_form->addRow(correction);
    out.limiterGroup = limiter_group;

    auto* agc_group = new QGroupBox("Playback Gain Control (AGC)", parent);
    auto* agc_form = new QFormLayout(agc_group);
    out.agc_enabled = new EffectSwitch(agc_group);
    agc_form->addRow("Automatic gain control", out.agc_enabled);
    out.agc_strength = addSlider(agc_form, "Strength", 50, 300);
    out.agc_max_gain = addSlider(agc_form, "Maximum gain", 100, 1000);
    out.agc_threshold = addSlider(agc_form, "Output threshold", 300, 1000);
    out.agcGroup = agc_group;

    auto* lufs_group = new QGroupBox("LUFS Targeting", parent);
    auto* lufs_form = new QFormLayout(lufs_group);
    out.lufs_enabled = new EffectSwitch(lufs_group);
    lufs_form->addRow("Automatic loudness targeting", out.lufs_enabled);
    out.lufs_target = addSlider(lufs_form, "Target loudness", -240, -80);
    out.lufs_gain = addSlider(lufs_form, "Maximum gain adjustment", 0, 120);
    out.lufs_speed = new SafeComboBox(lufs_group);
    out.lufs_speed->addItems({"Slow", "Normal", "Fast"});
    lufs_form->addRow("Response speed", out.lufs_speed);
    out.lufsGroup = lufs_group;

    out.output_warning = new QLabel("AGC and LUFS are both enabled. Their gain adjustments may interact; test carefully.", parent);
    out.output_warning->setWordWrap(true);
    out.output_warning->setProperty("viperWarningText", true);
    out.output_warning->setStyleSheet("color: #b36c20; font-weight: 600;");
    return out;
}
} // namespace viper_panels
