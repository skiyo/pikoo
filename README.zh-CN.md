# Pikoo

[English](README.md) · **简体中文** · [pikoo.lol](https://pikoo.lol/) · [文档目录](docs/README.zh-CN.md)

> **实验固件隐私提示**　使用 `--live-video` 构建的圆板长按 K1 会同时拨号和开启镜头。接通后会向 Live 发送画面，可能计费。待机长按 K3 打开相册。[查看视频版操作和验收限制](docs/camera.zh-CN.md#live-12-传输实验)。以下常规操作适用于默认构建。

**Pikoo 是运行在 ESP32-S3 上的通用实时 AI Agent，供孩子和家人一起探索。**

和孩子折一架纸飞机，问问它为什么总往左拐。第二天再问“昨天我们折了哪边的机翼？”Pikoo 可以留下简短的实验进度。如果还想留一份完整的试飞记录，可以请它写出来，保存在圆板的存储卡上。

**一起体验** · [亲子实验](docs/agent.zh-CN.md) → [选择板型](#实验板型) → [首次搭建](docs/getting-started.zh-CN.md)

**参与开发** · [系统架构](docs/architecture.zh-CN.md) → [离线示例](examples/README.zh-CN.md) → [插件 SDK](docs/plugin-sdk.zh-CN.md) · [全部文档](docs/README.zh-CN.md)

> **开发版 · 3.0.0-dev。** 以下示例说明代码已实现的交互路径，板上体验、真实服务和儿童语音仍待验收。已有设备升级前先[核对分区布局](docs/storage.zh-CN.md)。

## Pikoo 能做什么

语音示例需要语音板、Wi-Fi 和兼容的 Live 服务。调用工具还需配置推理服务（LLM）。涉及写入或控制时，以设备回执为准。

| 试着这样说 | 接下来观察什么 | 条件和限制 |
|---|---|---|
| “月亮为什么有时是弯的？能用皮球讲讲吗？” | [接着追问](docs/conversation-lifecycle.zh-CN.md)，也可以插话。 | 圆板等问候结束再说。没听到问候时先检查连接。 |
| “帮我查查最近有什么天文现象。” | 补充观测地点，和孩子核对日期和[来源](docs/usage.zh-CN.md)。 | 需要 LLM 和 Search。结果冲突时查看原始资料。 |
| “帮我写一首关于月亮的诗。” | 到[我的作品](docs/files.zh-CN.md)里找标题。 | 需要 LLM、圆板和已授权的卡。正文不完整时不能算保存成功。 |
| “我们上次那个纸飞机改到哪一步了？” | 从[已确认的进度](docs/context-memory.zh-CN.md)继续。 | 需要已保存的记录。找出好几架时补充名字。 |
| “今天我们做什么？” | 有合适的记录时，Pikoo 可以提议接着做一次，等你同意。 | 拒绝后本次会话不再推荐。 |
| “给我讲一个以前没讲过的故事。” | 参考最近的摘要避开熟悉的情节。 | 取决于已保留的记录。摘要无法逐字复述。 |
| “记住我不吃辣。” | [保存偏好](docs/usage.zh-CN.md)，稍后再查。 | 需要 LLM 和可写记忆。多人使用时说清是谁。 |
| “别记住这件事。” | 取消待整理内容。要遗忘以前保存的记录，需另行指明。 | 目标含糊时先澄清，批量清空需要再次确认。 |
| “拍一张我们做的小汽车。” | [本机复核](docs/camera.zh-CN.md)，点 ✓ 让 Pikoo 看看小汽车。 | 需要圆板、相机、复核屏和视觉 LLM。识图成功后自动尝试把原图存入已授权的卡。 |
| “这个英文单词是什么意思？” | 单独确认发送当前照片，听完解释再追问。 | 圆板相机、复核屏和视觉 LLM。无需卡，发送前可取消。 |
| “声音小一点，再把屏幕关掉。” | [分别核对两步结果](docs/agent-execution.zh-CN.md)。 | 需要 LLM 和对应插件。关屏失败时音量可能已经改变。 |

### 拍照时还可以接着聊

在[圆板](docs/audio-board.zh-CN.md)上长按 **K2** 一秒，对准树叶，点白圈或短按 **K3** 拍照。检查完整画面，等 600 毫秒，点绿色 **✓** 或再短按 **K3** 发送识图。成功后原图自动保存到已授权的卡，启用自动记忆时 Agent 还会尝试记住看到的细节。

**拍照时也想聊天？** 长按 **K1** 一秒开关 Live。取景时也能聊天，20 秒无交流会道别，画面保留。已确认的识图会等播报完成再计时。

**从待机开始？** 本地取景不启动无线网络和麦克风。确认识图后，视觉和 Live 两项服务可能同时启动并计费。[动手试试](docs/camera.zh-CN.md) · [看两项服务如何配合](docs/parallel-vision.zh-CN.md)

## Pikoo 如何工作

<a id="agent-core-负责什么"></a>

设备负责会话、权限、硬件执行和本地存储。语音、推理、视觉和网页检索由配置的服务提供。[跟踪一次请求](docs/agent-execution.zh-CN.md) · [系统设计](docs/architecture.zh-CN.md)

```mermaid
flowchart TD
    U["语音 · 按键 · 触控 · USB"] --> S
    subgraph Board["ESP32-S3"]
      S["会话控制"] <--> A["Agent Core"]
      N["私有配置 · AGENT.md"] --> A
      A --> P["核对意图和能力"] --> T["工具与 Skill"] --> H["硬件插件"]
      H --> C["取景与本机复核"]
      C -->|确认发送| V["视觉任务"]
      V -->|文字观察| S
      C -->|确认保存| F["文件服务"]
      A -->|完整作品| F
      A <--> M["RAM 工作记忆 · Flash SQLite"]
      A <--> B["普通推理任务"]
    end
    F <--> D["可选 microSD"]
    S <--> L["Live 实时语音"]
    V <-->|单张 JPEG 和问题| Q["配置的 LLM 服务"]
    B <--> Q
    B <--> E["Search"]
```

## 记忆

可以明确要求记住一件事，也可以在实验有进展后自然接续。每段共同经历都有自己的目标、标题和已确认进度。对话原文短时留在 RAM，精简记忆和清单写入板载 SQLite。配置设备的大人可以通过私有 `AGENT.md` 提供只读家庭资料。[记忆如何接续](docs/context-memory.zh-CN.md) · [存储与备份](docs/storage.zh-CN.md)

## 文件与创作

一首诗可以留下一段简短记忆，也可以成为一份完整的 Markdown 文件。[圆板作品库](docs/files.zh-CN.md)把主动保存的 JPEG 照片和创作成品写入可选 microSD。浏览在本地进行，确认朗读后正文才发给 Live。遗忘记忆不会删除文件。

## 实验板型

三种板型共用 ESP32-S3、16 MiB Flash、8 MiB 八线 PSRAM、USB、Agent Core 和 SQLite。[板型配置](docs/hardware-profiles.zh-CN.md) · [接线](docs/hardware.zh-CN.md)

| 板型 | 语音与唤醒 | 画面与操作 | 文件 |
|---|---|---|---|
| [Audio Board v1.1](docs/audio-board.zh-CN.md) | 支持 | K1/K2/K3、灯环、可选背部触屏和相机 | microSD，默认关闭 |
| [DualEye 1.28](docs/dualeye.zh-CN.md) | 支持 | BOOT 和双圆屏表情，无相机 | 无 |
| [ESP32-S3 Core](docs/local-agent.zh-CN.md) | 默认关闭 | USB，可加 Wi-Fi 做文本实验 | 无 |

## 硬件插件与 Skill

[四项核心能力](firmware/core/README.zh-CN.md)负责设备状态、记忆、时钟和搜索。[13 个插件](firmware/plugins/README.zh-CN.md)接入硬件和交互。Skill 告诉模型如何使用能力。设备从全目录的 [20 个工具](docs/family-tools.zh-CN.md)中筛选可用项，执行前再次检查权限和状态。

**外出换网**　圆板待机时同时长按 K1 + K2 三秒，用手机[扫码添加 Wi-Fi](docs/configuration.zh-CN.md#wifi-setup)。保留最近连接的 10 个网络，待机时不扫描。

### Hi Pikoo 唤醒模型

圆板上电待机，默认关闭麦克风、灯环、屏幕、Wi-Fi 和唤醒检测。长按 K1 开始对话。通过 USB 执行 `extension wake on` 可恢复本地“Hi, Pikoo”检测，会持续采音、推理并增加耗电。双眼板保留原有默认唤醒。[模型限制](models/hi-pikoo/MODEL_CARD.zh-CN.md) · [训练](training/README.zh-CN.md)

## 动手试试

没有开发板时，先[准备主机依赖](examples/README.zh-CN.md)，再从仓库根目录运行扬声器和取景器模拟，无需密钥。

```sh
bash tools/test-local-agent.sh --examples
```

有开发板时，先[首装新设备](docs/getting-started.zh-CN.md)，用 [USB 验证记忆](docs/usage.zh-CN.md)，再[接入服务](docs/configuration.zh-CN.md)。开发者可以[添加插件](sdk/plugin/README.md)或[运行测试](docs/development.zh-CN.md)。

## 隐私与控制

<a id="开源与隐私"></a>

一起查看[数据去向](SECURITY.zh-CN.md)。对话语音、相关上下文和有限的摘要整理片段可能发给服务商。持卡人能读取文件。大人可以管理私有配置、自动记忆和文件授权。[USB 控制](docs/usb.zh-CN.md)

## 项目状态

[开发版固件](VERSION) · [实机验收](docs/stability.zh-CN.md) · [构建与分发](docs/release.zh-CN.md) · [参与贡献](CONTRIBUTING.zh-CN.md)

CI 构建三种板型，仅分发不含模型的 Core 包。原创代码采用 [Apache-2.0](LICENSE)，[唤醒权重](models/hi-pikoo/LICENSE.md)另有非商业使用条款。[第三方声明](THIRD_PARTY.zh-CN.md)
