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
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -Ifirmware/boards firmware/tests/round_interaction_test.cpp -o firmware/build-host/round-interaction-test
firmware/build-host/round-interaction-test
