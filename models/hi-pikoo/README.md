# Hi Pikoo wake model

**English** | [简体中文](README.zh-CN.md)

This directory contains the local full-phrase “Hi, Pikoo” wake artifacts. Dialogue inference is provided by configured external services; these files do not contain a conversational language model.

| File | Use |
|---|---|
| `hi_pikoo.tflite` | Quantized streaming inference model embedded by firmware |
| `checkpoint.weights.h5` | Training weights; requires the matching Python architecture |
| `model-config.json` | Checkpoint architecture/configuration metadata |
| `wake-policy.json` | Frozen frontend/decision policy bound to the model hash |
| `SHA256SUMS` | Integrity checks for distributed files |
| `MODEL_CARD.md` | Input/output contract, measurements and limitations |
| `LICENSE.md`, `ATTRIBUTION.md`, `PERMISSION.md` | Model terms, sources and publication record |

Clone the repository and run `shasum -a 256 -c SHA256SUMS` on macOS or `sha256sum -c SHA256SUMS` on Linux in this directory. Git LFS is unnecessary. Use the matching model and policy. If a digest fails, obtain both files from the same commit before building.

[Agent 3.0 board builds](../../docs/hardware-profiles.md) use this model for standard wake-enabled CI images. The [December trial](../hi-pikoo-20261211/MODEL_CARD.md) is opt-in. Confirm the embedded model and policy using `wake_model_sha` and `wake_policy_sha` in [USB diagnostics](../../docs/firmware.md).

To build firmware, follow [Quick start](../../docs/getting-started.md). To reconstruct or train a network, read [Training](../../training/README.md) and the [model card](MODEL_CARD.md). Checkpoint metadata includes descriptive fields; do not blindly pass every JSON key as a constructor argument.

The model artifact has its own version, independent of the Pikoo application version. Weights and model-containing firmware retain non-commercial terms; source code uses Apache-2.0. Raw datasets and private recordings are not included. A published checkpoint does not imply that all natural-speaker or endurance acceptance targets have been established.
