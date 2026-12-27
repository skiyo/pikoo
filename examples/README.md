# Pikoo examples

**English** | [简体中文](README.zh-CN.md) · [Plugin guide](../docs/plugin-sdk.md) · [Production plugins and Skills](../firmware/plugins/README.md) · [Documentation](../docs/README.md)

The [fictional AGENT.md](AGENT.example.md) illustrates read-only household settings. Keep your own copy private. [Validate it offline](../docs/configuration.md) before provisioning. The plugin demos need no credentials.

For a computer-only video example, run [the frame tests](../firmware/tests/live_frames_test.cpp) with `bash tools/test-core.sh`. They offer nine identical frames and verify four submissions, five skipped duplicates and no loss in an undisturbed call. The [device procedure](../docs/stability.md#sample-check) uses separate diagnostics.

## Choose a starting point

| Example | What you learn | Where it runs |
|---|---|---|
| [Volume](plugins/volume/) | How “a little louder” becomes one checked change and a save receipt. | Synchronously on the host. |
| [Camera](plugins/camera/) | How “open the camera” waits for a preview and handles cancellation. | Asynchronously on the host. |
| [Device configuration](device.example.json) | Which services a family chooses to connect. Replace every placeholder you use. | Provision a private copy over USB. |

The host examples use [Agent Core](../firmware/core/README.md) with a separate two-tool catalog. For real hardware start with the [production plugins](../firmware/plugins/README.md).

## Run two Agent plugins offline

Use the [example runner](plugins/run.cpp) to trace authorization and receipts through the Agent backend. It simulates peripherals and model responses in memory. No network, secrets or device are needed.

1. Install Bash, Python 3.11, C and C++17 compilers, and cJSON. Point `IDF_PATH` to an ESP-IDF 5.5 checkout with submodules, or `CJSON_SRC_DIR` to the folder containing `cJSON.c` and `cJSON.h`.
2. Run this command from the repository root. The builder reads `examples/plugins/` separately. The firmware catalog excludes both examples.

```sh
bash tools/test-local-agent.sh --examples
```

| Example | Files | Expected receipt |
|---|---|---|
| Volume | [Manifest](plugins/volume/plugin.json) · [Skill](plugins/volume/SKILL.md) · [Implementation](plugins/volume/plugin.hpp) | “大声一点” requests a 3 dB increase from −6 dB. The **example ceiling** clamps it to −4 dB with `applied`, `saved` and `at_limit` all true. |
| Camera | [Manifest](plugins/camera/plugin.json) · [Skill](plugins/camera/SKILL.md) · [Implementation](plugins/camera/plugin.hpp) | “Open the camera” returns `state=preview` after the simulated preview is ready. This sample only opens and closes a viewfinder. It captures and sends no images. |

Expect `PASS: authorization, cancellation and timeout`. The runner checks denial of “不要打开相机”, suppression of late replies after cancellation and a `timeout` receipt. For a build error check the cJSON path and the three files in each directory. For an assertion failure compare the request, policy and receipt with the [production tools](../docs/family-tools.md).

## Configure a device

Follow the [first installation guide](../docs/getting-started.md) to copy [device.example.json](device.example.json) outside the repository. The configuration format is `version: 1`. Replace placeholders and omit unused services. After writing your private configuration, check connectivity in device status. If it is unavailable, check [configuration and plugin switches](../docs/configuration.md). Keep personal settings, credentials and device backups private.
