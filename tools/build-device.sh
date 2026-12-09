#!/bin/bash
set -euo pipefail
umask 077
root="$(cd "$(dirname "$0")/.." && pwd)"
board=waveshare-dualeye-1.28
display=
audio=
touch=
rgb=
sd=
wifi=
button=
volume=
wake=
camera=
while [[ ${1:-} == --* ]]; do
  case "$1" in
    --board)
      board="${2:?Specify the board name}"
      shift 2 ;;
    --wifi) wifi=ON; shift ;;
    --no-wifi) wifi=OFF; shift ;;
    --no-camera) camera=OFF; shift ;;
    --no-button) button=OFF; shift ;;
    --no-volume) volume=OFF; shift ;;
    --no-wake) wake=OFF; shift ;;
    --no-display) display=OFF; touch=OFF; camera=OFF; shift ;;
    --no-touch) touch=OFF; shift ;;
    --no-rgb) rgb=OFF; shift ;;
    --no-sd) sd=OFF; shift ;;
    --no-audio) audio=OFF; volume=OFF; wake=OFF; shift ;;
    *) echo "Unknown build option: $1" >&2; exit 1 ;;
  esac
done
settings=()
for feature in wifi button audio volume wake display touch rgb sd camera; do
  if [[ -n "${!feature}" ]]; then settings+=(--setting "$feature=${!feature}"); fi
done
resolved="$(python3 "$root/tools/hardware_profiles.py" --board "$board" ${settings[@]+"${settings[@]}"})"
read -r build_name default_model wifi button audio volume wake display touch rgb sd camera <<< "$resolved"
if [[ $# -gt 1 || ( "$wake" == OFF && $# != 0 ) ]]; then
  echo 'A positional model path is supported only for wake builds.' >&2
  exit 1
fi
model=
policy_args=(-DPIKOO_WAKE_POLICY=)
trial_args=(-DPIKOO_WAKE_ALLOW_TRIAL=OFF)
veto_args=(-DPIKOO_WAKE_VETO=OFF)
if [[ "$wake" == ON ]]; then
  model="${1:-${PIKOO_WAKE_MODEL:-}}"
  if [[ -z "$model" && "$default_model" == hi-pikoo ]]; then
    model="$root/models/hi-pikoo/hi_pikoo.tflite"
  fi
  if [ -z "$model" ] || [ ! -f "$model" ]; then
    echo 'Provide an absolute path to an authorized wake model: tools/build-device.sh /private/model.tflite' >&2
    exit 1
  fi
fi
if [ -z "${IDF_PATH:-}" ]; then echo 'Activate ESP-IDF 5.5.5 first.' >&2; exit 1; fi
case "$(idf.py --version)" in
  'ESP-IDF v5.5.5'*) ;;
  *) echo 'This board baseline requires ESP-IDF 5.5.5.' >&2; exit 1 ;;
esac
if [[ "$wake" == ON ]]; then
  model="$(cd "$(dirname "$model")" && pwd)/$(basename "$model")"
  policy="${PIKOO_WAKE_POLICY:-$(dirname "$model")/wake-policy.json}"
  policy_args=(-DPIKOO_WAKE_POLICY=)
  trial_args=(-DPIKOO_WAKE_ALLOW_TRIAL=OFF)
  if [ "${PIKOO_ALLOW_TRIAL_WAKE:-0}" = 1 ]; then trial_args=(-DPIKOO_WAKE_ALLOW_TRIAL=ON); fi
  if [ -f "$policy" ]; then
    policy_args=("-DPIKOO_WAKE_POLICY=$policy")
  elif [ -n "${PIKOO_WAKE_POLICY:-}" ] || [ "$(basename "$model")" = hi_pikoo.tflite ]; then
    echo 'Hi Pikoo builds require a matching frozen wake-policy.json.' >&2; exit 1
  fi
  veto_args=(-DPIKOO_WAKE_VETO=OFF)
  if [ -n "${PIKOO_WAKE_VETO_PACK:-}" ]; then
    if [ ! -f "$PIKOO_WAKE_VETO_PACK" ]; then echo 'Missing private verifier pack.' >&2; exit 1; fi
    veto_pack="$(cd "$(dirname "$PIKOO_WAKE_VETO_PACK")" && pwd)/$(basename "$PIKOO_WAKE_VETO_PACK")"
    veto_args=(-DPIKOO_WAKE_VETO=ON "-DPIKOO_WAKE_VETO_MODELS=$veto_pack" "-DPIKOO_WAKE_VETO_CUTOFF=${PIKOO_WAKE_VETO_CUTOFF:-0.5}")
  fi
fi
build_dir="${PIKOO_BUILD_DIR:-$root/firmware/build-$build_name}"
case "$build_dir" in /*) ;; *) build_dir="$root/firmware/$build_dir" ;; esac
mkdir -p "$build_dir"
build_dir="$(cd "$build_dir" && pwd)"
cd "$root/firmware"
build_args=(-DPIKOO_BOARD="$board" -DPIKOO_WIFI="${wifi:-OFF}" -DPIKOO_BUTTON="${button:-OFF}" -DPIKOO_VOLUME="${volume:-OFF}" -DPIKOO_WAKE="$wake" -DPIKOO_DISPLAY="${display:-OFF}" -DPIKOO_AUDIO="${audio:-OFF}" -DPIKOO_TOUCH="${touch:-OFF}" -DPIKOO_RGB="${rgb:-OFF}" -DPIKOO_SD="${sd:-OFF}" -DPIKOO_CAMERA="${camera:-OFF}" -DPIKOO_CAMERA_DIAGNOSTIC=OFF -B "$build_dir" -DSDKCONFIG="$build_dir/sdkconfig" -DPIKOO_WAKE_MODEL="$model" -DPIKOO_WAKE_MAX_BYTES="${PIKOO_WAKE_MAX_BYTES:-524288}" -DPIKOO_AUDIO_CAPTURE_BENCHMARK=OFF -DPIKOO_WAKE_BENCHMARK=OFF -DPIKOO_COMMAND_BENCHMARK=OFF -DPIKOO_VOLUME_BOOT_UPGRADE=OFF "${veto_args[@]}" "${policy_args[@]}" "${trial_args[@]}")
build_args+=(-DPIKOO_AGENT_TRACE=OFF)
if [ -n "${PIKOO_FIRMWARE_VERSION:-}" ]; then build_args+=("-DPROJECT_VER=$PIKOO_FIRMWARE_VERSION"); fi
idf.py "${build_args[@]}" build
