# ESP32-S3 hardware and wiring

**English** | [简体中文](hardware.zh-CN.md) · [Documentation](README.md)

**Disconnect USB and battery power before changing modules.** Start with the speaker and USB. On Audio Board add the screen, camera and card one at a time. After each change check [actual readiness](audio-board.md) separately from the [compiled profile](hardware-profiles.md). A successful display transfer alone cannot prove a picture is visible.

Match the board revision to a [profile](hardware-profiles.md) before connecting peripherals. Start with one physical check per board. Use [USB state](capabilities.md) to separate an omitted plugin from a disabled device.

| Experiment | Parts to check | First observable result |
|---|---|---|
| [Camera and speech](audio-board.md) | Three keys, rear touch display, camera | After setup, hold K1 to start Live with video. Charges may apply. |
| [Expressive eyes](dualeye.md) | BOOT, both panels and their orientation | Compare listening and muted poses with the reference images. |
| [Minimal USB](local-agent.md) | Native USB data port | Read the selected profile and available actions. |

## Audio Board and ESP32-S3 Core

The round profile targets the Waveshare Audio Board v1.1 PCB. Check the silkscreen, optional panel SKU, ribbon orientation and contacts before connecting power. J6 is the 18-pin display FPC. J3 is the separate 24-pin DVP connector. Verify the camera module pin order, voltages and orientation before connecting a module. The round profile uses the TY-OV5640-100MM-13-V1.0 sensor module and the rear display for framing, review and confirmation. For this board use the [R6.1 camera and display enclosure](../hardware/audio-board-enclosure/README.md).

| Audio Board v1.1 signal | Driver mapping |
|---|---|
| User keys | K1 call, K2 shutter, K3 album on active-low TCA9555 P11, P12, P13 |
| Battery ON/OFF switch | Connects or disconnects battery power. USB-C can still power the board with the switch OFF |
| Amp / display reset / touch reset | TCA9555 P10 / P00 / P01 |
| I²C / I²S | SDA11 / SCL10; MCLK12 / BCLK13 / WS14 / ADC15 / DAC16 |
| SKU 30499 LCD | 172 × 320 JD9853, SCLK4 / MOSI9 / CS3 / DC7 / BL5 |
| Touch / RGB | AXS5106L at I²C 0x63; WS2812B ring on GPIO38 |
| microSD | One-bit SDMMC, CLK40 / CMD42 / D0 41 |

Use the connector marked for the board’s speaker. Its bridge-tied speaker output drives both wires. Check the panel, touch, audio and all three keys on the bench before assembly. [Waveshare v1.1 schematic](https://files.waveshare.com/wiki/ESP32-S3-AUDIO-Board/ESP32-S3-AUDIO-Board_1.1.pdf) · [Board profiles](hardware-profiles.md)

Core-only uses native USB, 16 MiB Flash and 8 MiB octal PSRAM. No screen, audio or button driver is required.

The [profile](../firmware/boards/waveshare-audio-v1.1.json) maps K1 (`call`), K2 (`camera`) and K3 (`library`) to EXIO9, EXIO10 and EXIO11 respectively. Verify the assembled keycaps with [`button check`](usb.md).

## DualEye board and wiring

Target: [Waveshare ESP32-S3-DualEye-LCD-1.28](https://docs.waveshare.net/ESP32-S3-DualEye-LCD-1.28/), non-touch, ESP32-S3, 16 MiB Flash, 8 MiB PSRAM, two GC9A01A 240 × 240 round displays, ES8311 output codec and ES7210 ADC.

Prepare a compatible speaker and matching speaker cable, data-capable USB-C cable, stable 5 V USB supply, 2.4 GHz Wi-Fi and optional [printed enclosure](../hardware/enclosure/README.md). This profile needs no battery, SD card or external microphone.

Connect the speaker only to the documented **speaker connector**, never a same-looking power connector. Confirm connector labels and speaker impedance with the board documentation/vendor before powering it. Low-volume playback comes first.

| Interface | Pins |
|---|---|
| Display SPI | MOSI42 / SCLK41 / DC45 |
| Display channel 0 | CS47 / RST48 / BL46 |
| Display channel 1 | CS38 / RST8 / BL39 |
| I2C | SDA11 / SCL10 |
| I2S | MCLK12 / BCLK13 / WS14 / ADC15 / DAC16 |
| Amplifier / BOOT | GPIO9 / GPIO0 |

The schematic maps the microphone to ES7210 MIC1 and attenuated output reference to MIC3. Firmware unpacks the configured ADC1/ADC3/ADC2/ADC4 order as mic/reference. ESP-SR processes the reference for AEC; the presence of a codec alone does not prove successful echo cancellation. Test with the final enclosure, normal volume and natural interruption.

[USB installation](firmware.md) · [Enclosure and STLs](../hardware/enclosure/README.md)

## Before connecting power

Inspect the board revision and confirm it is the non-touch target. Connect the speaker only while unpowered, following the connector label and vendor requirements. Do not infer polarity or purpose from connector shape. Keep exposed electronics on a non-conductive surface and provide cable strain relief. A charge-only USB cable cannot perform setup.

## Bring-up sequence

1. Use stable USB power and verify the port, board and firmware. Follow [Quick start](getting-started.md) for backup and offline checks.
2. Check BOOT and both panels on DualEye. Check K1, K2, K3, the speaker and optional panel on Audio Board. Test USB and local memory on Core.
3. Verify audio at low gain. With permission to share the scene and audio, use K1 on Audio Board or BOOT on DualEye for a potentially billable call.
4. Repeat wiring, thermal, power and acoustic checks in the intended enclosure and record the test conditions.

On the round board, first check the [muted local loopback](stability.md#sample-check) to isolate packet handling. Then use an approved test subject for the actual lens. A loopback has no optical input and cannot detect a reversed lens, a loose ribbon or a blocked aperture.

## What to record

Record board revision, speaker specification, cable/supply, enclosure material and firmware identity with any hardware result. Measure at normal intended volume, not only on an open bench. AEC behavior depends on the reference path and final acoustic geometry; inspect interruptions and first-syllable loss as well as whether any reply is audible.
