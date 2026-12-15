#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash tools/build-eyes.sh
snapshot="$(mktemp "${TMPDIR:-/tmp}/pikoo-eyes.XXXXXXXX")"
trap 'rm -f "$snapshot"' EXIT
firmware/build-host/pikoo-eyes --snapshot 3 1000 "$snapshot"
# P6 header followed by two 240 x 240 RGB panels, side by side.
test "$(head -n 3 "$snapshot")" = "$(printf 'P6\n480 240\n255')"
test "$(wc -c < "$snapshot")" -eq $((15 + 480 * 240 * 3))
if firmware/build-host/pikoo-eyes --snapshot 3bad 1000 "$snapshot"; then
  echo "Invalid state accepted" >&2
  exit 1
fi

cxx=("${CXX:-c++}" -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined
     -Ifirmware/plugins/eyes/include)
eyes=(firmware/plugins/eyes/eyes.cpp firmware/simulator/eyes-core.test.cpp)
"${cxx[@]}" "${eyes[@]}" -o firmware/build-host/test-eyes
ASAN_OPTIONS=detect_leaks=0 firmware/build-host/test-eyes
"${cxx[@]}" -DPIKOO_EYES_FAST_TEST "${eyes[@]}" firmware/plugins/eyes/eyes_fast.cpp \
  -o firmware/build-host/test-eyes-fast
ASAN_OPTIONS=detect_leaks=0 firmware/build-host/test-eyes-fast
"${cxx[@]}" firmware/simulator/board-mapping.test.cpp -o firmware/build-host/test-board-mapping
ASAN_OPTIONS=detect_leaks=0 firmware/build-host/test-board-mapping
