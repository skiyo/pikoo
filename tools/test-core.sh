#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p firmware/build-host
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -Ifirmware/core/include -Ifirmware/plugins/eyes/include -Ifirmware/plugins/button/include -Ifirmware/plugins/audio/include -Ifirmware/plugins/volume/include firmware/tests/core_test.cpp -o firmware/build-host/core-test
firmware/build-host/core-test
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -Ifirmware/core/include firmware/tests/playback_jitter_test.cpp -o firmware/build-host/playback-jitter-test
firmware/build-host/playback-jitter-test
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -Ifirmware/plugins/wake/include firmware/tests/wake_replay_test.cpp -o firmware/build-host/wake-replay-test
firmware/build-host/wake-replay-test
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -Ifirmware/core/include firmware/tests/websocket_frame_test.cpp -o firmware/build-host/websocket-frame-test
firmware/build-host/websocket-frame-test
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -Ifirmware/plugins/wake/include firmware/tests/wake_decision_test.cpp -o firmware/build-host/wake-decision-test
firmware/build-host/wake-decision-test
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -Ifirmware/plugins/rgb firmware/tests/rgb_ring_test.cpp -o firmware/build-host/rgb-ring-test
firmware/build-host/rgb-ring-test
for profile in waveshare-audio-v1.1 simulator-gpio-shutter; do
  generated="firmware/build-host/$profile"
  profile_args=()
  if [[ "$profile" == simulator-gpio-shutter ]]; then
    profile_args=(--simulate --profiles firmware/simulator/profiles)
  fi
  python3 tools/hardware_profiles.py --board "$profile" --output "$generated" ${profile_args[@]+"${profile_args[@]}"}
  "${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g \
    -I"$generated" -Ifirmware/platform/esp32/main -Isdk/plugin/include \
    -Ifirmware/plugins/interaction -Ifirmware/plugins/camera -Ifirmware/plugins/button/include \
    firmware/tests/round_interaction_test.cpp -o "$generated/interaction-test"
  "$generated/interaction-test"
done

"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g \
  -Ifirmware/plugins/display firmware/tests/lcd147_test.cpp -o firmware/build-host/lcd147-test
firmware/build-host/lcd147-test
