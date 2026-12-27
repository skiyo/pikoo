# ESP32-S3 实验硬件与接线

[English](hardware.md) | **简体中文** · [文档目录](README.zh-CN.md)

**更换模块前请断开 USB 和电池供电。** 先检查扬声器和 USB，再在圆板上逐个加入屏幕、相机和卡。每次更改后对照[编译配置](hardware-profiles.zh-CN.md)核对[实际就绪状态](audio-board.zh-CN.md)。显示传输成功不能单独证明画面可见。

先按 PCB 修订版选[板型配置](hardware-profiles.zh-CN.md)，再接外设。每块板先做一个能看到结果的检查。用 [USB 状态](capabilities.zh-CN.md)区分插件未编入和设备被停用。

| 实验 | 核对部件 | 第一个可观察结果 |
|---|---|---|
| [镜头与语音](audio-board.zh-CN.md) | 三键、背部触屏、摄像头 | 配置后长按 K1 开启带镜头的 Live，可能计费。 |
| [表情](dualeye.zh-CN.md) | BOOT、两块屏和安装方向 | 对照示例图检查聆听与静音的表情。 |
| [最小板 USB](local-agent.zh-CN.md) | 原生 USB 数据口 | 读到所选板型和可用动作。 |

## Audio Board 与 ESP32-S3 Core 最小板

圆形板型按微雪 Audio Board PCB v1.1 适配。先核对丝印、可选面板 SKU、排线方向及触点。接线前先断电。J6 是 18 针显示 FPC，J3 是独立的 24 针 DVP 接口。拟接摄像头时核对模组针序、电压和方向。圆板配置使用 TY-OV5640-100MM-13-V1.0，背屏承担取景、复核与确认。这块板可选用 [R6.1 相机与背屏外壳](../hardware/audio-board-enclosure/README.zh-CN.md)。

| Audio Board v1.1 信号 | 驱动映射 |
|---|---|
| 用户按键 | K1 通话、K2 快门、K3 相册，对应 TCA9555 P11、P12、P13，低电平有效 |
| 电池 ON/OFF 拨杆 | 切换电池供电。拨到 OFF 时，USB-C 仍可给板子供电 |
| 功放／显示复位／触控复位 | TCA9555 P10／P00／P01 |
| I²C／I²S | SDA11／SCL10；MCLK12／BCLK13／WS14／ADC15／DAC16 |
| SKU 30499 屏幕 | 172 × 320 JD9853，SCLK4／MOSI9／CS3／DC7／BL5 |
| 触控／RGB | AXS5106L 的 I²C 地址为 0x63；WS2812B 灯环接 GPIO38 |
| microSD | 1 位 SDMMC，CLK40／CMD42／D0 接 GPIO41 |

扬声器接板上标明的喇叭座。功放为桥接输出，两根喇叭线均为输出端。装壳前先在台架验证屏幕、触控、声音和三枚按键。[微雪 v1.1 原理图](https://files.waveshare.com/wiki/ESP32-S3-AUDIO-Board/ESP32-S3-AUDIO-Board_1.1.pdf) · [板型与外设](hardware-profiles.zh-CN.md)

Core 最小板使用原生 USB、16 MiB Flash 与 8 MiB Octal PSRAM，无需显示、音频或按键驱动。

[板型配置](../firmware/boards/waveshare-audio-v1.1.json)中的 K1（`call`）、K2（`camera`）和 K3（`library`）分别对应 EXIO9、EXIO10 和 EXIO11。组装后用 [`button check`](usb.zh-CN.md) 校验键帽。

## DualEye 板卡与接线

目标为[微雪 ESP32-S3-DualEye-LCD-1.28](https://docs.waveshare.net/ESP32-S3-DualEye-LCD-1.28/) **非触摸版**：ESP32-S3、16MiB Flash、8MiB PSRAM、两块 GC9A01A 240 × 240 圆屏、ES8311 输出与 ES7210 采集。

准备匹配的喇叭及线材、可传数据的 USB-C 线、稳定 5V USB 电源、2.4GHz Wi-Fi，以及可选的[打印外壳](../hardware/enclosure/README.zh-CN.md)。无需电池、SD 卡或外接麦克风。

喇叭只能接官方标明的 **扬声器接口**，不能因外观相似接到电源接口。通电前按官方资料或商家确认插座和阻抗，先低音量测试。

| 接口 | 引脚 |
|---|---|
| 显示 SPI | MOSI42 / SCLK41 / DC45 |
| 显示通道 0 | CS47 / RST48 / BL46 |
| 显示通道 1 | CS38 / RST8 / BL39 |
| I2C | SDA11 / SCL10 |
| I2S | MCLK12 / BCLK13 / WS14 / ADC15 / DAC16 |
| 功放 / BOOT | GPIO9 / GPIO0 |

原理图中麦克风为 ES7210 MIC1，衰减的播放参考为 MIC3；固件按已配置的 ADC1/ADC3/ADC2/ADC4 通道次序提取麦克风与参考。ESP-SR 使用参考做 AEC，板上有编解码芯片不等于已经完成回声验收；需要装壳、正常音量和自然插话实测。

[USB 安装](firmware.zh-CN.md) · [外壳与 STL](../hardware/enclosure/README.zh-CN.md)

## 通电前

核对板卡版本及非触摸目标型号。断电连接扬声器，按接口标注与厂商要求接线，不凭插头形状判断用途或极性。裸板放在绝缘表面，给线缆留出应力释放空间。仅充电 USB 线不能完成配置。

## 初次上电顺序

1. 用稳定 USB 供电，确认串口、板型和固件。按[快速开始](getting-started.zh-CN.md)完成备份和离线检查。
2. 双眼板核对 BOOT 和两块屏。圆板核对 K1、K2、K3、扬声器和选配屏幕。Core 核对 USB 与本地记忆。
3. 先用低增益核对音频。获准分享声音和画面后，用圆板 K1 或双眼板 BOOT 测试可能计费的通话。
4. 按目标板型的外壳条件复查供电、压线、板温及声学，再记录结果。

圆板可先用[静音本地回环](stability.zh-CN.md#sample-check)单独核对分包，再用允许分享的测试物品检查实际镜头。回环没有光学输入，无法发现镜像、排线松动或镜头被遮挡。

## 记录哪些条件

硬件结果应同时记录板卡版本、扬声器规格、线材电源、外壳材料与固件身份。使用预期日常音量测量，不只做裸板测试。AEC 依赖参考通道和最终声学结构，应检查插话与首字丢失，而不只是是否能听到回答。
