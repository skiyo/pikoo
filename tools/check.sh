#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
node_bin="${PIKOO_NODE:-$(command -v node || true)}"
python_bin="${PIKOO_CHECK_PYTHON:-python3}"
if [ ! -x "$node_bin" ] || [ "$("$node_bin" -p 'Number(process.versions.node.split(".")[0])')" -lt 24 ]; then
  echo 'Checks require Node.js 24 or newer.'; exit 1
fi
"$python_bin" tools/check-public-repo.py
"$python_bin" tools/check_docs.py
# The ordinary local check stays offline. CI and opt-in local runs also
# validate diagram grammar in a throwaway Node module directory.
if [[ "${GITHUB_ACTIONS:-false}" == true || "${PIKOO_CHECK_DIAGRAMS:-0}" == 1 ]]; then
  (
    diagrams="$(mktemp -d "${TMPDIR:-/tmp}/pikoo-diagrams.XXXXXXXX")"
    trap 'rm -rf "$diagrams"' EXIT
    npm install --ignore-scripts --no-fund --no-audit --no-save --prefix "$diagrams" mermaid@11.17.2 jsdom@26.1.0
    cp tools/check-diagrams.mjs "$diagrams/"
    "$node_bin" "$diagrams/check-diagrams.mjs"
  )
fi
echo 'Checking native audio/session core and eyes'
bash tools/test-body.sh
bash tools/test-storage.sh
bash tools/test-body-http.sh
bash tools/test-core.sh
bash tools/test-eyes.sh
echo 'Checking the enclosure assembly guide and phone setup page'
"$node_bin" --test hardware/enclosure/tests/guide.test.cjs firmware/tests/wifi_page.test.cjs
PIKOO_SANITIZE=1 bash tools/test-local-agent.sh --services
echo 'Checking Python tooling and training units (optional runtime tests may skip)'
"$python_bin" -m unittest discover -s tools -p 'test_*.py'
if [[ "${PIKOO_CHECK_TRAINING:-0}" == 1 ]]; then
  "$python_bin" -m unittest discover -s training -p 'test_*.py'
else
  echo 'Optional Python training suite skipped; set PIKOO_CHECK_TRAINING=1 with training/requirements.txt installed.'
fi
echo 'Software checks completed. This is not hardware or live-provider acceptance.'
