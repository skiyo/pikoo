#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
cd "$(dirname "$0")/.."
out="$(mktemp -d "${TMPDIR:-/tmp}/pikoo-storage-test.XXXXXXXX")"
trap 'rm -rf "$out"' EXIT
j="${CJSON_SRC_DIR:-$IDF_PATH/components/json/cJSON}"
cc -O2 -I"$j" -c "$j/cJSON.c" -o "$out/json.o"
flags=(-std=c++17 -pthread -O2 -Wall -Wextra -Werror -Ifirmware -Ifirmware/core/include -Isdk/plugin/include -I"$j")
if [[ -n "${OPENSSL_PREFIX:-}" ]]; then
 flags+=(-I"$OPENSSL_PREFIX/include" -L"$OPENSSL_PREFIX/lib" -Wl,-rpath,"$OPENSSL_PREFIX/lib")
fi
c++ "${flags[@]}" firmware/tests/storage_test.cpp firmware/core/pikoo_{store,files,agent,backend,config,http}.cpp \
  "$out/json.o" -lsqlite3 -lcrypto -o "$out/test"
"$out/test" "$out"
c++ "${flags[@]}" firmware/tests/file_index_test.cpp -lcrypto -o "$out/index"
"$out/index" "$out"
