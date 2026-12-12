# Hi Pikoo · on-device wake detection

**English** | [简体中文](README.zh-CN.md)

Say **“Hi, Pikoo”** as one phrase. The detector accepts the Piku and Piko pronunciations. It runs locally on Audio Board and DualEye. Core omits it.

## Build and check

With ESP-IDF 5.5.5 active, run from the repository root. Choose the board that matches your hardware.

```sh
(cd models/hi-pikoo && shasum -a 256 -c SHA256SUMS)
bash tools/build-device.sh --board waveshare-audio-v1.1
python tools/wake_distribution.py --board waveshare-audio-v1.1 --build firmware/build-audio
bash tools/build-device.sh --board waveshare-dualeye-1.28
python tools/wake_distribution.py --board waveshare-dualeye-1.28 --build firmware/build-dualeye
```

Compare `model_sha256` and `policy_sha256` with `wake_model_sha` and `wake_policy_sha` in USB `status`. A missing file, bad threshold or mismatched digest blocks the build. Recover the pair from the same source revision. [Install and test](../../docs/getting-started.md)

## Supply your own detector

Use an authorized, compatible INT8 model and adjacent `wake-policy.json` in a private directory. Supply an absolute model path as the last argument. `PIKOO_WAKE_POLICY` can point to a separate policy. Custom weights require a matching SHA256, frozen target, frontend fingerprint and a passing development evaluation. Check the [validator](../../tools/check_wake_policy.py), [training pipeline](../../training/README.md) and device memory budget before flashing.

```sh
PIKOO_BUILD_DIR=build-custom bash tools/build-device.sh --board waveshare-audio-v1.1 /absolute/private/detector.tflite
```

The included weights are for **non-commercial use**. No public training checkpoint or speech corpus is included. CI checks both voice images and keeps the binaries private.

[Model card](MODEL_CARD.md) · [Terms](LICENSE.md) · [Sources](ATTRIBUTION.md) · [Permission](PERMISSION.md) · [Checksums](SHA256SUMS)
