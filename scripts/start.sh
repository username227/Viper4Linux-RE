#!/usr/bin/env bash
# Foreground-only routing client. Never starts an additional PipeWire daemon.
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."
# Preserve a developer-edited source routing config, if present. New CMake
# checkouts generate the stock routing config only inside build/routing-config.
build_dir=${VIPER_SOURCE_BUILD_DIR:-$PWD/build}
config_dir="$build_dir/routing-config"
if [[ -r routing-config/filter-chain.conf ]]; then
  config_dir="$PWD/routing-config"
fi
[[ -s "$build_dir/viper_dsp_ladspa.so" && -x "$build_dir/viper-ctl" &&
   -r "$config_dir/filter-chain.conf" &&
   -r "$config_dir/filter-chain.conf.d/99-viper-smart.conf" ]] || {
  echo 'Missing source build or routing config; rerun cmake -S . -B build && cmake --build build' >&2
  exit 1
}
command -v pipewire >/dev/null || { echo 'pipewire executable missing' >&2; exit 1; }
[[ ${PIPEWIRE_DAEMON:-false} != true ]] || {
  echo 'PIPEWIRE_DAEMON=true: refusing to start the server rather than a client' >&2; exit 1;
}

# Prevent two instances of the unified backend, including detached/orphaned clients.
runtime=${XDG_RUNTIME_DIR:-/run/user/$(id -u)}
[[ -d $runtime ]] || { echo "Runtime directory $runtime missing" >&2; exit 1; }
exec 9>"$runtime/viperlinux-unified-v1.lock"
if ! flock -n 9; then
  echo 'ViPER for Linux backend already appears to be running. Use ./scripts/status.sh; do not launch a duplicate.' >&2
  exit 1
fi
# A small supervisor owns the actual PipeWire child's wait status.
# It and the child retain fd 9's instance lock until the client exits.

# Identify the actual compiled DSP/control/config so a future launcher can
# safely replace an outdated backend, even when installed from another tree.
backend_fingerprint=$("$build_dir/viper-ctl" --fingerprint)
# Retain the unified instance marker so existing control tools remain compatible. Discard
# PIPEWIRE_DAEMON; the client only connects to your existing PipeWire server.
exec env -u PIPEWIRE_DAEMON \
  VIPER_CLEAN_INSTANCE=viperlinux-unified-v1 \
  VIPER_BACKEND_FINGERPRINT="$backend_fingerprint" \
  LADSPA_PATH="$build_dir${LADSPA_PATH:+:$LADSPA_PATH}" \
  PIPEWIRE_CONFIG_DIR="$config_dir" \
  python3 src/viper_backend_supervisor.py --source-banner -- pipewire -c filter-chain.conf
