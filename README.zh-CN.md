# Pikoo

[English](README.md) · **简体中文** · [pikoo.lol](https://pikoo.lol/) · [文档目录](docs/README.zh-CN.md)

> **摄像头与麦克风**　先对准适合分享的物品，再长按 K1 一秒。标准圆板通话时会向 Live 发送语音和抽样画面，可能产生费用。再次长按 K1 结束通话并关镜。启用并授权存卡后，短按 K2 可在本地留一张照片。

**Pikoo 是运行在 ESP32-S3 上的通用实时 AI Agent，供孩子和家人一起探索。**

和孩子折一架纸飞机，问问它为什么总往左拐。第二天再问“昨天我们折了哪边的机翼？”Pikoo 可以留下简短的实验进度。如果还想留一份完整的试飞记录，可以请它写出来，保存在圆板的存储卡上。

**一起体验** · [亲子实验](docs/agent.zh-CN.md) → [选择板型](#实验板型) → [首次搭建](docs/getting-started.zh-CN.md)

**参与开发** · [系统架构](docs/architecture.zh-CN.md) → [离线示例](examples/README.zh-CN.md) → [插件 SDK](docs/plugin-sdk.zh-CN.md) · [全部文档](docs/README.zh-CN.md)

[下载与安装](#downloads)

## Pikoo 能做什么

语音示例需要语音板、Wi-Fi 和兼容的 Live 服务。调用工具还需配置推理服务（LLM）。涉及写入或控制时，以设备回执为准。

| 试着这样说 | 接下来观察什么 | 条件和限制 |
|---|---|---|
| “为什么月亮有时候是弯的？” | [继续追问](docs/conversation-lifecycle.zh-CN.md)。 | 圆板听完接通音就能说话。 |
| “帮我查查最近有什么天文现象。” | 补充观测地点，和孩子核对日期和[来源](docs/usage.zh-CN.md)。 | 需要 LLM 和 Search。结果冲突时查看原始资料。 |
| “帮我写一首关于月亮的诗。” | 到[我的作品](docs/files.zh-CN.md)里找标题。 | 需要 LLM、圆板和已授权的卡。正文不完整时不能算保存成功。 |
| “我们上次那个纸飞机改到哪一步了？” | 从[已确认的进度](docs/context-memory.zh-CN.md)继续。 | 需要已保存的记录。找出好几架时补充名字。 |
| “今天我们做什么？” | 有合适的记录时，Pikoo 可以提议接着做一次，等你同意。 | 拒绝后本次会话不再推荐。 |
| “给我讲一个以前没讲过的故事。” | 参考最近的摘要避开熟悉的情节。 | 取决于已保留的记录。摘要无法逐字复述。 |
| “记住我不吃辣。” | [保存偏好](docs/usage.zh-CN.md)，稍后再查。 | 需要 LLM 和可写记忆。多人使用时说清是谁。 |
| “别记住这件事。” | 取消待整理内容。要遗忘以前保存的记录，需另行指明。 | 目标含糊时先澄清，批量清空需要再次确认。 |
| “这辆小车朝哪儿？” | [把模型放在镜头前](docs/camera.zh-CN.md)，缓慢转动。 | 需要 Live 1.2 视频、已配置的代理、镜头和屏幕。物品稍作停留。 |
| “刚才有什么变化？” | 对照前后的画面。 | 细节可能遗漏，设备不保存视频帧。 |
| “声音小一点，再把屏幕关掉。” | [分别核对两步结果](docs/agent-execution.zh-CN.md)。 | 需要 LLM 和对应插件。关屏失败时音量可能已经改变。 |

### 一键通话

**长按 K1 一秒**拨号，接通音结束就能说话。安静约 1.5 秒后，Pikoo 会请 Live 简短打招呼。**短按 K2** 留下按下时看到的画面，边拍边聊。再长按 K1 挂断。即使画面在动，约 20 秒没有交流也会道别。

**待机短按 K3** 看[回忆照片和作品](docs/files.zh-CN.md)。星标代表照片关联着一段共同经历。拍照不会单独创建记忆或调用模型。参阅[三键操作](docs/audio-board.zh-CN.md)与[画面怎样进入 Live](docs/parallel-vision.zh-CN.md)。

屏幕上看到的是本机取景。Pikoo 会定期把缩小的画面发给 Live，场景静止时会少发几帧。把纸飞机转过来，停一会儿，再问哪边的机翼折起来了。

## Pikoo 如何工作

<a id="agent-core-负责什么"></a>

动作授权、记忆管理和音视频调度在本机完成。在线服务负责 Live 对话、推理和检索。

```mermaid
flowchart TD
    U["语音 · 按键 · 触控 · USB"] --> S
    subgraph Board["ESP32-S3"]
      S["会话控制"] <--> A["Agent Core"]
      N["私有配置 · AGENT.md"] --> A
      A --> P["核对意图和能力"] --> T["工具与 Skill"] --> H["硬件插件"]
      H --> C["可见取景"]
      C -->|已授权抽样画面| S
      F["文件服务"]
      A -->|完整作品| F
      A <--> M["RAM 工作记忆 · Flash SQLite"]
      A <--> B["普通推理任务"]
    end
    F <--> D["可选 microSD"]
    S <--> L["Live 音视频"]
    B <--> Q["已配置的推理模型"]
    B <--> E["Search"]
```

## 记忆

可以明确要求记住一件事，也可以在实验有进展后自然接续。每段共同经历都有自己的目标、标题和已确认进度。对话原文短时留在 RAM，精简记忆和清单写入板载 SQLite。配置设备的大人可以通过私有 `AGENT.md` 提供只读家庭资料。[记忆如何接续](docs/context-memory.zh-CN.md) · [存储与备份](docs/storage.zh-CN.md)

## 文件与创作

[本机相册和作品库](docs/files.zh-CN.md)把手动拍的照片和完成的作品存入可选 microSD。实体确认朗读后，正文会发送给 Live。遗忘经历会解除关联，原文件保留。

## 实验板型

三种板型共用 ESP32-S3、16 MiB Flash、8 MiB 八线 PSRAM、USB、Agent Core 和 SQLite。[板型配置](docs/hardware-profiles.zh-CN.md) · [接线](docs/hardware.zh-CN.md)

| 板型 | 语音与唤醒 | 画面与操作 | 文件 |
|---|---|---|---|
| [Audio Board v1.1](docs/audio-board.zh-CN.md) | 支持 | K1/K2/K3、灯环、可选背部触屏和相机 | microSD，默认关闭 |
| [DualEye 1.28](docs/dualeye.zh-CN.md) | 支持 | BOOT 和双圆屏表情，无相机 | 无 |
| [ESP32-S3 Core](docs/local-agent.zh-CN.md) | 默认关闭 | USB，可加 Wi-Fi 做文本实验 | 无 |

**3D 打印外壳** · [圆板 R6.1 相机与背屏版](hardware/audio-board-enclosure/README.zh-CN.md)（四色 3MF 和六个 STL） · [DualEye 1.28 双眼版](hardware/enclosure/README.zh-CN.md)（三个 STL）

## 硬件插件与 Skill

[四项核心能力](firmware/core/README.zh-CN.md)负责设备状态、记忆、时钟和搜索。[13 个插件](firmware/plugins/README.zh-CN.md)接入硬件和交互。Skill 告诉模型如何使用能力。设备从全目录的 [20 个工具](docs/family-tools.zh-CN.md)中筛选可用项，执行前再次检查权限和状态。

**外出换网**　圆板待机时同时长按 K1 + K2 三秒，用手机[扫码添加 Wi-Fi](docs/configuration.zh-CN.md#wifi-setup)。保留最近连接的 10 个网络，待机时不扫描。

### Hi Pikoo 唤醒模型

圆板上电直接安静待机。K1 开启 Live。可选唤醒检测器仅用于本地测试。双眼板保留语音唤醒。[模型限制](models/hi-pikoo/MODEL_CARD.zh-CN.md) · [训练](training/README.zh-CN.md)

## 动手试试

没有板子时，[准备主机依赖](examples/README.zh-CN.md)后运行模拟器。

```sh
bash tools/test-local-agent.sh --examples
```

有开发板时，先[首装新设备](docs/getting-started.zh-CN.md)，用 [USB 验证记忆](docs/usage.zh-CN.md)，再[接入服务](docs/configuration.zh-CN.md)。开发者可以[添加插件](sdk/plugin/README.md)或[运行测试](docs/development.zh-CN.md)。

## 隐私与控制

<a id="开源与隐私"></a>

通话前一起阅读[数据流向](SECURITY.zh-CN.md)。语音、抽样视频、相关上下文与有限的摘要片段可能发往服务商。持卡人可以读取文件。

<a id="downloads"></a>

## 项目状态

> **[下载 3.0.0-rc.2](https://github.com/skiyo/pikoo/releases/tag/v3.0.0-rc.2)** · [圆板免编译安装](docs/quick-install.zh-CN.md) · [从源码构建](docs/getting-started.zh-CN.md) · [打印外壳](hardware/audio-board-enclosure/README.zh-CN.md)
>
> 候选版供测试使用。圆板 ZIP 用 K1 拨号，不含唤醒模型。视频需要 Wi-Fi、服务凭据和支持媒体连接的 HTTPS 代理。板上体验、真实服务和儿童语音仍待验收。升级前请[先备份](docs/firmware.zh-CN.md)。

[候选版固件](VERSION) · [实机验收](docs/stability.zh-CN.md) · [构建与分发](docs/release.zh-CN.md) · [参与贡献](CONTRIBUTING.zh-CN.md)

CI 验证三种板型的默认构建，另编译圆板无唤醒视频版。归档仅包含 Core 和无唤醒圆板两种构建。原创代码采用 [Apache-2.0](LICENSE)，[唤醒权重](models/hi-pikoo/LICENSE.md)另有非商业使用条款。[第三方声明](THIRD_PARTY.zh-CN.md)
