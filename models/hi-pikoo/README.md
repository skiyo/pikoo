# Hi Pikoo · on-device wake detection

**English** | [简体中文](README.zh-CN.md) · [Documentation](../../docs/README.md)

For a call you did not request, capture [session evidence](../../docs/stability.md) before changing the threshold. A keyword event identifies the detector path. Local diagnostics, recorded playback and on-device child speech tests each cover different conditions. Check the [model card](MODEL_CARD.md) before interpreting a result.

Say **“Hi, Pikoo”** in one breath using “Hi, Piku” or “Hi, Piko”. The [plugin](../../firmware/plugins/wake/) listens on an enabled [DualEye](../../docs/dualeye.md) in unmuted standby. [Audio Board](../../docs/audio-board.md) uses K1 to call and permits only explicit local wake tests. Core omits the model.

The [public round-board package](../../docs/quick-install.md) is built with `--no-wake`. It contains neither this detector nor its runtime. A successful media test on that package says nothing about keyword accuracy. Use the [training guide](../../training/README.md) for a detector evaluation.

## From sound to a conversation

1. The microphone supplies 16 kHz mono audio. The feature extractor advances a 30 ms window by 10 ms at a time.
2. The streaming INT8 [detector](hi_pikoo.tflite) consumes three 40-bin frames every 30 ms. The [policy](wake-policy.json) compares the mean of three consecutive output scores with `679/768`.
3. A match on DualEye can request a [voice session](../../docs/conversation-lifecycle.md). An Audio Board test reports the match locally. The model cannot transcribe speech or determine who spoke.

Try BOOT on DualEye for manual wake. On Audio Board hold K1 for one second. This can start a paid video call. Synthetic tests do not establish recall for children. [Model card](MODEL_CARD.md)

## Build and check

Check the model file together with its matching policy. The model checksum identifies the weights. The policy supplies the frontend settings, rolling window and decision threshold.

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
