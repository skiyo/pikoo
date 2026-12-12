# Hi, Pikoo · December 11, 2026 bench candidate

**English** · [简体中文](MODEL_CARD.zh-CN.md)

This opt-in ESP32-S3 detector recognizes complete “Hi, Piku” and “Hi, Piko” calls. Standard builds use the [released model](../hi-pikoo/README.md). The candidate is for [non-commercial evaluation](LICENSE.md). ESP32-S3 memory allocation, real-time inference alongside other plugins, fresh adult and child calls and the 72-hour device run remain open.

To compare this candidate with the standard model, record the board, firmware commit, `wake_model_sha` and `wake_policy_sha` from [device diagnostics](../../docs/firmware.md). Keep these trial results separate from [Agent execution tests](../../docs/release.md).

## Try an Audio Board build

Activate ESP-IDF 5.5.5 and run from the repository root. Use a dedicated output directory. This command only builds the firmware.

```sh
PIKOO_ALLOW_TRIAL_WAKE=1 PIKOO_BUILD_DIR="$PWD/firmware/build-wake-trial" \
  bash tools/build-device.sh --board waveshare-audio-v1.1 \
  "$PWD/models/hi-pikoo-20261211/hi_pikoo.tflite"
```

The build reads [wake-policy.json](wake-policy.json) beside the 516,016-byte INT8 model. The 16 kHz frontend supplies three 40-bin feature frames every 30 ms. A single detector triggers when the three most recent probabilities average at least **679/768**. Keep the exact threshold. The trial flag and false release qualification fields reflect the outstanding device and population tests.

## Frozen regression

Training and development used separate voice groups. The final update introduced 192 training voices with 48 additional development voices. The model and threshold were frozen on development data before scoring. Two host TFLite Micro runs matched on a reused fixed regression. The 360 clips comprise 60 synthetic targets and 300 negatives.

| Measure | Result |
|---|---|
| Recall | 60/60, including 30/30 per pronunciation |
| Precision | 60/62 (96.77%) |
| False triggers | 2/122 near phrases, 0/28 incomplete, 0/90 ordinary English, 0/60 environmental |
| Trigger time after annotated end | p95 220.5 ms, zero early or late events |
| Continuous English | 0 in the first 8 hours and 0 across 15.38 hours |

Both strict false triggers came from “Hi Biku” or “Hi Biko” variants. The regression counts those as negatives. A valid first trigger falls between 120 ms before and 800 ms after the annotated end.

Two original Audio Board recordings from one speaker triggered in both runs. These calls were reserved for acceptance. Varying leading silence from 0 to 29 ms in 1 ms increments yielded 25/30 hits for the ordinary call and 19/30 for the drawn-out call. These trials reuse the same two clips. On a separate synthetic development panel, adding a 160 ms pause after “Hi” yielded 344/384 hits. Placing it after “Pi” yielded 204/384. Expect sensitivity to timing and syllable breaks.

[Aggregate results](bench.json) · [Checksums](SHA256SUMS) · [Sources](ATTRIBUTION.md) · [Permission](PERMISSION.md)
