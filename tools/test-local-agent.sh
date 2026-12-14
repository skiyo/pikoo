#!/usr/bin/env bash
# Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ -z "${CJSON_SRC_DIR:-}" ]]; then
  : "${IDF_PATH:?Set IDF_PATH to the ESP-IDF 5.5 checkout for cJSON}"
fi
json="${CJSON_SRC_DIR:-$IDF_PATH/components/json/cJSON}"
if [[ ! -f "$json/cJSON.c" ]]; then
  echo "Set CJSON_SRC_DIR to a directory containing cJSON.c and cJSON.h" >&2
  exit 1
fi
out="$(mktemp -d "${TMPDIR:-/tmp}/pikoo-agent-test.XXXXXXXX")"
trap 'rm -rf "$out"' EXIT
crypto=()
if [[ -n "${OPENSSL_PREFIX:-}" ]]; then
  crypto=(-I"$OPENSSL_PREFIX/include" -L"$OPENSSL_PREFIX/lib" -Wl,-rpath,"$OPENSSL_PREFIX/lib")
fi
opts=(-O2 -Wall -Wextra -Werror)
if [[ "${PIKOO_SANITIZE:-0}" == 1 ]]; then
  opts+=(-fsanitize=address,undefined -g)
fi
"${CC:-cc}" "${opts[@]}" -Wno-deprecated-declarations -I"$json" -c "$json/cJSON.c" -o "$out/cJSON.o"
board="${PIKOO_SIM_BOARD:-waveshare-audio-v1.1}"
if [[ "${1:-}" == --examples ]]; then board=waveshare-audio-v1.1; fi
python3 tools/plugin_catalog.py --board "$board" --output "$out"
includes=(-I"$json" -I"$out" -Ifirmware -Ifirmware/core/include -Isdk/plugin/include
          -Ifirmware/plugins/body/include -Ifirmware/plugins/eyes/include)
objects=("$out/cJSON.o")
for unit in agent config backend http plugin; do
  "${CXX:-c++}" -std=c++17 "${opts[@]}" "${includes[@]}" -c \
    "firmware/core/pikoo_$unit.cpp" -o "$out/$unit.o"
  objects+=("$out/$unit.o")
done
if [[ "${1:-}" == --examples || "${1:-}" == --services ]]; then
  python3 tools/plugin_catalog.py --examples --board waveshare-audio-v1.1 --output "$out/examples"
  "${CXX:-c++}" -std=c++17 "${opts[@]}" -I"$out/examples" -Iexamples "${includes[@]}" \
    examples/plugins/run.cpp "${objects[@]}" -o "$out/examples/run"
  "$out/examples/run"
  if [[ "$board" == waveshare-audio-v1.1 && "$1" == --services ]]; then
    "${CXX:-c++}" -std=c++17 "${opts[@]}" "${includes[@]}" \
      firmware/simulator/round-stability.cpp "${objects[@]}" -o "$out/round-stability"
    "$out/round-stability"
  fi
  if [[ "$1" == --examples ]]; then exit 0; fi
fi
"${CXX:-c++}" -std=c++17 "${opts[@]}" "${includes[@]}" \
  firmware/simulator/local-agent.cpp firmware/plugins/eyes/eyes.cpp firmware/plugins/eyes/eyes_fast.cpp \
  "${objects[@]}" "${crypto[@]}" -lcrypto -o "$out/local-agent"
if [[ "${1:-}" == --services || "${1:-}" == --network ]]; then
  mode="$1"; shift
  "$out/local-agent" 0
  "${CXX:-c++}" -std=c++17 "${opts[@]}" "${includes[@]}" \
    firmware/simulator/services-host.cpp "${objects[@]}" -o "$out/services-host"
  if [[ "$mode" == --network ]]; then
    python3 tools/test-local-agent-network.py "$out/services-host" "$@"
  else
    board_tests=(Services.test_catalog_matches_board_manifests_and_both_provider_formats
                 Services.test_plugin_reconfiguration_removes_skills_and_tools)
    if [[ "$board" == esp32s3-core && $# -eq 0 ]]; then
      # Core has no Wi-Fi or audio, so it cannot run the connected provider fixtures.
      set -- "${board_tests[@]}"
    fi
    PIKOO_SIM_BOARD="$board" python3 tools/test-agent-services.py "$out/services-host" "$@"
    # Compile just the host adapter for the other profiles, sharing core objects.
    if [[ "$board" == waveshare-audio-v1.1 && $# -eq 0 ]]; then
      for variant in waveshare-dualeye-1.28 esp32s3-core; do
        python3 tools/plugin_catalog.py --board "$variant" --output "$out/$variant"
        "${CXX:-c++}" -std=c++17 "${opts[@]}" -I"$out/$variant" "${includes[@]}" \
          firmware/simulator/services-host.cpp "${objects[@]}" -o "$out/$variant/services-host"
        PIKOO_SIM_BOARD="$variant" python3 tools/test-agent-services.py "$out/$variant/services-host" \
          "${board_tests[@]}"
      done
    fi
  fi
else
  "$out/local-agent" "$@"
fi
