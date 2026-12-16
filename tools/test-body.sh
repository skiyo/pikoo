#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
: "${IDF_PATH:?Set IDF_PATH for cJSON}"
json="${CJSON_SRC_DIR:-$IDF_PATH/components/json/cJSON}"
out="$(mktemp -d "${TMPDIR:-/tmp}/pikoo-body-test.XXXXXXXX")"
trap 'rm -rf "$out"' EXIT
opts=(-O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined)
"${CC:-cc}" "${opts[@]}" -Wno-deprecated-declarations -I"$json" -c "$json/cJSON.c" -o "$out/json.o"

# Share the same sanitized Agent objects across the controller and storage tests.
cxx=("${CXX:-c++}" -std=c++17 "${opts[@]}" -I"$json" -Ifirmware/core/include -Isdk/plugin/include)
objects=("$out/json.o")
for unit in agent config backend plugin http; do
  "${cxx[@]}" -c "firmware/core/pikoo_$unit.cpp" -o "$out/$unit.o"
  objects+=("$out/$unit.o")
done

"${cxx[@]}" -Ifirmware/plugins/eyes/include -Ifirmware/plugins/body/include \
  firmware/tests/body_test.cpp "${objects[@]}" -o "$out/test-body"
"$out/test-body"
"${cxx[@]}" -Ifirmware/platform/esp32/main -Ifirmware/plugins/camera \
  -Ifirmware/plugins/interaction -Ifirmware/plugins/display firmware/tests/parallel_vision_test.cpp \
  "${objects[@]}" -o "$out/test-parallel-vision"
"$out/test-parallel-vision"
"${cxx[@]}" -Ifirmware/tests/http_stubs -Ifirmware/platform/esp32/main \
  firmware/platform/esp32/main/agent_storage.cpp firmware/tests/agent_v3_test.cpp \
  "${objects[@]}" -o "$out/test-v3"
"$out/test-v3"

# The host double supplies only the IDF calls used by the real Wi-Fi driver.
mkdir -p "$out/idf/lwip" "$out/idf/mbedtls"
for h in esp_err esp_check esp_event esp_netif esp_netif_sntp esp_timer esp_wifi \
         esp_http_server esp_random lwip/sockets mbedtls/platform_util; do
  : > "$out/idf/$h.h"
done
"${cxx[@]}" -I"$out/idf" -Ifirmware/plugins/wifi -Ifirmware/plugins/display \
  firmware/tests/wifi_test.cpp "${objects[@]}" -o "$out/test-wifi"
"$out/test-wifi"
