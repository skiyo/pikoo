#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p firmware/build-host
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror \
  -Ifirmware/plugins/eyes/include \
  firmware/plugins/eyes/eyes.cpp firmware/plugins/eyes/eyes_fast.cpp firmware/simulator/eyes-host.cpp \
  -o firmware/build-host/pikoo-eyes
