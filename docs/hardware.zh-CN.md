# 硬件与接线

[English](hardware.md) | **简体中文**

## Audio Board 与最小 Agent

圆形 Audio Board 按微雪 PCB v1.1 适配。在接屏上电前核对 PCB 丝印与屏幕 SKU。显示屏走 J6 的 18 针 FPC，按厂商线序连接。摄像头走独立的 J3 24 针 DVP 接口，安装前须核对到货模组的接口方向、针序和电压。当前台架固件覆盖语音、显示、触控检查、RGB 与可选 microSD。相机、电池和充电行为需要分别验证。本文后面的打印外壳与 STL 适用于 DualEye。

| Audio Board v1.1 信号 | 驱动映射 |
|---|---|
| 用户键 | K2，TCA9555 P12，低电平有效 |
| 功放／显示复位／触控复位 | TCA9555 P10／P00／P01 |
| I²C／I²S | SDA11／SCL10；MCLK12／BCLK13／WS14／ADC15／DAC16 |
| SKU 30499 屏幕 | 172 × 320 JD9853，SCLK4／MOSI9／CS3／DC7／BL5 |
| 触控／RGB | AXS5106L 的 I²C 地址为 0x63；WS2812B 灯环接 GPIO38 |
| microSD | 1 位 SDMMC，CLK40／CMD42／D0 接 GPIO41 |

扬声器接板上标明的喇叭座。功放为桥接输出，两根喇叭线均为输出端。先在台架验证屏幕、触控、声音和 K2，再核对装壳需求。[微雪 v1.1 原理图](https://files.waveshare.com/wiki/ESP32-S3-AUDIO-Board/ESP32-S3-AUDIO-Board_1.1.pdf) · [板型与外设](hardware-profiles.zh-CN.md)

最小 Agent 使用原生 USB、16 MiB Flash 与 8 MiB Octal PSRAM，无需显示、音频或按键驱动。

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

1. 装壳前确认 USB 枚举和双屏显示。
2. 配置设备并查询状态，不要立即提高音量。
3. 明确取消静音，测试低音量播放和完整唤醒词。
4. 按图文指南安装外壳，不挤压屏幕玻璃或遮挡麦克风。
5. 装壳后重复唤醒、插话、播放和供电检查。

模拟器不能验证阻抗、接线、供电、发热或声学。其他板型仅引脚相似也不够，还需要正确的编解码器路由、麦克风/参考通道顺序、显示时序与 PSRAM/Flash 布局。

## 记录哪些条件

硬件结果应同时记录板卡版本、扬声器规格、线材电源、外壳材料与固件身份。使用预期日常音量测量，不只做裸板测试。AEC 依赖参考通道和最终声学结构，应检查插话与首字丢失，而不只是是否能听到回答。
