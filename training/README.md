# Train and evaluate Hi Pikoo

**English** | [简体中文](README.zh-CN.md) · [Documentation](../docs/README.md)

Start with the [model card](../models/hi-pikoo/MODEL_CARD.md). Record splits, detector revision, threshold, false triggers per hour and missed positives. The current Audio Board uses K1 to call. Detector tests are local only. Check the [event source](../docs/stability.md) before attributing a call to the detector.

Label the board and build before comparing wake rates. The [public Audio Board ZIP](../docs/quick-install.md) omits the detector. K1 video sampling and silent USB card tests produce no microphone examples and cannot measure false wake rates.

## Choose the experiment

| Question | What to use | Evidence to keep |
|---|---|---|
| Does the bundled detector run on this board? | [Board build and model identity](../models/hi-pikoo/README.md) | Model and policy hashes, memory allocation and timing on that board. |
| Does it detect a phrase reliably? | Frozen weights, held-out speakers and uninterrupted negative audio | Recall by group, false activations per hour, latency and the sample counts. |
| Can I train a compatible detector? | Authorized private data and the training pipeline below | Separate train, development and test speakers, provenance, INT8 export and matching policy. |

Real child speech remains an [open validation item](../models/hi-pikoo/MODEL_CARD.md). Keep family recordings, identifying metadata and consent records outside the repository. Report aggregate results and label synthetic samples separately.

The [bundled detector](../models/hi-pikoo/README.md) is ready for local builds. A public checkpoint and the original recordings are unavailable. Use this pipeline with your own authorized material to train a compatible model or measure the frozen detector. A new run will not reproduce the bundled weights byte for byte.

## Environment

Use Python 3.11 in a separate environment. Run commands from the repository root. The CMake target needs the managed components from a completed [voice board build](../docs/getting-started.md). Use a fresh private directory for all inputs and outputs.

```sh
python3.11 -m venv .venv
. .venv/bin/activate
python -m pip install -r training/requirements.txt
python -m unittest discover -s training -p 'test_*.py'
WORK="$HOME/.config/pikoo/lab"
mkdir -p "$WORK"
chmod 700 "$WORK"
MODEL=models/hi-pikoo/hi_pikoo.tflite
python training/check_esp32_model.py --model "$MODEL" --output "$WORK/static.json"
cmake -S training/micro_check -B "$WORK/micro"
cmake --build "$WORK/micro" -j 2
MICRO="$WORK/micro/pikoo_micro_check"
"$MICRO" "$MODEL"
```

The static checker inspects model size, tensors and operators. The host Micro runtime allocates a 256 KiB arena and probes state resets. A failure here calls for checking the exact model, pinned components and runtime versions. Measure actual ESP32-S3 memory and timing on the board.

## Evaluate the included detector

Prepare `test.json` as an array of distinct clips. Each row has a relative `path` to a mono PCM16 WAV at 16 or 24 kHz, a `sha256` of the file, `split` set to `test` and numeric `label` 1 or 0. For a target include `completion_ms` measured from clip start and an optional `cohort` such as `piku`. Include negatives such as incomplete phrases, near phrases, ordinary speech and room noise. Never tune on TEST.

```sh
python training/evaluate.py --manifest "$WORK/test.json" --micro-check "$MICRO" --output "$WORK/metrics.json"
```

The evaluator uses the frozen three-step mean and exact threshold. It compares three reset traces and reports per-cohort hits, negative clips with any trigger, early activations and p95 latency. Keep the report private. A passing host sample cannot establish population recall or device acceptance. [Known limits](../models/hi-pikoo/MODEL_CARD.md)

## Train with admitted data

1. Establish provenance, consent, retention and permitted use. Reserve speakers and waveform hashes across TRAIN, validation and TEST. Keep family, evaluation-only and protected samples out of training. [Isolation checks](wake_test_isolation.py) · [Review](hi_pikoo_review.py) · [Admission](hi_pikoo_admit.py)
2. Save the contract below as `target.json` before preparing labels. For offline ASR review on Apple Silicon use [separate dependencies](requirements-local-audio.txt) and a local ASR model. Confirm pronunciation independently. Inspect the quarantine output before proceeding.

```json
{"target":"hi-piku-piko-v2","accepted_names":["piku","piko"],"declared_before_corpus_training":true}
```

3. Prepare `admitted.json` from the admission tool, `background.json` with eligible background metadata and `protected.json` with the `audio_sha256` registry. Keep the referenced files relative to their manifests. Use a clean checkout of the pinned microWakeWord source.

```sh
git clone https://github.com/OHF-Voice/micro-wake-word.git "$WORK/upstream"
git -C "$WORK/upstream" checkout 4665173cd35f1cff9a61e06fc427f124766c488e
python training/hi_pikoo_admit.py --help
python training/hi_pikoo_train.py --manifest "$WORK/admitted.json" --background-manifest "$WORK/background.json" \
  --protected-hashes "$WORK/protected.json" --target-contract "$WORK/target.json" \
  --upstream "$WORK/upstream" --output "$WORK/comparison"
python training/hi_pikoo_verify.py --comparison "$WORK/comparison" --micro-check "$MICRO" --freeze-output "$WORK/frozen"
```

4. Training checks source isolation, exports stateful INT8 and compares sequence and streaming outputs. Verification uses TRAIN fixtures and development data. If no eligible candidate survives, inspect the comparison report and leave TEST sealed. For fresh independent testing, [review](hi_pikoo_sealed_review.py) before [scoring](hi_pikoo_sealed_score.py). Retain consumption markers.

## Board checks

From an ESP-IDF shell, `bash tools/build-device.sh --board waveshare-dualeye-1.28 --wake-benchmark` builds a dedicated synthetic diagnostic in `firmware/build-wake-benchmark`. It drives the display with the microphone, amplifier and network off. Record `wake_bench` allocation status, arena use, 600 measured steps, p99, maximum and steps over 30 ms. For each production profile also test capture, playback, environmental false wakes and simultaneous plugins with the normal build. See [diagnostic trials](../tools/wake-trials.py) and [USB controls](../docs/firmware.md).
