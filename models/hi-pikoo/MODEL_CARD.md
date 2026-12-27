# Hi Pikoo model card

**English** | [简体中文](MODEL_CARD.zh-CN.md) · [Documentation](../../docs/README.md)

## Intended use

Start a conversation by keyword on DualEye when local wake is enabled. Audio Board uses K1 for calls and can run local detector tests in a source build with wake support. The public round-board ZIP and Core omit this model. The intended audience includes children, but the [policy](wake-policy.json) records `real_child_accepted: false`. There is no validated child-specific accuracy figure. Provide a [physical button](../../docs/hardware-profiles.md) as another way to start a session. A trigger cannot authorize a tool or establish a person's identity.

## Input and decision

This INT8 detector recognizes a complete “Hi, Piku” or “Hi, Piko” wake phrase on ESP32-S3. Its output is a trigger, with no speaker identification or speech transcription.

| Property | Value |
|---|---|
| File | `hi_pikoo.tflite` · 516,016 B · 8,272 B below 512 KiB |
| SHA256 | `ec3cb64b839d4761bc70189ed59886e2a0b81cf5cad5baa0bb800f534590a48f` |
| [Policy](wake-policy.json) | 16 kHz mono, 30 ms windows, 10 ms hop, three 40-bin frames per inference |
| Trigger | Mean of the last three probabilities ≥ **679/768**. Keep the full threshold. |

## Evaluation and limits

Training and development speakers were separated. The detector and threshold were fixed before scoring. Two host TFLite Micro runs agreed on a reused regression set of 60 synthetic targets and 300 negatives. A valid first trigger is between 120 ms before and 800 ms after the annotated end.

| Measure | Result |
|---|---|
| Recall | 60/60, 30/30 per pronunciation |
| Precision | 60/62 (96.77%) |
| False triggers | 2/122 near phrases, 0/28 fragments, 0/90 ordinary English, 0/60 environmental clips |
| Latency | p95 220.5 ms after the end, no early or late triggers |
| Continuous English | 0 in 15.38 hours |

“Hi Biku” and “Hi Biko” variants caused the two false positives. Two Audio Board recordings from one speaker both triggered. Shifting the same recordings by 0–29 ms gave 25/30 and 19/30 hits. A 160 ms pause after “Hi” gave 344/384 synthetic hits and a pause after “Pi” gave 204/384. Timing and syllable breaks affect recall.

The policy keeps development, formal, sealed TEST, child and release qualification false. Validate PSRAM allocation, sustained 30 ms inference under plugin load, fresh adult and child speech and a 72-hour device run independently. Raw data and a matching checkpoint are unavailable in this repository.

[Build](README.md) · [Evaluation](../../training/README.md) · [Sources](ATTRIBUTION.md) · [Terms](LICENSE.md) · [Permission](PERMISSION.md)
