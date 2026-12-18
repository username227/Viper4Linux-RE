// Run only with VIPER_MOCK_TEST_IPC; never attach to live user audio.
#define main viper_output_state_entry
#include "../src/viper-output-state.cpp"
#undef main
#include <cassert>
#include <QCoreApplication>
#include <QSettings>
#include <QTemporaryDir>
#include <QFile>
#include <iostream>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    viperbass::Mapping server;
    assert(server.create_server());
    auto* c = server.get();
    QSettings settings("ViPERforLinux", "ViPERClean");
    QTemporaryDir profileDirectory;
    assert(profileDirectory.isValid());
    const QString ddc = profileDirectory.path() + "/device.vdc";
    const QString ir = profileDirectory.path() + "/device.irs";
    for (const auto& path : {ddc, ir}) {
        QFile file(path);
        assert(file.open(QIODevice::WriteOnly));
        assert(file.write("test profile") > 0);
    }
    c->bass_mode.store(2);
    c->limiter_left_gain_db100.store(125);
    c->limiter_right_gain_db100.store(-250);
    c->strength_centi.store(475);
    // Exact native units deliberately differ from legacy slider steps.
    c->clarity_gain_milli.store(2675);
    c->spectrum_frequency_hz.store(8024);
    c->spectrum_exciter_milli.store(2345);
    c->diff_lp_hz.store(4267);
    c->field_depth.store(550);
    c->eq_band_count.store(15);
    c->eq_levels_hundredths[0].store(-145);
    c->deq_bands[2].gain_hundredths.store(350);
    c->mb_bands[2].threshold_db.store(-27);
    c->imager_high_crossover_hz.store(5500);
    c->tube_model.store(2);
    c->tube_drive_percent.store(73);
    c->analogx_mode.store(2);
    c->crossfeed_preset.store(2);
    c->fet_threshold_db.store(-27);
    c->mb_band_count.store(5);
    c->mb_crossovers_hz[0].store(350);
    c->deq_band_count.store(4);
    c->deq_bands[2].filter_type.store(2);
    c->headphone_enabled.store(1);
    c->headphone_quality.store(4);
    c->speaker_enabled.store(0);
    settings.setValue("ddc_profile", ddc);
    settings.setValue("convolver_kernel", ir);
    settings.setValue("eq/selected_preset", "builtin:Acoustic");
    settings.sync();
    const auto saved = captureState(*c, settings);
    assert(validateState(saved));
    assert(saved.value("values").toObject().value("bass_mode").toInt() == 2);
    assert(saved.value("eq_levels").toArray()[0].toInt() == -145);
    assert(saved.value("ui").toObject().value("eq_selected_preset").toString() == "builtin:Acoustic");
    assert(saved.value("deq_bands").toArray()[2].toObject().value("gain_hundredths").toInt() == 350);
    // All four legacy EQ layouts retain the same native 31-slot array.
    for (const int bands : {10, 15, 25, 31}) {
        c->eq_band_count.store(bands);
        const auto variant = captureState(*c, settings);
        assert(validateState(variant));
        assert(variant.value("values").toObject().value("eq_band_count").toInt() == bands);
        assert(variant.value("eq_levels").toArray().size() == 31);
        assert(variant.value("ui").toObject().value("eq_selected_preset").toString() ==
               "builtin:Acoustic");
    }
    c->eq_band_count.store(15);

    c->bass_mode.store(0);
    c->limiter_left_gain_db100.store(0);
    c->limiter_right_gain_db100.store(0);
    c->strength_centi.store(1000);
    c->eq_levels_hundredths[0].store(0);
    c->deq_bands[2].gain_hundredths.store(0);
    c->mb_bands[2].threshold_db.store(-18);
    c->imager_high_crossover_hz.store(4000);
    c->tube_model.store(0);
    c->tube_drive_percent.store(50);
    c->analogx_mode.store(0);
    c->crossfeed_preset.store(0);
    c->fet_threshold_db.store(-18);
    c->mb_band_count.store(3);
    c->mb_crossovers_hz[0].store(200);
    c->deq_band_count.store(3);
    c->deq_bands[2].filter_type.store(0);
    c->headphone_enabled.store(0);
    c->headphone_quality.store(1);
    c->speaker_enabled.store(1);
    settings.setValue("ddc_profile", "");
    settings.setValue("convolver_kernel", "");
    settings.sync();
    const auto oldEqSerial = c->eq_request_serial.load();
    const auto oldMbSerial = c->mb_request_serial.load();
    const auto oldDeqSerial = c->deq_request_serial.load();
    const auto oldTubeSerial = c->tube_request_serial.load();
    const auto oldAnalogSerial = c->analogx_request_serial.load();
    const auto oldCrossfeedSerial = c->crossfeed_request_serial.load();
    const auto oldFetSerial = c->fet_request_serial.load();
    const auto oldImagerSerial = c->imager_request_serial.load();
    const auto oldDdcSerial = c->ddc_request_serial.load();
    const auto oldConvolverSerial = c->convolver_request_serial.load();
    const auto oldSpeakerSerial = c->speaker_request_serial.load();
    assert(restoreState(*c, saved, settings));
    assert(c->limiter_left_gain_db100.load() == 125 && c->limiter_right_gain_db100.load() == -250);
    assert(settings.value("limiter_left_gain_db100").toInt() == 125);
    assert(settings.value("limiter_right_gain_db100").toInt() == -250);
    assert(c->bass_mode.load() == 2);
    assert(c->strength_centi.load() == 475);
    assert(c->eq_levels_hundredths[0].load() == -145);
    assert(c->deq_bands[2].gain_hundredths.load() == 350);
    assert(c->mb_bands[2].threshold_db.load() == -27);
    assert(c->imager_high_crossover_hz.load() == 5500);
    assert(c->eq_request_serial.load() > oldEqSerial);
    assert(c->mb_request_serial.load() > oldMbSerial);
    assert(c->deq_request_serial.load() > oldDeqSerial);
    assert(c->tube_request_serial.load() > oldTubeSerial);
    assert(c->analogx_request_serial.load() > oldAnalogSerial);
    assert(c->crossfeed_request_serial.load() > oldCrossfeedSerial);
    assert(c->fet_request_serial.load() > oldFetSerial);
    assert(c->imager_request_serial.load() > oldImagerSerial);
    assert(c->ddc_request_serial.load() > oldDdcSerial);
    assert(c->convolver_request_serial.load() > oldConvolverSerial);
    assert(c->speaker_request_serial.load() > oldSpeakerSerial);
    settings.sync();
    assert(settings.value("mb_x0_hz").toInt() == 350);
    assert(settings.value("eq_levels_15").toString().startsWith("-145,"));
    assert(settings.value("eq/selected_preset").toString() == "builtin:Acoustic");
    assert(settings.value("precision/strength_centi").toInt() == 475);
    // Exact/coarse pairs must match historical QSettings projections.
    assert(settings.value("clarity_gain_tenths").toInt() == 26);
    assert(settings.value("precision/clarity_gain_milli").toInt() == 2675);
    assert(settings.value("spectrum_frequency_hundreds").toInt() == 80);
    assert(settings.value("precision/spectrum_frequency_hz").toInt() == 8024);
    assert(settings.value("spectrum_exciter_tenths").toInt() == 23);
    assert(settings.value("precision/spectrum_exciter_milli").toInt() == 2345);
    assert(settings.value("diff_lp_hundreds").toInt() == 42);
    assert(settings.value("precision/diff_lp_hz").toInt() == 4267);
    assert(settings.value("field_depth_step").toInt() == 8);
    assert(settings.value("precision/field_depth").toInt() == 550);
    assert(settings.value("precision/spectrum_frequency_hz").toInt() ==
           c->spectrum_frequency_hz.load());
    assert(settings.value("precision/field_depth").toInt() == c->field_depth.load());
    assert(c->tube_model.load() == 2 && c->tube_drive_percent.load() == 73);
    assert(c->analogx_mode.load() == 2 && c->crossfeed_preset.load() == 2);
    assert(c->fet_threshold_db.load() == -27 && c->mb_band_count.load() == 5);
    assert(c->mb_crossovers_hz[0].load() == 350);
    assert(c->deq_band_count.load() == 4 && c->deq_bands[2].filter_type.load() == 2);
    assert(c->headphone_enabled.load() == 1 && c->headphone_quality.load() == 4);
    assert(c->speaker_enabled.load() == 0);
    assert(settings.value("ddc_profile").toString() == ddc);
    assert(settings.value("convolver_kernel").toString() == ir);

    // Both prior versions lack the two new channel gains; migration must
    // restore unity rather than reuse gains from another physical output.
    for (int version : {26, 27}) {
        auto old = saved;
        auto oldValues = old.value("values").toObject();
        oldValues.remove("limiter_left_gain_db100");
        oldValues.remove("limiter_right_gain_db100");
        old.insert("values", oldValues);
        old.insert("control_version", version);
        assert(validateState(old));
        c->limiter_left_gain_db100.store(125);
        c->limiter_right_gain_db100.store(-250);
        c->bass_mode.store(0);
        c->eq_levels_hundredths[0].store(0);
        c->deq_bands[2].gain_hundredths.store(0);
        assert(restoreState(*c, old, settings));
        assert(c->limiter_left_gain_db100.load() == 0 && c->limiter_right_gain_db100.load() == 0);
        assert(settings.value("limiter_left_gain_db100").toInt() == 0);
        assert(settings.value("limiter_right_gain_db100").toInt() == 0);
        assert(c->bass_mode.load() == 2);
        assert(c->eq_levels_hundredths[0].load() == -145);
        assert(c->deq_bands[2].gain_hundredths.load() == 350);
    }
    assert(captureState(*c, settings).value("control_version").toInt() == 28);

    // Old saved outputs must still restore safely, defaulting to Custom.
    auto legacy = saved;
    auto legacyUi = legacy.value("ui").toObject();
    legacyUi.remove("eq_selected_preset");
    legacy.insert("ui", legacyUi);
    assert(validateState(legacy));
    assert(restoreState(*c, legacy, settings));
    settings.sync();
    assert(settings.value("eq/selected_preset").toString() == "custom");

    // Invalid snapshots are rejected before touching any DSP controls.
    // Compare the complete native snapshot and persisted key inventory.
    c->bass_mode.store(1);
    const auto beforeRejectedRestore = captureState(*c, settings);
    const QStringList keysBeforeRejectedRestore = settings.allKeys();
    const auto rejectWithoutMutation = [&](const QJsonObject& candidate) {
        assert(!restoreState(*c, candidate, settings));
        settings.sync();
        assert(captureState(*c, settings) == beforeRejectedRestore);
        assert(settings.allKeys() == keysBeforeRejectedRestore);
    };
    auto invalid = saved;
    invalid.insert("control_version", 25);
    c->bass_mode.store(1);
    rejectWithoutMutation(invalid);
    assert(c->bass_mode.load() == 1);
    invalid = saved;
    invalid.insert("control_version", 29);  // Future incompatible IPC version
    rejectWithoutMutation(invalid);
    assert(c->bass_mode.load() == 1);
    invalid = saved;
    invalid.insert("control_version", "26"); // String spoof of compatible number
    rejectWithoutMutation(invalid);
    assert(c->bass_mode.load() == 1);
    invalid = saved;
    auto values = invalid.value("values").toObject();
    values.insert("limiter_output_percent", 50000);
    invalid.insert("values", values);
    rejectWithoutMutation(invalid);
    invalid = saved;
    values = invalid.value("values").toObject();
    values.insert("limiter_left_gain_db100", 603);
    invalid.insert("values", values);
    rejectWithoutMutation(invalid);
    invalid = saved;
    values = invalid.value("values").toObject();
    values.remove("limiter_right_gain_db100");
    invalid.insert("values", values);
    rejectWithoutMutation(invalid);
    assert(c->bass_mode.load() == 1);
    invalid = saved;
    auto invalidUi = invalid.value("ui").toObject();
    invalidUi.insert("eq_selected_preset", "invalid label");
    invalid.insert("ui", invalidUi);
    rejectWithoutMutation(invalid);
    assert(c->bass_mode.load() == 1);
    invalid = saved;
    auto paths = invalid.value("files").toObject();
    paths.insert("convolver_kernel", "/does/not/exist.irs");
    invalid.insert("files", paths);
    rejectWithoutMutation(invalid);
    invalid = saved;
    paths = invalid.value("files").toObject();
    paths.insert("ddc_profile", "/does/not/exist.vdc");
    invalid.insert("files", paths);
    rejectWithoutMutation(invalid);
    invalid = saved;
    invalid.remove("eq_levels");
    rejectWithoutMutation(invalid);
    invalid = saved;
    invalidUi = invalid.value("ui").toObject();
    invalidUi.insert("unrecognized_field", true);
    invalid.insert("ui", invalidUi);
    rejectWithoutMutation(invalid);

    server.stop_server();
    std::cout << "PASS: native output snapshots migrate IPC v26/v27 under v28, reject unknown versions, "
                 "include EQ labels, DEQ, compressors, "
                 "native rebuild triggers and IRS/DDC reloads, "
                 "full restored IPC and invalid-state rejection\n";
}
