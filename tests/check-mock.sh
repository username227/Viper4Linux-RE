#!/usr/bin/env bash
# Compile and test against a deliberately simplified DSP mock. Does not
# claim parity with the real upstream algorithms or test Bluetooth timing.
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."
# CTest selects individual checks through this runner. Direct invocations
# still run the full suite, as scripts/verify.sh does.
viper_mock_check=${VIPER_MOCK_SINGLE_CHECK:-all}
case "$viper_mock_check" in
    all|tray-contract|native-effect-routing|eq-presets|ir-reader|ddc-reader|native-effect-basic|native-effect-precision|cli-controls|cli-batch|cli-settings|cli-eq-presets|cli-presets|output-state) ;;
    *) printf 'Unknown mock check: %s\n' "$viper_mock_check" >&2; exit 2 ;;
esac
viper_selected() {
    [[ "$viper_mock_check" == all || "$viper_mock_check" == "$1" ]]
}
work=$(mktemp -d)
config=$(mktemp -d)
trap 'rm -rf -- "$work" "$config"' EXIT
# CTest supplies CMake-built mock binaries. When called directly (including
# from existing packaging/CI scripts) this runner retains its proven g++ path.
binary_dir=${VIPER_MOCK_BIN_DIR:-$work}
if [[ -n ${VIPER_MOCK_BIN_DIR:-} ]]; then
    for binary in viper_mock.so check check-eq-presets check-ir-reader check-ddc-reader check-cli-controls check-cli-batch check-cli-settings check-cli-eq-presets check-cli-presets check-output-state; do
        if [[ ! -f "$binary_dir/$binary" ]]; then
            echo "Missing CMake-built mock test: $binary_dir/$binary" >&2
            echo 'Run cmake --build <build-dir> --target viper_native_mock_tests first.' >&2
            exit 1
        fi
    done
fi
if [[ -z ${VIPER_MOCK_BIN_DIR:-} ]]; then
g++ -pthread -std=c++17 -DVIPER_MOCK_TEST_IPC -O2 -fPIC -shared -Wall -Wextra -Itests/mock -Isrc \
  src/viper-ladspa.cpp tests/mock/mock_viper.cpp -o "$binary_dir/viper_mock.so"
fi
if [[ -z ${VIPER_MOCK_BIN_DIR:-} ]]; then
g++ -pthread -std=c++17 -DVIPER_MOCK_TEST_IPC -O2 -Wall -Wextra -Itests/mock -Isrc \
  tests/mock/check.cpp -ldl -o "$binary_dir/check"
fi
mkdir -p "$config/ViPERforLinux"
python3 - "$config/impulse.irs" <<'PY_WAV'
import sys, wave, struct
with wave.open(sys.argv[1], 'wb') as f:
    f.setnchannels(2); f.setsampwidth(2); f.setframerate(48000)
    f.writeframes(struct.pack('<'+'h'*64, *([8192,0]+[0]*62)))
PY_WAV
python3 - "$config/impulse-alt.irs" <<'PY_ALT'
import sys, wave, struct
with wave.open(sys.argv[1], 'wb') as f:
    f.setnchannels(2); f.setsampwidth(2); f.setframerate(44100)
    f.writeframes(struct.pack('<'+'h'*64, *([8192,0]+[0]*62)))
PY_ALT
cat > "$config/ViPERforLinux/ViPERClean.conf" <<'INI'
[General]
enabled=true
master_enabled=false
strength_tenths=50
frequency=90
bass_mode=2
input_percent=30 # Legacy input attenuation is deliberately ignored; verify unity input.
bass_mono_enabled=false
bass_mono_mode=1
bass_mono_strength_centi=200
bass_mono_frequency_hz=75
psycho_enabled=false
psycho_cutoff_hz=90
psycho_intensity_percent=30
psycho_order=4
psycho_original_percent=100
dynamic_enabled=false
dynamic_x_low=100
dynamic_x_high=6000
dynamic_y_low=100
dynamic_y_high=150
dynamic_side_low_percent=50
dynamic_side_high_percent=50
dynamic_strength_percent=0
clarity_enabled=true
clarity_mode=2
clarity_gain_tenths=25
spectrum_enabled=true
spectrum_frequency_hundreds=68
spectrum_exciter_tenths=20
headphone_enabled=true
headphone_quality=3
diff_enabled=true
diff_delay_ms=8
diff_reverse=true
diff_mix_percent=60
diff_lp_hundreds=40
field_enabled=true
field_widen_tenths=20
field_mid_hundredths=125
field_depth_step=5
reverb_enabled=true
reverb_room_percent=60
reverb_width_percent=70
reverb_damp_percent=40
reverb_wet_percent=20
reverb_dry_percent=90
limiter_threshold_permille=500
limiter_output_percent=100
limiter_pan_percent=0
agc_enabled=false
agc_strength_centi=100
agc_max_gain_centi=300
agc_threshold_permille=900
lufs_enabled=false
lufs_target_tenths=-140
lufs_max_gain_tenths=60
lufs_speed=1
convolver_enabled=false
convolver_cross_percent=0
eq_precision_hundredths=true
eq_enabled=false
eq_band_count=15
analogx_enabled=false
analogx_mode=0
eq_levels_15="500,0,0,0,0,0,0,0,0,0,0,0,0,0,0"
INI
printf 'convolver_kernel=%s/impulse.irs\n' "$config" >> "$config/ViPERforLinux/ViPERClean.conf"
if viper_selected tray-contract; then
    python3 tests/check-tray-contract.py
fi
if viper_selected native-effect-routing; then
    python3 tests/check-native-effect-routing.py
fi
if viper_selected eq-presets; then
if [[ -z ${VIPER_MOCK_BIN_DIR:-} ]]; then
g++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/check-eq-presets.cpp -o "$binary_dir/check-eq-presets"
fi
"$binary_dir/check-eq-presets"
fi
if viper_selected ir-reader; then
if [[ -z ${VIPER_MOCK_BIN_DIR:-} ]]; then
g++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/check-ir-reader.cpp -o "$binary_dir/check-ir-reader"
fi
"$binary_dir/check-ir-reader" "$work"
fi
if viper_selected ddc-reader; then
if [[ -z ${VIPER_MOCK_BIN_DIR:-} ]]; then
g++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/check-ddc-reader.cpp -o "$binary_dir/check-ddc-reader"
fi
"$binary_dir/check-ddc-reader"
fi
if viper_selected native-effect-basic; then
mkdir -p "$config/defaults"
XDG_CONFIG_HOME="$config/defaults" "$binary_dir/check" "$binary_dir/viper_mock.so" --defaults
XDG_CONFIG_HOME="$config" "$binary_dir/check" "$binary_dir/viper_mock.so"
fi

# A separate fresh DSP instance loads [precision] after the legacy GUI values.
# No live PipeWire server or user's preferences are involved.
if viper_selected native-effect-precision; then
mkdir -p "$config/precision/ViPERforLinux"
cp -- "$config/ViPERforLinux/ViPERClean.conf" "$config/precision/ViPERforLinux/ViPERClean.conf"
cat >> "$config/precision/ViPERforLinux/ViPERClean.conf" <<'INI_PRECISION'
[precision]
strength_centi=238
bass_mono_strength_centi=247
clarity_gain_milli=2675
spectrum_frequency_hz=8024
spectrum_exciter_milli=2345
diff_lp_hz=4267
field_depth=537
INI_PRECISION
XDG_CONFIG_HOME="$config/precision" "$binary_dir/check" "$binary_dir/viper_mock.so" --precision
fi

if viper_selected cli-controls; then
# The CLI test uses a PID-scoped mock IPC channel and never connects to live audio.
if [[ -z ${VIPER_MOCK_BIN_DIR:-} ]]; then
g++ -pthread -std=c++17 -DVIPER_MOCK_TEST_IPC -O2 -fPIC -Wall -Wextra -Werror -Isrc \
  $(pkg-config --cflags Qt6Core) tests/check-cli-controls.cpp \
  -o "$binary_dir/check-cli-controls" $(pkg-config --libs Qt6Core)
fi
XDG_CONFIG_HOME="$config/cli-basic" "$binary_dir/check-cli-controls"
fi

if viper_selected cli-batch; then
# The command tokenizer and whole-sequence validator are independent of Qt.
if [[ -z ${VIPER_MOCK_BIN_DIR:-} ]]; then
g++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc \
  tests/check-cli-batch.cpp -o "$binary_dir/check-cli-batch"
fi
"$binary_dir/check-cli-batch"
fi

if viper_selected cli-settings; then
# CLI persistence is tested in its own temporary config home.
if [[ -z ${VIPER_MOCK_BIN_DIR:-} ]]; then
g++ -pthread -std=c++17 -DVIPER_MOCK_TEST_IPC -O2 -fPIC -Wall -Wextra -Werror -Isrc \
  $(pkg-config --cflags Qt6Core) tests/check-cli-settings.cpp \
  -o "$binary_dir/check-cli-settings" $(pkg-config --libs Qt6Core)
fi
XDG_CONFIG_HOME="$config/cli-only" "$binary_dir/check-cli-settings"
fi

if viper_selected cli-eq-presets; then
# Preset selection and complete status use another isolated mock channel/store.
if [[ -z ${VIPER_MOCK_BIN_DIR:-} ]]; then
g++ -pthread -std=c++17 -DVIPER_MOCK_TEST_IPC -O2 -fPIC -Wall -Wextra -Werror -Isrc \
  $(pkg-config --cflags Qt6Core) tests/check-cli-eq-presets.cpp \
  -o "$binary_dir/check-cli-eq-presets" $(pkg-config --libs Qt6Core)
fi
XDG_CONFIG_HOME="$config/cli-presets" "$binary_dir/check-cli-eq-presets"
fi

if viper_selected cli-presets; then
# Complete effect presets/reset use isolated user settings and a mock IPC page.
if [[ -z ${VIPER_MOCK_BIN_DIR:-} ]]; then
g++ -pthread -std=c++17 -DVIPER_MOCK_TEST_IPC -O2 -fPIC -Wall -Wextra -Werror -Isrc \
  $(pkg-config --cflags Qt6Core) tests/check-cli-presets.cpp \
  -o "$binary_dir/check-cli-presets" $(pkg-config --libs Qt6Core)
fi
XDG_CONFIG_HOME="$config/cli-full-presets" "$binary_dir/check-cli-presets"
fi

if viper_selected output-state; then
# Native per-output DSP round-trip tests use a PID-isolated mock IPC page.
if [[ -z ${VIPER_MOCK_BIN_DIR:-} ]]; then
g++ -pthread -std=c++17 -DVIPER_MOCK_TEST_IPC -O2 -fPIC -Wall -Wextra -Werror -Isrc \
  $(pkg-config --cflags Qt6Core) tests/check-output-state.cpp \
  -o "$binary_dir/check-output-state" $(pkg-config --libs Qt6Core)
fi
XDG_CONFIG_HOME="$config/output-state" "$binary_dir/check-output-state"
fi
