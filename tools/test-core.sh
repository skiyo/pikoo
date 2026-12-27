#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p firmware/build-host

run_native_test() {
  local binary="firmware/build-host/$1"
  shift
  "${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g \
    "$@" -o "$binary"
  "$binary"
}

run_native_test core-test -Ifirmware/core/include -Ifirmware/plugins/eyes/include \
  -Ifirmware/plugins/button/include -Ifirmware/plugins/audio/include \
  -Ifirmware/plugins/volume/include firmware/tests/core_test.cpp
run_native_test playback-jitter-test -Ifirmware/core/include firmware/tests/playback_jitter_test.cpp
run_native_test live-media-test -Ifirmware/core/include firmware/tests/live_media_test.cpp
run_native_test live-buffers-test -Ifirmware/core/include firmware/tests/live_buffers_test.cpp
run_native_test live-frames-test -Ifirmware/core/include -Ifirmware/platform/esp32/main firmware/tests/live_frames_test.cpp
run_native_test live-screen-test -DPIKOO_LIVE_VIDEO=1 -Ifirmware/plugins/display firmware/tests/live_screen_test.cpp
run_native_test snapshot-test -pthread -Ifirmware/core/include -Ifirmware/plugins/camera firmware/tests/live_snapshot_test.cpp
run_native_test live-keys-test -Ifirmware/core/include -Ifirmware/plugins/button/include firmware/tests/live_keys_test.cpp
run_native_test websocket-frame-test -Ifirmware/core/include firmware/tests/websocket_frame_test.cpp
run_native_test wake-decision-test -Ifirmware/plugins/wake/include firmware/tests/wake_decision_test.cpp
run_native_test rgb-ring-test -Ifirmware/plugins/rgb firmware/tests/rgb_ring_test.cpp

for profile in waveshare-audio-v1.1 simulator-gpio-camera; do
  generated="firmware/build-host/$profile"
  profile_args=()
  if [[ "$profile" == simulator-gpio-camera ]]; then
    profile_args=(--simulate --profiles firmware/simulator/profiles)
  fi
  python3 tools/hardware_profiles.py --board "$profile" --output "$generated" ${profile_args[@]+"${profile_args[@]}"}
  run_native_test "$profile/interaction-test" \
    -I"$generated" -Ifirmware/platform/esp32/main -Isdk/plugin/include \
    -Ifirmware/plugins/interaction -Ifirmware/plugins/camera -Ifirmware/plugins/button/include \
    firmware/tests/round_interaction_test.cpp
done

run_native_test lcd147-test -Ifirmware/plugins/display firmware/tests/lcd147_test.cpp
run_native_test session-trace firmware/simulator/session-trace.cpp
