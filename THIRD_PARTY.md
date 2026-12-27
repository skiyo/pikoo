# Third-party sources and licenses

**English** | [简体中文](THIRD_PARTY.zh-CN.md) · [Documentation](docs/README.md)

## What ships with each build

[Agent Core](firmware/core/README.md) and [hardware plugins](firmware/plugins/README.md) use the dependencies selected for that board. The Core and public Audio Board ZIPs include component notices and omit the wake detector. Both default voice builds from source embed [Hi Pikoo](models/hi-pikoo/LICENSE.md) by default. Refer to its separate non-commercial terms and [attribution](models/hi-pikoo/ATTRIBUTION.md) before reusing weights. [Distribution rules](docs/release.md)

The [board profile](docs/hardware-profiles.md) selects the hardware dependencies. The [model card](models/hi-pikoo/MODEL_CARD.md) identifies the detector included in wake-enabled builds.

## Software inventory

Use the [board lockfiles](firmware/boards) and [training requirements](training/requirements.txt) to match the selected build.

| Component and source | Version / revision | Used for / relationship | License |
|---|---|---|---|
| [ESP-IDF](https://github.com/espressif/esp-idf/tree/v5.5.5) | 5.5.5 / `b774170ff46c393eeb5e495ea37936038d3f4f4f` | Firmware framework dependency | Apache-2.0 for framework; bundled third-party components have separate terms |
| [ESP-SR](https://github.com/espressif/esp-sr) | 2.5.3 | AFE/AEC dependency; built-in WakeNet disabled | ESPRESSIF MIT License, with ESPRESSIF-product limitation; not generic MIT or Pikoo Apache-2.0 |
| [ESP-TFLite-Micro](https://github.com/espressif/esp-tflite-micro) | 1.4.1 | Embedded INT8 inference dependency | Apache-2.0 plus retained third-party notices |
| [microWakeWord](https://github.com/OHF-Voice/micro-wake-word) | `4665173cd35f1cff9a61e06fc427f124766c488e` | Separately installed training code; not copied wholesale into this repository | Apache-2.0; model/data terms are separate |
| [pymicro-features](https://github.com/rhasspy/pymicro-features/tree/96bd69cfad79aa67697e176570d3dd87052c3def) / TensorFlow microfrontend | Copied source revision `96bd69cfad79aa67697e176570d3dd87052c3def`; Python package 2.0.2 | Vendored `pikoo_features`; desktop feature extraction dependency | Apache-2.0; TensorFlow author headers retained; added Pikoo ESP-IDF CMake integration |
| [KissFFT](https://github.com/mborgerding/kissfft) | Source bundled with the pinned feature implementation | Vendored FFT used by microfrontend | Retained BSD-3-Clause notice, Copyright Mark Borgerding, in source headers |
| [esp_codec_dev](https://github.com/espressif/esp-adf-libs/tree/master/esp_codec_dev) | 1.5.11 | Installed ES8311/ES7210 codec dependency | Apache-2.0 |
| [esp_lcd_gc9a01](https://components.espressif.com/components/espressif/esp_lcd_gc9a01/versions/2.0.4) | 2.0.4 | Installed dual circular panel driver; Pikoo board integration is original | Apache-2.0 |
| [esp32-camera](https://github.com/espressif/esp32-camera) | 2.2.0 | OV5640 DVP driver, camera builds only | Apache-2.0 |
| [GNU Unifont](https://unifoundry.com/pub/unifont/unifont-16.0.04/) | 16.0.04 | Bitmap subset for the local library and system screens | [SIL OFL 1.1](firmware/plugins/display/fonts/LICENSE-OFL.txt), [provenance and credits](firmware/plugins/display/fonts/NOTICE.txt) |
| [ESP-NN](https://github.com/espressif/esp-nn) | 1.6.0 | Resolved optimized inference dependency; physical acceptance remains workload-specific | Apache-2.0 |
| [ESP-DL](https://github.com/espressif/esp-dl) / dl_fft | 3.3.16 / 0.8.0 or 3.3.17 / 0.8.1, see board lock | Voice inference and FFT dependencies | MIT |
| [esp_peer](https://components.espressif.com/components/espressif/esp_peer/versions/1.5.8/license?language=en) | 1.5.8 | WebRTC media | Espressif Modified MIT, for Espressif products only |
| [esp_h264](https://components.espressif.com/components/espressif/esp_h264/versions/1.5.2/license?language=en) | 1.5.2 | H.264 video encoding | Apache-2.0 component with separate bundled OpenH264 and tinyH264 notices |
| [esp_libsrtp](https://components.espressif.com/components/espressif/esp_libsrtp/versions/1.0.0/license?language=en) | 1.0.0 | Secure RTP | Cisco redistribution terms in the component and nested library licenses |
| [ESP-DSP](https://github.com/espressif/esp-dsp) | 1.8.0 | Voice signal processing | Apache-2.0 |
| [esp_websocket_client](https://components.espressif.com/components/espressif/esp_websocket_client) | 1.8.0 | Device WebSocket transport | Apache-2.0 |
| [esp_jpeg](https://components.espressif.com/components/espressif/esp_jpeg) / [esp_new_jpeg](https://components.espressif.com/components/espressif/esp_new_jpeg) | 1.3.2 / 1.0.2 | JPEG dependencies selected by the board | Apache-2.0 / ESPRESSIF MIT License |
| [cJSON](https://github.com/DaveGamble/cJSON) | Managed 1.7.19~2 on voice boards, SDK copy for Core | JSON parsing | MIT |
| [TensorFlow](https://github.com/tensorflow/tensorflow) | 2.18.1 | Optional training/inference dependency | Apache-2.0 plus bundled third-party notices |
| [NumPy](https://github.com/numpy/numpy) | 2.0.2 | Optional training dependency | BSD-3-Clause core plus bundled dependencies |
| [MLX-Audio](https://github.com/Blaizzy/mlx-audio) / [MLX](https://github.com/ml-explore/mlx) | 0.5.9 / 0.32.4 | Optional isolated Apple Silicon runtime for offline transcript review | MIT; dependencies retain their own notices |
| [PyYAML](https://github.com/yaml/pyyaml) | 6.0.2 | Optional training configuration dependency | MIT |
| [pypinyin](https://github.com/mozillazg/python-pinyin) | 0.55.0 | Optional research-only transcript-to-phoneme training labels; installed separately | MIT |
| [webrtcvad-wheels](https://github.com/daanzu/py-webrtcvad-wheels) | 2.0.14 | Optional voice-activity dependency | MIT wrapper; bundled WebRTC VAD retains upstream BSD-style terms |
| [Node.js](https://github.com/nodejs/node) | Runtime requirement 24+ | Built-in test runner for the enclosure assembly guide (development only) | MIT and bundled dependency notices |

Software binaries, firmware images or containers must include the license texts/notices for the exact dependencies they redistribute. This attribution table is not a substitute for that release-specific bundle. Do not overwrite vendored license headers with Pikoo's license.

## Design references and external services

Muse Gadget SDK is a reference for visual pacing and simulator organization. No Muse code or Jollybot assets are included. Waveshare's [DualEye documentation and examples](https://docs.waveshare.net/ESP32-S3-DualEye-LCD-1.28/) and the [Audio Board reference and example code](https://docs.waveshare.net/ESP32-S3-AUDIO-Board/Resources-And-Documents/) inform the hardware integration. The JD9853 initialization table retains its source attribution and Apache-2.0 notice.

External voice, reasoning and search APIs are configured by the operator; their access, fees and terms are separate from the source license.

### Wake feature build scope

The [upstream revision](firmware/plugins/wake/features/NOTICE) and licenses travel with the sources. Wake-enabled builds compile the TensorFlow microfrontend and fixed-point KissFFT through the [ESP-IDF manifest](firmware/plugins/wake/features/CMakeLists.txt). The build lists the runtime sources explicitly. The fixed-point wrapper includes `kiss_fft.cc` and `tools/kiss_fftr.cc` exactly once. Standalone utilities, memory-map generation and unused FFT variants are omitted. Follow the [development guide](docs/development.md) to build Pikoo.

## Current wake weights and data

The [Hi Pikoo detector](models/hi-pikoo/README.md) uses [non-commercial terms](models/hi-pikoo/LICENSE.md). The [source inventory](models/hi-pikoo/ATTRIBUTION.md) describes OpenAI API synthesis, Kokoro, Piper, FLEURS, LibriSpeech and MUSAN. Retain the model card, permissions, license and attribution with redistributed weights.

Original Pikoo code, graphics and documentation use Apache-2.0. This does not relicense third-party source, data, provider models or the published wake weights. Binary release packages include the actual bundled dependency license texts.

The [maintainer record](models/hi-pikoo/PERMISSION.md) applies to the identified weights only. CI packages Core and a separate K1 video build with no wake detector. Training audio, household data and checkpoints are excluded.

Flash storage component [chunlinboss/esp_sqlite3 0.3.3](https://components.espressif.com/components/chunlinboss/esp_sqlite3/versions/0.3.3) · MIT · SQLite 3.54.1 (public domain) · shox96 (Apache-2.0). `LICENSES.md` is included in both binary packages.

## Engineering reference

The design review used OpenAI's [experimental ESP32 Live example at 4d7aacd](https://github.com/openai/openai-live-esp32/tree/4d7aacd963479d09f14b685946e8e4d0c42b8fa2) as a reference for video sampling, audio buffers and usage receipts. Pikoo implements the [media policy](docs/parallel-vision.md#frame-selection) in this tree. The SDK and its examples are not bundled or linked into the firmware.
