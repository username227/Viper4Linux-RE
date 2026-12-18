#include "viper-control.h"
#include "viper-cli-report.h"
#include "viper-backend-state.h"
#include "viper-cli-settings.h"
#include "viper-cli-eq.h"
#include "viper-eq-storage.h"
#include "viper-cli-files.h"
#include "viper-cli-batch.h"
#include "viper-cli-presets.h"
#include "viper-cli-worker-ack.h"
#ifndef VIPER_MOCK_TEST_IPC
#include "viper-lifecycle.h"
#endif
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <QFileInfo>
#include <QCoreApplication>
#include <iostream>
#include <iomanip>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
void usage(std::ostream& out = std::cerr) {
    out << "Usage: v4l-cli [GLOBAL] [--EFFECT OPTION...] ...\n"
           "       v4l-cli --preset [ACTION [NAME ...]]\n\n"
           "Global commands:\n"
           "  --on                  Enable master DSP processing\n"
           "  --off                 Bypass master DSP processing\n"
           "  --status              Inspect live DSP status (optional effect, --full)\n"
           "  --preset              Manage named effect presets (try --preset --help)\n"
           "  --reset-effects       Restore every DSP setting to GUI defaults\n"
           "  --quit-gui            Close GUI; keep ViPER backend running\n"
           "  --quit-all            Close GUI and stop ViPER backend\n"
           "  --restart-backend     Restart ViPER backend and Audio Output monitor\n"
           "  --help                Show this help\n\n"
           "Effect selectors (alphabetical):\n";
    for (const auto& entry : viperbass::cli_scope::effects)
        out << "  --" << entry.name << "    " << entry.title << '\n';
    out << "\nEach selector applies to the following options until the next selector.\n"
           "  v4l-cli --on --bass on gain=3 --headphone on level=2\n\n"
           "Use v4l-cli --[EFFECT] --help for effect-specific operation.\n"
           "Use man v4l-cli for complete details\n";
}
void usagePreset(std::ostream& out = std::cout) {
    out << "Usage: v4l-cli --preset [list]\n"
           "       v4l-cli --preset --help\n"
           "       v4l-cli --preset save NAME\n"
           "       v4l-cli --preset overwrite NAME\n"
           "       v4l-cli --preset load NAME\n"
           "       v4l-cli --preset rename OLD NEW\n"
           "       v4l-cli --preset delete NAME\n\n"
           "Complete named effect presets are shared with the GUI.\n"
           "Quote names containing spaces (e.g. --preset save \"My Sound\").\n"
           "Use --preset help as an alias for --preset --help.\n"
           "Save refuses duplicates; overwrite must be explicit.\n"
           "Use --reset-effects separately to reset DSP defaults.\n";
}
void usageStatus(std::ostream& out = std::cout) {
    out << "Usage: v4l-cli --status [EFFECT] [--full]\n"
           "       v4l-cli --status --full\n"
           "       v4l-cli --bass status [--full]\n\n"
           "Without an effect, prints the full DSP status report.\n"
           "EFFECT may be any effect selector name without the -- prefix.\n"
           "--full includes extended detail where available.\n"
           "Status is read-only; it never modifies DSP controls or saved settings.\n"
           "The backend control channel must be active for effect-specific values.\n";
}
void usageEffect(const viperbass::cli_scope::EffectName& effect,
                 std::ostream& out = std::cout) {
    const std::string name = effect.name;
    const std::string actions = name == "limiter" ? "" :
        name == "bass" ? " [on|off|toggle]" :
        name == "eq" ? " [on|off|presets]" : " [on|off]";
    out << effect.title << "\nUsage: v4l-cli --" << name
        << actions << " [OPTION=VALUE ...] [status [--full]]\n"
           "       v4l-cli --" << name << " --help\n\nOptions:\n";
    if (name != "limiter")
        out << "  on, off                         Enable or disable this effect\n";
    if (name == "bass")
        out << "  toggle                          Toggle Bass on/off\n";
    if (name == "eq")
        out << "  presets                         List available EQ presets\n";
    if (name == "deq")
        out << "  spread                          Spread active band frequencies (preserve other fields)\n";
    for (const auto& spec : viperbass::cli_batch::specs) {
        const std::string command = spec.command;
        const std::string prefix = name + "-";
        if (command.compare(0, prefix.size(), prefix) != 0) continue;
        const std::string option = command.substr(prefix.size());
        std::string argument;
        if (spec.kind == viperbass::cli_batch::Kind::EqLevel)
            argument = "level=BAND:DB";
        else if (spec.kind == viperbass::cli_batch::Kind::DeqBand ||
                 spec.kind == viperbass::cli_batch::Kind::MbBand)
            argument = "band=INDEX:FIELD:VALUE";
        else if (spec.kind == viperbass::cli_batch::Kind::MbCrossover)
            argument = "crossover=INDEX:HZ";
        else if (spec.kind == viperbass::cli_batch::Kind::DeqBands)
            argument = "bands=1..10";
        else if (spec.kind == viperbass::cli_batch::Kind::Name)
            argument = (name == "ddc" || name == "convolver")
                ? option + (option == "import" ? "=PATH" : "=PATH|none")
                : option + "=NAME";
        else if (spec.kind == viperbass::cli_batch::Kind::EqBands)
            argument = "bands=10|15|25|31";
        else if (spec.kind == viperbass::cli_batch::Kind::MbBands)
            argument = "bands=3|5";
        else if (command == "field-depth")
            argument = "depth=0|200..950";
        else if (command == "limiter-threshold")
            argument = "threshold=-10.5..0|0.3..1";
        else {
            std::ostringstream range;
            range << option << '=' << spec.min << ".." << spec.max;
            if (spec.kind == viperbass::cli_batch::Kind::Whole)
                range << " (whole)";
            argument = range.str();
        }
        out << "  " << std::left << std::setw(32) << argument << "  "
            << spec.description << '\n';
    }
    out << "  status [--full]                 Inspect only this effect (read-only)\n";
    if (const char* note = viperbass::cli_scope::effectNote(name))
        out << "\n" << note << '\n';
    out << "\nUse option=value without spaces. No standalone numerical arguments.\n"
           "All options are validated before any edits are made.\n";
}

float number(const char* value, float lower, float upper) {
    std::size_t parsed = 0;
    const float result = std::stof(value, &parsed);
    if (value[parsed] || !std::isfinite(result) || result < lower || result > upper)
        throw std::invalid_argument("Value outside permitted range");
    return result;
}
int whole(const char* value, int lo, int hi) {
    const auto n = number(value, static_cast<float>(lo), static_cast<float>(hi));
    if (std::trunc(n) != n) throw std::invalid_argument("Expected a whole number");
    return static_cast<int>(n);
}
void workerToggle(std::atomic<std::int32_t>& effect,
                  std::atomic<std::uint32_t>& serial, int value) {
    // Rebuilds/reset filters on the backend's non-RT worker, not the audio callback.
    if (effect.exchange(value, std::memory_order_relaxed) != value)
        serial.fetch_add(1, std::memory_order_release);
}
void workerValue(std::atomic<std::int32_t>& parameter,
                 std::atomic<std::uint32_t>& serial, int value) {
    if (parameter.exchange(value, std::memory_order_relaxed) != value)
        serial.fetch_add(1, std::memory_order_release);
}
// All native worker effects must acknowledge before a CLI edit reports success.
#ifdef VIPER_MOCK_TEST_IPC
std::chrono::steady_clock::duration workerAckTimeout = std::chrono::seconds(10);
#else
constexpr auto workerAckTimeout = std::chrono::seconds(10);
#endif
void show(viperbass::Controls& c, const std::string& command = "status",
          const char* bandText = nullptr, bool expanded = false,
          const std::string& selectedEffect = {}) {
    const int band = command == "eq-level" && bandText ? std::atoi(bandText) : -1;
    viperbass::cli_report::FullDetails info;
    if (expanded) {
        QSettings settings("ViPERforLinux", "ViPERClean");
        settings.sync();
        info.selectedPreset = settings.value("eq/selected_preset", "custom").toString().toStdString();
        info.ddcProfile = settings.value("ddc_profile").toString().toStdString();
        info.convolverKernel = settings.value("convolver_kernel").toString().toStdString();
    }
    viperbass::printCliReport(std::cout, c, command, band, expanded, info, selectedEffect);
}
struct EffectSummary {
    std::string name;
    bool requestedStatus = false;
    bool expanded = false;
    bool changedPreset = false;
    std::vector<int> editedBands;
};

// Collect report requests while executing in order. Output is read from
// shared memory once, after all commands have succeeded, so no intermediate
// settings are ever presented as the final configuration.
struct BatchSummary {
    std::vector<EffectSummary> effects;
    bool globalStatus = false;
    bool globalExpanded = false;
    bool listPresets = false;

    EffectSummary& effect(const std::string& name) {
        for (auto& entry : effects)
            if (entry.name == name) return entry;
        effects.emplace_back();
        effects.back().name = name;
        return effects.back();
    }

    void collect(const viperbass::cli_batch::Command& command) {
        const auto& args = command.args;
        const std::string& name = args[0];
        if (name == "eq-presets") {
            listPresets = true;
            return;
        }
        if (name == "status") {
            const bool expanded =
                std::find(args.begin(), args.end(), "--full") != args.end();
            if (args.size() > 1 && viperbass::cli_scope::findEffect(args[1])) {
                auto& entry = effect(args[1]);
                entry.requestedStatus = true;
                entry.expanded = entry.expanded || expanded;
            } else {
                globalStatus = true;
                globalExpanded = globalExpanded || expanded;
            }
            return;
        }
        if (name == "on" || name == "off" ||
            name == "all-on" || name == "all-off") {
            (void)effect("master");
            return;
        }
        const auto dash = name.find('-');
        if (dash == std::string::npos)
            return; // Preflight already rejects unknown commands.
        auto& entry = effect(name.substr(0, dash));
        if (name == "eq-preset") entry.changedPreset = true;
        // Edits before a layout change or preset replacement belong to an
        // earlier curve; never describe them as edits to the final layout.
        if (name == "eq-bands" || name == "eq-preset")
            entry.editedBands.clear();
        if (name == "eq-level") {
            const int band = std::stoi(args[1]); // Validated by preflight.
            if (std::find(entry.editedBands.begin(), entry.editedBands.end(), band)
                == entry.editedBands.end())
                entry.editedBands.push_back(band);
        }
    }

    void print(viperbass::Controls* controls) const {
        if (controls) {
            auto& c = *controls;
            if (globalStatus) {
                // A complete requested status supersedes overlapping effect
                // reports; --full is preserved even when requested earlier.
                show(c, "status", nullptr, globalExpanded);
            } else {
                for (const auto& entry : effects) {
                    if (entry.name == "master") {
                        show(c, "on");
                    } else if (entry.requestedStatus) {
                        show(c, "status", nullptr, entry.expanded, entry.name);
                    } else if (entry.name == "eq" &&
                               entry.editedBands.size() == 1) {
                        const std::string band =
                            std::to_string(entry.editedBands.front());
                        show(c, "eq-level", band.c_str());
                    } else {
                        show(c, entry.name + "-on");
                    }
                    // A regular EQ report shows only one selected band. When
                    // multiple bands were changed, confirm all of their final
                    // gains without printing an entire 15/25/31-band status.
                    if (entry.name == "eq" &&
                        entry.editedBands.size() > 1 && !entry.expanded) {
                        for (const int band : entry.editedBands) {
                            std::cout << "      Edited band " << band << ": "
                                      << c.eq_levels_hundredths[band - 1].load() / 100.0
                                      << " dB\n";
                        }
                    }
                    if (entry.changedPreset && !entry.expanded) {
                        QSettings settings("ViPERforLinux", "ViPERClean");
                        std::cout << "      Selected EQ preset: "
                                  << settings.value("eq/selected_preset")
                                         .toString().toStdString() << '\n';
                    }
                }
            }
        } else if (globalStatus) {
            const auto pid = viperbass::detected_backend_pid();
            if (pid > 0)
                std::cout << "ViPER backend: READY TO PROCESS AUDIO (PID "
                          << pid << ") | DSP control channel: not active yet\n";
        }
        if (listPresets) {
            QSettings settings("ViPERforLinux", "ViPERClean");
            viperbass::cli_eq::list(settings, std::cout);
        }
    }
};
}

int executeRootPreset(int argc, char** argv) {
    const std::string root(argv[1]);
    const bool reset = root == "--reset-effects";
    const bool preset = root == "--preset";
    const std::string action = reset ? "reset"
        : argc >= 3 ? std::string(argv[2]) : "list";
    const bool help = preset && action == "help";
    const bool list = preset && action == "list";
    const bool save = preset && action == "save";
    const bool overwrite = preset && action == "overwrite";
    const bool load = preset && action == "load";
    const bool rename = preset && action == "rename";
    const bool remove = preset && action == "delete";
    if ((!reset && !preset) ||
        (reset && argc != 2) ||
        (help && argc != 3) ||
        (list && argc != 2 && argc != 3) ||
        ((save || overwrite || load || remove) && argc != 4) ||
        (rename && argc != 5) ||
        (!reset && !help && !list && !save && !overwrite && !load && !rename && !remove)) {
        std::cerr << "Invalid preset operation. See v4l-cli --preset --help.\n";
        return 2;
    }
    if (help) {
        usagePreset();
        return 0; // Pure help: never inspect or write DSP/settings.
    }
    QSettings settings("ViPERforLinux", "ViPERClean");
    settings.sync();
    QString error;
    // Match the GUI's one-time import of older single-slot presets.
    if (!reset && !viper_presets::migrateLegacyPreset(settings, &error)) {
        std::cerr << "Preset migration: " << error.toStdString() << '\n';
        return 1;
    }
    if (list) {
        viperbass::cli_presets::list(std::cout);
        return 0; // Metadata operations never require a DSP backend.
    }
    if (rename || remove) {
        const bool ok = rename
            ? viperbass::cli_presets::rename(QString::fromUtf8(argv[3]),
                                            QString::fromUtf8(argv[4]), error)
            : viperbass::cli_presets::remove(QString::fromUtf8(argv[3]), error);
        if (!ok) {
            std::cerr << "Named preset: " << error.toStdString() << '\n';
            return 2;
        }
        std::cout << (rename ? "Renamed" : "Deleted") << " named effect preset.\n";
        return 0;
    }
    viperbass::cli_presets::Snapshot snapshot;
    if (load) {
        viper_presets::NamedPreset found;
        if (!viperbass::cli_presets::resolveByName(
                QString::fromUtf8(argv[3]), found, error) ||
            !viperbass::cli_presets::readPreset(found.path, snapshot, error)) {
            std::cerr << "Named preset: " << error.toStdString() << '\n';
            return 2; // Validate the entire file before modifying DSP state.
        }
    }
    viperbass::Mapping mapping;
    if (!mapping.attach()) {
        std::cerr << "A live ViPER DSP control channel is required for "
                  << (reset ? "effect reset" : "complete preset operations")
                  << ". Start the backend and retry.\n";
        return 1;
    }
    auto& c = *mapping.get();
    if (save || overwrite) {
        if (!viperbass::cli_presets::save(
                QString::fromUtf8(argv[3]), overwrite, settings, c, error)) {
            std::cerr << "Named preset: " << error.toStdString() << '\n';
            return 2;
        }
        std::cout << "Complete effect preset " << (overwrite ? "overwritten" : "saved")
                  << ": " << argv[3] << '\n';
        return 0; // Saving a snapshot never changes the live DSP.
    }
    if (reset) {
        snapshot = viperbass::cli_presets::capture(settings, c, true);
        // GUI Reset disables DDC/Convolver without deleting their library
        // references, so subsequent re-enabling can reuse those selections.
        snapshot.insert("ddc_profile", settings.value("ddc_profile").toString());
        snapshot.insert("convolver_kernel", settings.value("convolver_kernel").toString());
    }
    if (!viperbass::cli_presets::apply(settings, c, snapshot, error)) {
        std::cerr << "Effect configuration: " << error.toStdString() << '\n';
        return 1;
    }
    std::string pendingWorkers;
    if (!viperbass::cli_worker_ack::waitForCompletion(
            c, viperbass::cli_worker_ack::snapshot(c), true,
            workerAckTimeout, pendingWorkers)) {
        std::cerr << "Full configuration committed, but workers did not acknowledge "
                     "within 10 seconds: " << pendingWorkers
                  << ". Check v4l-cli --status --full.\n";
        return 1;
    }
    std::cout << (reset ? "All effects restored to defaults; saved presets preserved.\n"
                        : "Complete named effect preset loaded.\n");
    return 0;
}

int executeOne(int argc, char** argv, bool emitReport = true) {
    if (argc == 2 && (std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h")) {
        usage(std::cout);
        return 0;
    }
    if (argc == 3 && std::string(argv[2]) == "--help") {
        const std::string command(argv[1]);
        if (command == "--status") {
            usageStatus();
            return 0;
        }
        if (command == "--preset") {
            usagePreset();
            return 0;
        }
        if (command.rfind("--", 0) == 0) {
            if (const auto* match = viperbass::cli_scope::findEffect(command.substr(2))) {
                usageEffect(*match);
                return 0;
            }
        }
        std::cerr << "Unknown help topic '" << command
                  << "'; use --effect --help or --status --help.\n";
        return 2;
    }
    if (argc < 2) { usage(); return 2; }
    if (argc == 2 && std::string(argv[1]) == "eq-presets") {
        QSettings settings("ViPERforLinux", "ViPERClean");
        if (emitReport) viperbass::cli_eq::list(settings, std::cout);
        return 0;
    }
    viperbass::Mapping mapping;
    if (!mapping.attach()) {
        const auto pid = viperbass::detected_backend_pid();
        if (std::string(argv[1]) == "status" &&
            (argc == 2 || (argc == 3 && std::string(argv[2]) == "--full")) && pid > 0) {
            if (emitReport)
                std::cout << "ViPER backend: READY TO PROCESS AUDIO (PID " << pid
                          << ") | DSP control channel: not active yet\n";
            return 0; // Process is running; a script can distinguish ready from offline.
        }
        if (pid > 0) {
            std::cerr << "ViPER backend is ready to process audio (PID " << pid
                      << "), but the DSP control channel is not active yet. "
                         "Play audio and retry the effect command.\n";
        } else {
            std::cerr << "ViPER backend: OFFLINE. Start viper4linux and retry.\n";
        }
        return 1; // An effect command must never claim success without a live channel.
    }
    auto& c = *mapping.get();
    const std::string cmd(argv[1]);
    int modifiedDeqBand = -1;
    try {
        if (cmd == "status") {
            const bool selected = argc >= 3 &&
                viperbass::cli_scope::findEffect(argv[2]) != nullptr;
            const bool expanded = (selected && argc == 4 &&
                std::string(argv[3]) == "--full") ||
                (!selected && argc == 3 && std::string(argv[2]) == "--full");
            if (argc == 2 || (selected && argc == 3) ||
                (selected && argc == 4 && expanded) ||
                (!selected && argc == 3 && expanded)) {
                if (emitReport)
                    show(c, cmd, nullptr, expanded, selected ? argv[2] : "");
                return 0;
            }
        }
        if ((cmd == "on" || cmd == "all-on") && argc == 2) c.master_enabled.store(1);
        else if ((cmd == "off" || cmd == "all-off") && argc == 2) c.master_enabled.store(0);
        else if (cmd == "eq-preset" && argc == 3) {
            QSettings settings("ViPERforLinux", "ViPERClean");
            std::string error;
            if (!viperbass::cli_eq::choose(settings, c, QString::fromUtf8(argv[2]), error)) {
                std::cerr << "EQ preset: " << error << '\n';
                return error.find("Could not save") != std::string::npos ? 1 : 2;
            }
        }
        else if (cmd == "eq-save" && argc == 3) {
            QSettings settings("ViPERforLinux", "ViPERClean");
            std::vector<int> levels;
            const int bands = viper_eq::validBands(c.eq_band_count.load());
            for (int i = 0; i < bands; ++i)
                levels.push_back(c.eq_levels_hundredths[i].load());
            QString saveError;
            if (!viper_eq_storage::save(settings, QString::fromUtf8(argv[2]),
                                        bands, levels, saveError)) {
                std::cerr << "EQ save: " << saveError.toStdString() << '\n';
                return 2;
            }
        }
        else if (cmd == "eq-delete" && argc == 3) {
            QSettings settings("ViPERforLinux", "ViPERClean");
            QString deleteError;
            if (!viper_eq_storage::remove(settings, QString::fromUtf8(argv[2]), deleteError)) {
                std::cerr << "EQ delete: " << deleteError.toStdString() << '\n';
                return 2;
            }
        }
        else if (cmd == "bass-on" && argc == 2) c.enabled.store(1);
        else if (cmd == "bass-off" && argc == 2) c.enabled.store(0);
        else if (cmd == "bass-toggle" && argc == 2)
            c.enabled.store(!c.enabled.load());
        else if (cmd == "bass-mode" && argc == 3) {
            const auto v = number(argv[2], 0.f, 2.f);
            if (std::trunc(v) != v) throw std::invalid_argument("Bass mode must be an integer 0, 1, or 2");
            c.bass_mode.store(static_cast<int>(v));
        }
        else if (cmd == "bass-gain" && argc == 3)
            c.strength_centi.store(static_cast<int>(std::lround(number(argv[2], 0.5f, 10.f) * 100.f)));
        else if (cmd == "bass-freq" && argc == 3)
            c.frequency_hz.store(static_cast<int>(std::lround(number(argv[2], 15.f, 150.f))));
        else if (cmd == "eq-on" && argc == 2) {
            c.eq_enabled.store(1);
            c.eq_request_serial.fetch_add(1, std::memory_order_release);
        }
        else if (cmd == "eq-off" && argc == 2) {
            c.eq_enabled.store(0);
            c.eq_request_serial.fetch_add(1, std::memory_order_release);
        }
        else if (cmd == "eq-bands" && argc == 3) {
            const auto v = number(argv[2], 10.f, 31.f);
            if (v != 10.f && v != 15.f && v != 25.f && v != 31.f)
                throw std::invalid_argument("EQ mode must be 10, 15, 25, or 31");
            QSettings settings("ViPERforLinux", "ViPERClean");
            std::string error;
            if (!viperbass::cli_eq::switchBands(settings, c, static_cast<int>(v), error)) {
                std::cerr << "EQ layout: " << error << '\n';
                return 1;
            }
        }
        else if (cmd == "eq-level" && argc == 4) {
            const auto index = number(argv[2], 1.f, 31.f);
            if (std::trunc(index) != index || index > c.eq_band_count.load())
                throw std::invalid_argument("EQ band index exceeds active band count");
            const auto db = number(argv[3], -12.f, 12.f);
            c.eq_levels_hundredths[static_cast<int>(index)-1].store(static_cast<int>(std::lround(db*100.f)));
            c.eq_request_serial.fetch_add(1, std::memory_order_release);
        }
        else if ((cmd == "convolver-file" || cmd == "convolver-import") && argc == 3) {
            const bool importing = cmd == "convolver-import";
            const QString requested = QString::fromUtf8(argv[2]);
            QString selected, fileError;
            if (!viperbass::cli_files::validate(requested, false, importing, fileError)) {
                std::cerr << "Convolver: " << fileError.toStdString() << '\n';
                return 2;
            }
            if (!viperbass::cli_files::resolve(requested, false, importing, selected, fileError)) {
                std::cerr << "Convolver: " << fileError.toStdString() << '\n';
                return 1;
            }
            QSettings saved("ViPERforLinux", "ViPERClean");
            if (selected.isEmpty()) saved.remove("convolver_kernel");
            else saved.setValue("convolver_kernel", selected);
            saved.sync(); // Worker reads the selected filename after notification.
            if (saved.status() != QSettings::NoError) {
                std::cerr << "Convolver: could not save selected impulse response.\n";
                return 1;
            }
            c.convolver_request_serial.fetch_add(1, std::memory_order_release);
        }
        else if (cmd == "convolver-on" && argc == 2) c.convolver_enabled.store(1);
        else if (cmd == "convolver-off" && argc == 2) c.convolver_enabled.store(0);
        else if (cmd == "convolver-cross" && argc == 3)
            c.convolver_cross_percent.store(static_cast<int>(std::lround(number(argv[2], 0.f, 100.f))));
        // The worker-managed native effects must receive a request serial with
        // every changed control. Directly storing the enable field alone can
        // leave their current filters unchanged until an unrelated GUI edit.
        else if (cmd == "deq-on" && argc == 2) workerToggle(c.deq_enabled, c.deq_request_serial, 1);
        else if (cmd == "deq-off" && argc == 2) workerToggle(c.deq_enabled, c.deq_request_serial, 0);
        else if (cmd == "deq-bands" && argc == 3) {
            const int count = whole(argv[2], 1, 10);
            QSettings saved("ViPERforLinux", "ViPERClean");
            saved.sync();
            // Match GUI's explicit/manual frequency policy when changing count.
            for (int i = 0; i < count; ++i) {
                const QString k = "deq_b" + QString::number(i) + "_";
                const bool modified = saved.contains(k + "user_modified")
                    ? saved.value(k + "user_modified").toBool()
                    : saved.contains(k + "freq"); // Legacy manual values.
                if (!modified && count != c.deq_band_count.load()) {
                    static constexpr int centers[] = {31,62,125,250,500,1000,2000,4000,8000,16000};
                    const int frequency = count == 1 ? 1000 :
                        count == 2 ? (i == 0 ? 125 : 8000) :
                        count == 3 ? (i == 0 ? 100 : i == 1 ? 1000 : 8000) :
                        centers[std::clamp(static_cast<int>(std::lround(i * 9.0 / (count - 1))), 0, 9)];
                    c.deq_bands[i].frequency_hz.store(frequency);
                }
            }
            workerValue(c.deq_band_count, c.deq_request_serial, count);
        }
        else if (cmd == "deq-band" && argc == 3) {
            const auto edit = viperbass::cli_batch::indexedEdit(
                argv[2], std::clamp(c.deq_band_count.load(), 1, 10), true);
            modifiedDeqBand = edit.index;
            auto& b = c.deq_bands[edit.index];
            const int wholeValue = static_cast<int>(std::lround(edit.value));
            if (edit.field == "freq") workerValue(b.frequency_hz, c.deq_request_serial, wholeValue);
            else if (edit.field == "q") workerValue(b.q_hundredths, c.deq_request_serial, static_cast<int>(std::lround(edit.value * 100)));
            else if (edit.field == "gain") workerValue(b.gain_hundredths, c.deq_request_serial, static_cast<int>(std::lround(edit.value * 100)));
            else if (edit.field == "threshold") workerValue(b.threshold_tenths, c.deq_request_serial, static_cast<int>(std::lround(edit.value * 10)));
            else if (edit.field == "attack") workerValue(b.attack_ms, c.deq_request_serial, wholeValue);
            else if (edit.field == "release") workerValue(b.release_ms, c.deq_request_serial, wholeValue);
            else if (edit.field == "type") workerValue(b.filter_type, c.deq_request_serial, wholeValue);
        }
        else if (cmd == "deq-spread" && argc == 2) {
            static constexpr int centers[] = {31,62,125,250,500,1000,2000,4000,8000,16000};
            const int count = std::clamp(c.deq_band_count.load(), 1, 10);
            for (int i = 0; i < count; ++i) {
                const int frequency = count == 1 ? 1000 :
                    count == 2 ? (i == 0 ? 125 : 8000) :
                    count == 3 ? (i == 0 ? 100 : i == 1 ? 1000 : 8000) :
                    centers[std::clamp(static_cast<int>(std::lround(i * 9.0 / (count - 1))), 0, 9)];
                c.deq_bands[i].frequency_hz.store(frequency);
            }
            c.deq_request_serial.fetch_add(1, std::memory_order_release);
        }
        else if (cmd == "tube-on" && argc == 2) workerToggle(c.tube_enabled, c.tube_request_serial, 1);
        else if (cmd == "tube-off" && argc == 2) workerToggle(c.tube_enabled, c.tube_request_serial, 0);
        else if (cmd == "tube-model" && argc == 3) workerValue(c.tube_model, c.tube_request_serial, whole(argv[2], 0, 2));
        else if (cmd == "tube-drive" && argc == 3) workerValue(c.tube_drive_percent, c.tube_request_serial, whole(argv[2], 0, 100));
        else if (cmd == "tube-mix" && argc == 3) workerValue(c.tube_mix_percent, c.tube_request_serial, whole(argv[2], 0, 100));
        else if (cmd == "analogx-on" && argc == 2) workerToggle(c.analogx_enabled, c.analogx_request_serial, 1);
        else if (cmd == "analogx-off" && argc == 2) workerToggle(c.analogx_enabled, c.analogx_request_serial, 0);
        else if (cmd == "analogx-mode" && argc == 3) workerValue(c.analogx_mode, c.analogx_request_serial, whole(argv[2], 0, 2));
        else if (cmd == "crossfeed-on" && argc == 2) workerToggle(c.crossfeed_enabled, c.crossfeed_request_serial, 1);
        else if (cmd == "crossfeed-off" && argc == 2) workerToggle(c.crossfeed_enabled, c.crossfeed_request_serial, 0);
        else if (cmd == "crossfeed-mode" && argc == 3) workerValue(c.crossfeed_preset, c.crossfeed_request_serial, whole(argv[2], 0, 2));
        else if (cmd == "imager-on" && argc == 2) workerToggle(c.imager_enabled, c.imager_request_serial, 1);
        else if (cmd == "imager-off" && argc == 2) workerToggle(c.imager_enabled, c.imager_request_serial, 0);
        else if (cmd == "imager-low" && argc == 3) workerValue(c.imager_low_width_percent, c.imager_request_serial, whole(argv[2], 0, 200));
        else if (cmd == "imager-mid" && argc == 3) workerValue(c.imager_mid_width_percent, c.imager_request_serial, whole(argv[2], 0, 200));
        else if (cmd == "imager-high" && argc == 3) workerValue(c.imager_high_width_percent, c.imager_request_serial, whole(argv[2], 0, 200));
        else if (cmd == "imager-xover-low" && argc == 3) workerValue(c.imager_low_crossover_hz, c.imager_request_serial, whole(argv[2], 80, 400));
        else if (cmd == "imager-xover-high" && argc == 3) workerValue(c.imager_high_crossover_hz, c.imager_request_serial, whole(argv[2], 2000, 8000));
        else if (cmd == "fet-on" && argc == 2) workerToggle(c.fet_enabled, c.fet_request_serial, 1);
        else if (cmd == "fet-off" && argc == 2) workerToggle(c.fet_enabled, c.fet_request_serial, 0);
        else if (cmd == "fet-threshold" && argc == 3) workerValue(c.fet_threshold_db, c.fet_request_serial, whole(argv[2], -48, 0));
        else if (cmd == "fet-ratio" && argc == 3)
            workerValue(c.fet_ratio_tenths, c.fet_request_serial, static_cast<int>(std::lround(number(argv[2], 1.f, 10.f) * 10.f)));
        else if (cmd == "fet-knee" && argc == 3) workerValue(c.fet_knee_db, c.fet_request_serial, whole(argv[2], 0, 12));
        else if (cmd == "fet-gain" && argc == 3) workerValue(c.fet_makeup_db, c.fet_request_serial, whole(argv[2], 0, 24));
        else if (cmd == "fet-attack" && argc == 3) workerValue(c.fet_attack_ms, c.fet_request_serial, whole(argv[2], 1, 100));
        else if (cmd == "fet-release" && argc == 3) workerValue(c.fet_release_ms, c.fet_request_serial, whole(argv[2], 5, 500));
        else if (cmd == "mb-on" && argc == 2) workerToggle(c.mb_enabled, c.mb_request_serial, 1);
        else if (cmd == "mb-off" && argc == 2) workerToggle(c.mb_enabled, c.mb_request_serial, 0);
        else if (cmd == "mb-bands" && argc == 3) {
            const int value = whole(argv[2], 3, 5);
            if (value != 3 && value != 5) throw std::invalid_argument("Multiband must use 3 or 5 bands");
            workerValue(c.mb_band_count, c.mb_request_serial, value);
        }
        else if (cmd == "mb-crossover" && argc == 3) {
            const auto edit = viperbass::cli_batch::crossoverEdit(
                argv[2], c.mb_band_count.load() == 5 ? 5 : 3);
            workerValue(c.mb_crossovers_hz[edit.index], c.mb_request_serial, edit.hz);
        }
        else if (cmd == "mb-band" && argc == 3) {
            const auto edit = viperbass::cli_batch::indexedEdit(
                argv[2], c.mb_band_count.load() == 5 ? 5 : 3, false);
            auto& b = c.mb_bands[edit.index];
            const int wholeValue = static_cast<int>(std::lround(edit.value));
            if (edit.field == "enabled") workerValue(b.enabled, c.mb_request_serial, wholeValue);
            else if (edit.field == "threshold") workerValue(b.threshold_db, c.mb_request_serial, wholeValue);
            else if (edit.field == "ratio") workerValue(b.ratio_tenths, c.mb_request_serial,
                                                       static_cast<int>(std::lround(edit.value * 10)));
            else if (edit.field == "knee") workerValue(b.knee_db, c.mb_request_serial, wholeValue);
            else if (edit.field == "gain") workerValue(b.makeup_db, c.mb_request_serial, wholeValue);
            else if (edit.field == "attack") workerValue(b.attack_ms, c.mb_request_serial, wholeValue);
            else if (edit.field == "release") workerValue(b.release_ms, c.mb_request_serial, wholeValue);
        }
        else if ((cmd == "ddc-file" || cmd == "ddc-import") && argc == 3) {
            const bool importing = cmd == "ddc-import";
            const QString requested = QString::fromUtf8(argv[2]);
            QString selected, fileError;
            if (!viperbass::cli_files::validate(requested, true, importing, fileError)) {
                std::cerr << "DDC: " << fileError.toStdString() << '\n';
                return 2;
            }
            if (!viperbass::cli_files::resolve(requested, true, importing, selected, fileError)) {
                std::cerr << "DDC: " << fileError.toStdString() << '\n';
                return 1;
            }
            QSettings saved("ViPERforLinux", "ViPERClean");
            if (selected.isEmpty()) saved.remove("ddc_profile");
            else saved.setValue("ddc_profile", selected);
            saved.sync(); // Worker reads the selected filename after notification.
            if (saved.status() != QSettings::NoError) {
                std::cerr << "DDC: could not save selected profile.\n";
                return 1;
            }
            c.ddc_request_serial.fetch_add(1, std::memory_order_release);
        }
        else if (cmd == "ddc-on" && argc == 2) workerToggle(c.ddc_enabled, c.ddc_request_serial, 1);
        else if (cmd == "ddc-off" && argc == 2) workerToggle(c.ddc_enabled, c.ddc_request_serial, 0);
        else if (cmd == "speaker-on" && argc == 2) workerToggle(c.speaker_enabled, c.speaker_request_serial, 1);
        else if (cmd == "speaker-off" && argc == 2) workerToggle(c.speaker_enabled, c.speaker_request_serial, 0);
        else if (cmd == "mono-on" && argc == 2) c.bass_mono_enabled.store(1);
        else if (cmd == "mono-off" && argc == 2) c.bass_mono_enabled.store(0);
        else if (cmd == "mono-mode" && argc == 3) c.bass_mono_mode.store(whole(argv[2], 0, 2));
        else if (cmd == "mono-strength" && argc == 3) c.bass_mono_strength_centi.store(static_cast<int>(std::lround(number(argv[2],.5f,10.f)*100)));
        else if (cmd == "mono-freq" && argc == 3) c.bass_mono_frequency_hz.store(static_cast<int>(std::lround(number(argv[2],15,150))));
        else if (cmd == "psycho-on" && argc == 2) c.psycho_enabled.store(1);
        else if (cmd == "psycho-off" && argc == 2) c.psycho_enabled.store(0);
        else if (cmd == "psycho-cutoff" && argc == 3) c.psycho_cutoff_hz.store(static_cast<int>(std::lround(number(argv[2],60,150))));
        else if (cmd == "psycho-intensity" && argc == 3) c.psycho_intensity_percent.store(static_cast<int>(std::lround(number(argv[2],0,100))));
        else if (cmd == "psycho-order" && argc == 3) c.psycho_order.store(whole(argv[2], 2, 5));
        else if (cmd == "psycho-original" && argc == 3) c.psycho_original_percent.store(static_cast<int>(std::lround(number(argv[2],0,100))));
        else if (cmd == "dynamic-on" && argc == 2) c.dynamic_enabled.store(1);
        else if (cmd == "dynamic-off" && argc == 2) c.dynamic_enabled.store(0);
        else if (cmd == "dynamic-x-low" && argc == 3) c.dynamic_x_low.store(static_cast<int>(std::lround(number(argv[2],0,2400))));
        else if (cmd == "dynamic-x-high" && argc == 3) c.dynamic_x_high.store(static_cast<int>(std::lround(number(argv[2],0,12000))));
        else if (cmd == "dynamic-y-low" && argc == 3) c.dynamic_y_low.store(static_cast<int>(std::lround(number(argv[2],0,200))));
        else if (cmd == "dynamic-y-high" && argc == 3) c.dynamic_y_high.store(static_cast<int>(std::lround(number(argv[2],0,300))));
        else if (cmd == "dynamic-side-low" && argc == 3) c.dynamic_side_low_percent.store(static_cast<int>(std::lround(number(argv[2],0,100))));
        else if (cmd == "dynamic-side-high" && argc == 3) c.dynamic_side_high_percent.store(static_cast<int>(std::lround(number(argv[2],0,100))));
        else if (cmd == "dynamic-strength" && argc == 3) c.dynamic_strength_percent.store(static_cast<int>(std::lround(number(argv[2],0,100))));
        else if (cmd == "clarity-on" && argc == 2) c.clarity_enabled.store(1);
        else if (cmd == "clarity-off" && argc == 2) c.clarity_enabled.store(0);
        else if (cmd == "clarity-gain" && argc == 3)
            c.clarity_gain_milli.store(static_cast<int>(std::lround(number(argv[2], 0.f, 4.5f) * 1000.f)));
        else if (cmd == "clarity-mode" && argc == 3)
            c.clarity_mode.store(whole(argv[2], 0, 2));
        else if (cmd == "spectrum-on" && argc == 2) c.spectrum_enabled.store(1);
        else if (cmd == "spectrum-off" && argc == 2) c.spectrum_enabled.store(0);
        else if (cmd == "spectrum-freq" && argc == 3)
            c.spectrum_frequency_hz.store(static_cast<int>(std::lround(number(argv[2], 2200.f, 8200.f))));
        else if (cmd == "spectrum-exciter" && argc == 3)
            c.spectrum_exciter_milli.store(static_cast<int>(std::lround(number(argv[2], 0.f, 6.f) * 1000.f)));
        else if (cmd == "headphone-on" && argc == 2) c.headphone_enabled.store(1);
        else if (cmd == "headphone-off" && argc == 2) c.headphone_enabled.store(0);
        else if (cmd == "headphone-level" && argc == 3) {
            // CLI and GUI both use Levels 1..5. The shared DSP control uses
            // 0..4 internally; keep that representation unchanged for presets.
            const float level = number(argv[2], 1.f, 5.f);
            if (std::trunc(level) != level)
                throw std::invalid_argument("Headphone Surround+ level must be an integer from 1 to 5");
            c.headphone_quality.store(static_cast<int>(level) - 1);
        }
        else if (cmd == "diff-on" && argc == 2) c.diff_enabled.store(1);
        else if (cmd == "diff-off" && argc == 2) c.diff_enabled.store(0);
        else if (cmd == "diff-delay" && argc == 3)
            c.diff_delay_ms.store(static_cast<int>(std::lround(number(argv[2], 1.f, 20.f))));
        else if (cmd == "diff-reverse" && argc == 3) {
            const auto v = number(argv[2], 0.f, 1.f);
            if (std::trunc(v) != v) throw std::invalid_argument("Reverse must be 0 or 1");
            c.diff_reverse.store(static_cast<int>(v));
        }
        else if (cmd == "diff-mix" && argc == 3)
            c.diff_mix_percent.store(static_cast<int>(std::lround(number(argv[2], 0.f, 100.f))));
        else if (cmd == "diff-lowpass" && argc == 3)
            c.diff_lp_hz.store(static_cast<int>(std::lround(number(argv[2], 0.f, 20000.f))));
        else if ((cmd == "limiter-threshold" || cmd == "limiter-threshold-db") && argc == 3) {
            // A nonpositive threshold is dBFS (as displayed in the GUI).
            // Positive values 0.3..1 retain the original linear CLI meaning.
            // The explicit threshold-db option always uses dBFS.
            const bool dbOnly = cmd == "limiter-threshold-db";
            const double requested = number(argv[2], -10.5f, dbOnly ? 0.f : 1.f);
            if (!dbOnly && requested > 0.0 && requested < 0.3)
                throw std::invalid_argument("Limiter threshold must be -10.5..0 dBFS or 0.3..1 linear");
            const double linear = (dbOnly || requested <= 0.0)
                ? std::pow(10.0, requested / 20.0) : requested;
            c.limiter_threshold_permille.store(std::clamp(
                static_cast<int>(std::lround(linear * 1000.0)), 300, 1000));
        }
        else if (cmd == "limiter-gain" && argc == 3)
            c.limiter_output_percent.store(static_cast<int>(std::lround(number(argv[2], 0.01f, 2.f) * 100.f)));
        else if (cmd == "limiter-pan" && argc == 3)
            c.limiter_pan_percent.store(static_cast<int>(std::lround(number(argv[2], -1.f, 1.f) * 100.f)));
        else if (cmd == "limiter-left-gain-db" && argc == 3)
            c.limiter_left_gain_db100.store(static_cast<int>(std::lround(number(argv[2], -40.f, 6.02f) * 100.f)));
        else if (cmd == "limiter-right-gain-db" && argc == 3)
            c.limiter_right_gain_db100.store(static_cast<int>(std::lround(number(argv[2], -40.f, 6.02f) * 100.f)));
        else if (cmd == "agc-on" && argc == 2) c.agc_enabled.store(1);
        else if (cmd == "agc-off" && argc == 2) c.agc_enabled.store(0);
        else if (cmd == "agc-strength" && argc == 3)
            c.agc_strength_centi.store(static_cast<int>(std::lround(number(argv[2], 0.5f, 3.f) * 100.f)));
        else if (cmd == "agc-max" && argc == 3)
            c.agc_max_gain_centi.store(static_cast<int>(std::lround(number(argv[2], 1.f, 10.f) * 100.f)));
        else if (cmd == "agc-threshold" && argc == 3)
            c.agc_threshold_permille.store(static_cast<int>(std::lround(number(argv[2], 0.3f, 1.f) * 1000.f)));
        else if (cmd == "lufs-on" && argc == 2) c.lufs_enabled.store(1);
        else if (cmd == "lufs-off" && argc == 2) c.lufs_enabled.store(0);
        else if (cmd == "lufs-target" && argc == 3)
            c.lufs_target_tenths.store(static_cast<int>(std::lround(number(argv[2], -24.f, -8.f) * 10.f)));
        else if (cmd == "lufs-max" && argc == 3)
            c.lufs_max_gain_tenths.store(static_cast<int>(std::lround(number(argv[2], 0.f, 12.f) * 10.f)));
        else if (cmd == "lufs-speed" && argc == 3) {
            const float value = number(argv[2], 0.f, 2.f);
            if (std::trunc(value) != value) throw std::invalid_argument("LUFS speed must be 0, 1, or 2");
            c.lufs_speed.store(static_cast<int>(value));
        }
        else if (cmd == "field-on" && argc == 2) c.field_enabled.store(1);
        else if (cmd == "field-off" && argc == 2) c.field_enabled.store(0);
        else if (cmd == "field-widen" && argc == 3)
            c.field_widen_tenths.store(static_cast<int>(std::lround(number(argv[2], 0.f, 8.f) * 10.f)));
        else if (cmd == "field-mid" && argc == 3)
            c.field_mid_hundredths.store(static_cast<int>(std::lround(number(argv[2], 1.f, 2.f) * 100.f)));
        else if (cmd == "field-depth" && argc == 3) {
            const float v = number(argv[2], 0.f, 950.f);
            if (v != 0.f && v < 200.f) throw std::invalid_argument("Field depth must be 0 or 200..950");
            c.field_depth.store(static_cast<int>(std::lround(v)));
        }
        else if (cmd == "reverb-on" && argc == 2) c.reverb_enabled.store(1);
        else if (cmd == "reverb-off" && argc == 2) c.reverb_enabled.store(0);
        else if (cmd == "reverb-room" && argc == 3)
            c.reverb_room_percent.store(static_cast<int>(std::lround(number(argv[2], 0.f, 100.f))));
        else if (cmd == "reverb-width" && argc == 3)
            c.reverb_width_percent.store(static_cast<int>(std::lround(number(argv[2], 0.f, 100.f))));
        else if (cmd == "reverb-damp" && argc == 3)
            c.reverb_damp_percent.store(static_cast<int>(std::lround(number(argv[2], 0.f, 100.f))));
        else if (cmd == "reverb-wet" && argc == 3)
            c.reverb_wet_percent.store(static_cast<int>(std::lround(number(argv[2], 0.f, 100.f))));
        else if (cmd == "reverb-dry" && argc == 3)
            c.reverb_dry_percent.store(static_cast<int>(std::lround(number(argv[2], 0.f, 100.f))));
        else { usage(); return 2; }
    } catch (const std::exception& e) {
        std::cerr << "Invalid value: " << e.what() << '\n';
        return 2;
    }
    if (cmd != "status" && cmd != "eq-preset" && cmd != "eq-save" &&
        cmd != "eq-delete" && !viperbass::persistCliSettings(cmd, c, modifiedDeqBand)) {
        std::cerr << "Live DSP controls updated, but the saved CLI settings could not be written.\n";
        return 1;
    }
    if (emitReport) show(c, cmd, argc > 2 ? argv[2] : nullptr);
    if (emitReport && cmd == "eq-preset") {
        QSettings settings("ViPERforLinux", "ViPERClean");
        std::cout << "Selected EQ preset: "
                  << settings.value("eq/selected_preset").toString().toStdString() << '\n';
    }
    return 0;
}

// Single and chained invocations share executeOne(). A read-only preflight
// validates the entire command sequence before the first edit. Runtime/backend
// failures can still interrupt a partially executed sequence (not atomic).
int main(int argc, char** argv) {
#ifndef VIPER_MOCK_TEST_IPC
    QCoreApplication app(argc, argv);
    const QString invoked = QFileInfo(QString::fromLocal8Bit(argv[0])).fileName();
    if (invoked == QStringLiteral("viper4linux")) {
        if (argc == 1) return viper_lifecycle::run("--launch", QString::fromLocal8Bit(argv[0]));
        if (argc == 2 && std::string(argv[1]) == "--help") {
            std::cout << "Usage: viper4linux [--fingerprint|--preflight|--restart-backend]\n"
                         "Start/reuse the ViPER backend and output monitor, then open GUI.\n"
                         "For DSP and lifecycle controls use v4l-cli --help.\n";
            return 0;
        }
    }
    if (argc >= 2 && viper_lifecycle::isLifecycleCommand(argv[1])) {
        if (argc != 2) {
            std::cerr << "Lifecycle operations must be standalone commands.\n";
            return 2;
        }
        return viper_lifecycle::run(QString::fromLocal8Bit(argv[1]),
                                    QString::fromLocal8Bit(argv[0]));
    }
#endif
    if (argc < 2 || (argc == 2 &&
        (std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h")) ||
        (argc == 3 && std::string(argv[2]) == "--help"))
        return executeOne(argc, argv);

    // Whole-configuration operations cannot be mixed with per-effect
    // sequences; all are explicit root commands with their own preflight.
    const std::string root(argv[1]);
    if (root == "--preset" || root == "--reset-effects")
        return executeRootPreset(argc, argv);

    viperbass::Mapping inspection;
    const bool attached = inspection.attach();
    const int eqBands = attached ? inspection.get()->eq_band_count.load() : 10;
    const int deqBands = attached ? inspection.get()->deq_band_count.load() : 3;
    const int mbBands = attached ? inspection.get()->mb_band_count.load() : 3;
    std::vector<viperbass::cli_batch::Command> commands;
    std::string error;
    if (!viperbass::cli_batch::parse(argc - 1, argv + 1, eqBands, commands,
                                  error, deqBands, mbBands)) {
        std::cerr << "Invalid command sequence: " << error << '\n';
        return 2;
    }
    // EQ library writes are intentionally standalone. This makes deleting a
    // saved curve explicit, and avoids accepting a multi-effect batch whose
    // later preset action would invalidate a previous command's selection.
    for (const auto& command : commands) {
        const auto& name = command.args[0];
        if (name != "eq-save" && name != "eq-delete") continue;
        if (commands.size() != 1) {
            std::cerr << "EQ preset save/delete must be standalone commands.\n";
            return 2;
        }
        QSettings settings("ViPERforLinux", "ViPERClean");
        settings.sync();
        const QString requested = QString::fromUtf8(command.args[1].c_str()).trimmed();
        if (requested.isEmpty() || requested.size() > 70 ||
            requested.contains('/') || requested.contains('\\')) {
            std::cerr << "EQ preset name must have 1 to 70 characters without slashes.\n";
            return 2;
        }
        settings.beginGroup("eq/user_presets");
        const QStringList existing = settings.childGroups();
        settings.endGroup();
        bool present = false;
        for (const auto& other : existing) {
            if (other.compare(requested.startsWith("user:", Qt::CaseInsensitive)
                    && name == "eq-delete" ? requested.mid(5) : requested,
                    Qt::CaseInsensitive) == 0) {
                present = true;
                break;
            }
        }
        if ((name == "eq-save" && present) ||
            (name == "eq-delete" && !present)) {
            std::cerr << (name == "eq-save" ? "User EQ preset already exists.\n"
                     : "User EQ preset does not exist.\n");
            return 2;
        }
    }
    // Check every source filename before any effect in a batch is changed.
    // Library copying and settings I/O remain runtime operations.
    for (const auto& command : commands) {
        const auto& name = command.args[0];
        const bool isDdc = name == "ddc-file" || name == "ddc-import";
        const bool isConvolver = name == "convolver-file" || name == "convolver-import";
        if (!isDdc && !isConvolver) continue;
        QString fileError;
        const bool importing = name == "ddc-import" || name == "convolver-import";
        if (!viperbass::cli_files::validate(
                QString::fromUtf8(command.args[1].c_str()), isDdc,
                importing, fileError)) {
            std::cerr << "Invalid correction file: " << fileError.toStdString() << '\n';
            return 2;
        }
    }
    if (attached) {
        QSettings settings("ViPERforLinux", "ViPERClean");
        settings.sync();
        QString previewPreset = settings.value("eq/selected_preset", "custom").toString();
        int previewBands = viper_eq::validBands(inspection.get()->eq_band_count.load());
        for (const auto& command : commands) {
            const auto& name = command.args[0];
            if (name == "eq-level") previewPreset = "custom";
            if (name == "eq-preset") {
                const QString requested = QString::fromUtf8(command.args[1].c_str());
                if (!viperbass::cli_eq::choose(settings, *inspection.get(), requested,
                                              error, true, command.eqBandsAfter)) {
                    std::cerr << "EQ preset: " << error << '\n';
                    return 2;
                }
                previewPreset = requested;
            } else if (name == "eq-bands") {
                if (command.eqBandsAfter != previewBands &&
                    !viperbass::cli_eq::choose(settings, *inspection.get(), previewPreset,
                                              error, true, command.eqBandsAfter)) {
                    std::cerr << "EQ layout: " << error << '\n';
                    return 2;
                }
                previewBands = command.eqBandsAfter;
            }
        }
    }
    BatchSummary summary;
    std::size_t completed = 0;
    const auto startingWorkerSerials = attached
        ? viperbass::cli_worker_ack::snapshot(*inspection.get())
        : viperbass::cli_worker_ack::Snapshot{};
    for (auto& command : commands) {
        std::vector<char*> single;
        single.reserve(command.args.size() + 1);
        single.push_back(argv[0]);
        for (auto& argument : command.args) single.push_back(argument.data());
        const int result = executeOne(static_cast<int>(single.size()),
                                      single.data(), false);
        if (result != 0) {
            if (completed > 0)
                std::cerr << "Sequence stopped after " << completed
                          << " completed operation(s); earlier changes may have "
                             "taken effect. Use v4l-cli --status to inspect.\n";
            return result;
        }
        summary.collect(command);
        ++completed;
    }
    // Completion means every modified worker has acknowledged the latest
    // request, including edits to disabled effects and correction-file loads.
    if (attached) {
        std::string pendingWorkers;
        if (!viperbass::cli_worker_ack::waitForCompletion(
                *inspection.get(), startingWorkerSerials, false,
                workerAckTimeout, pendingWorkers)) {
            std::cerr << "Configuration submitted, but workers did not acknowledge "
                         "within 10 seconds: " << pendingWorkers
                      << ". Settings may have been saved; check v4l-cli --status --full.\n";
            return 1;
        }
    }
    summary.print(attached ? inspection.get() : nullptr);
    return 0;
}
