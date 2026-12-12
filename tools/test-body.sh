#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
: "${IDF_PATH:?Set IDF_PATH for cJSON}"
json="${CJSON_SRC_DIR:-$IDF_PATH/components/json/cJSON}"
out="$(mktemp -d "${TMPDIR:-/tmp}/pikoo-body-test.XXXXXXXX")"
trap 'rm -rf "$out"' EXIT
opts=(-O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined)
cc "${opts[@]}" -Wno-deprecated-declarations -I"$json" -c "$json/cJSON.c" -o "$out/json.o"
c++ -std=c++17 "${opts[@]}" -I"$json" -Ifirmware/core/include -Ifirmware/plugins/eyes/include -Ifirmware/plugins/body/include -Isdk/plugin/include \
 firmware/tests/body_test.cpp firmware/core/pikoo_agent.cpp firmware/core/pikoo_config.cpp firmware/core/pikoo_backend.cpp firmware/core/pikoo_plugin.cpp firmware/core/pikoo_http.cpp "$out/json.o" -o "$out/test-body"
"$out/test-body"
c++ -std=c++17 "${opts[@]}" -I"$json" -Ifirmware/core/include -Isdk/plugin/include \
 -Ifirmware/tests/http_stubs -Ifirmware/platform/esp32/main firmware/platform/esp32/main/agent_storage.cpp \
 firmware/tests/agent_v3_test.cpp firmware/core/pikoo_agent.cpp firmware/core/pikoo_config.cpp firmware/core/pikoo_backend.cpp firmware/core/pikoo_plugin.cpp firmware/core/pikoo_http.cpp "$out/json.o" -o "$out/test-v3"
"$out/test-v3"
