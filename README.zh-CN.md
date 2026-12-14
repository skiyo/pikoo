# Pikoo

**Pikoo 是为儿童设计的实时硬件 AI Agent，运行在 ESP32-S3 上。**

说一声“Hi, Pikoo”，问问月亮为什么会变弯。接上相机和屏幕，Pikoo 就能陪孩子读一个生词。换成两块圆屏，它还能朝你眨眨眼。每个硬件插件都带有一份 **Skill**，告诉模型什么时候能用这项能力、怎样判断操作是否成功。

[快速开始](docs/getting-started.zh-CN.md) · [浏览插件](firmware/plugins/README.zh-CN.md) · [运行样例](examples/README.zh-CN.md) · [全部文档](docs/README.zh-CN.md) · [English](README.md)

## Pikoo 能做什么

| 试着这样说 | 接下来会发生什么 | 需要什么 |
|---|---|---|
| “月亮为什么会变弯？”接着问“能用皮球给我讲讲吗？” | 在[同一次对话](docs/conversation-lifecycle.zh-CN.md)中接着追问。回答太长时，可以插话，请它讲得简单一点。 | 任一语音板和 Live |
| “读一下这个词。”听到答案后再问“它是什么意思？” | 先在屏幕上[复核照片](docs/camera.zh-CN.md)，按 K1 或点对勾确认发送。读完后可以围绕同一页追问。 | 圆板、相机、背屏和视觉模型 |
| “记住小林喜欢行星。”过几天再问“小林喜欢什么？” | [偏好](docs/context-memory.zh-CN.md)存在板上，重启后仍可查找。家庭成员共享记忆，Pikoo 不识别说话人，要说清是谁的偏好。 | 可写的板载存储 |
| “把硬纸板加入购物清单。”再问“清单上有什么？” | 做手工前[核对材料](docs/usage.zh-CN.md)，买到后可以指明条目，请它从清单中移除。 | 可写的板载存储 |
| “明天上海会下雨吗？” | 根据本地日期和城市查天气，出门前一起核对预报来源。 | 已校时并启用 Search |
| “火星有几颗卫星？帮我找一下 NASA 的资料。” | [检索公开网页](docs/usage.zh-CN.md#时间天气和搜索)，返回来源链接，方便大人和孩子一起查证。 | Search |
| “眨一下左眼。”再说“向右看。” | [两块圆屏](docs/dualeye.zh-CN.md)按面对设备的人的左右方向做出表情。眼睛由屏幕绘制。 | 双眼板 |
| “声音大一点，再关掉屏幕。” | 先在音量上限内调节，再检查屏幕是否熄灭。即使第二步失败，第一步已经生效的设置也会保留。 | 音量和显示插件 |
| “不要打开相机。” | [授权检查](docs/capabilities.zh-CN.md)会拒绝打开相机。即使说“发送”，也不能代替本机确认。 | 圆板 |

语音交互需要 Wi-Fi 和兼容的实时语音服务 Live。需要调用工具的任务还会使用推理模型。家长可以先通过 [USB 验证本地记忆](docs/usage.zh-CN.md#尝试本地工具)，再决定接入哪些[在线服务](docs/configuration.zh-CN.md)。

## 硬件插件与 Skill

**插件**把设备能力接入 Agent，**Skill** 是给模型的使用说明，**工具**是 Agent 可以调用的函数。多个插件可以共用一个工具，也有些插件只报告状态。

| 插件 | 能做什么 |
|---|---|
| [`audio`](firmware/plugins/audio/) | 用麦克风收音，通过扬声器播放实时对话。 |
| [`wake`](firmware/plugins/wake/) | 在未静音的待机状态下，本地检测“Hi, Pikoo”。 |
| [`volume`](firmware/plugins/volume/) | 在设定上限内调节音量，分别报告是否生效、是否保存。 |
| [`button`](firmware/plugins/button/) | 按板型处理 BOOT 或 K1、K2 的实体按键操作。 |
| [`session`](firmware/plugins/interaction/) | 打断播报、结束对话或关闭麦克风。 |
| [`display`](firmware/plugins/display/) | 在 5% 到 100% 之间调节亮度，或临时熄屏。 |
| [`eyes`](firmware/plugins/eyes/) | 在两块圆屏上绘制眨眼、视线和表情。 |
| [`camera`](firmware/plugins/camera/) | 本地取景、拍照，等待用户复核后决定是否发送。 |
| [`touch`](firmware/plugins/touch/) | 处理屏幕触控，包括对照片发送的确认。 |
| [`rgb`](firmware/plugins/rgb/) | 调节待机灯效。麦克风和相机工作时，状态指示优先。 |
| [`sd`](firmware/plugins/sd/) | [任务记忆和本机文件](docs/storage.zh-CN.md)。授权后可保存照片和完整作品，拔卡仍可使用板载记忆。 |
| [`wifi`](firmware/plugins/wifi/) | 连接配置好的在线服务并报告网络状态。 |
| [`body`](firmware/plugins/body/) | 读取设备设置，把表情和会话动作交给对应的执行器。 |

[查看全部插件声明、Skill 与实现](firmware/plugins/README.zh-CN.md) · [开发自己的插件](docs/plugin-sdk.zh-CN.md)

## Agent Core 负责什么

每块板都运行同一套 [Agent Core](firmware/core/README.zh-CN.md)。它管理对话，逐轮选择可用的 Skill 和工具，核对用户刚刚提出的要求，依次执行动作。用户打断时，它会取消尚未完成的任务，并依据回执判断哪些步骤已经生效。

```mermaid
flowchart TD
    V["语音"] --> L["Live 实时语音服务"]
    L <--> A["ESP32-S3 上的 Agent Core"]
    U["USB 或实体操作"] --> A
    C["当前可用的插件与 Skill"] --> A
    A --> R["推理服务提出工具调用"]
    R --> P["核对意图、参数和就绪状态"]
    P --> T["按顺序执行已授权的调用"]
    T --> H["硬件插件"]
    T --> S["核心服务"]
    H --> E["执行结果或错误"]
    S --> E
    E --> A
```

| 核心服务 | 能做什么 |
|---|---|
| [`device`](firmware/core/device/) | 发现当前设备有哪些能力，读取麦克风是否工作等实时状态。 |
| [`memory`](firmware/core/memory/) | 保存、检索、更正和删除共享记忆，管理购物清单与待办。 |
| [`clock`](firmware/core/clock/) | 读取同步后的本地时间，为“明天”这样的相对日期提供依据。 |
| [`search`](firmware/core/search/) | 联网检索、查天气，配置网页提取服务后还能读取公开网页。 |

完整目录有 [20 个工具](docs/family-tools.zh-CN.md)。硬件、配置或授权条件不足时，模型能选择的工具会相应减少。[跟踪一次任务](docs/agent-execution.zh-CN.md)

## Hi Pikoo 唤醒模型

两块语音板在未静音的待机状态下本地检测 **“Hi, Pikoo”**。请连贯地说完整句，支持 Piku 和 Piko 两种读音。检测器负责发出唤醒信号，连上 Live 后才开始实时语音交互。

| 项目 | 说明 |
|---|---|
| 模型 | [流式 INT8 TFLite](models/hi-pikoo/README.zh-CN.md)，516,016 字节，16 kHz 单声道 |
| 触发 | 每 30 ms 推理一次，最近三次得分的平均值达到 `679/768` 时唤醒。 |
| 测试 | 在复用的主机回归集上，60 条合成目标语音全部命中，300 条负样本中有 2 条近音误触发。 |

**儿童真实语音验收尚未完成。** 停顿、发音节奏和近音词都会影响检测。[模型卡](models/hi-pikoo/MODEL_CARD.zh-CN.md) · [训练与评估](training/README.zh-CN.md)

## 实验板型

三种板型均使用 ESP32-S3、16 MiB Flash、8 MiB Octal PSRAM 和原生 USB。可以按想试的交互方式选板。

| 板型 | 第一个实验 | 板型配置 |
|---|---|---|
| [微雪 Audio Board v1.1 圆板](docs/audio-board.zh-CN.md) | 按 K2 开始对话。装上 OV5640 和 SKU 30499 背部触屏后，长按 K1 本地取景。 | [`waveshare-audio-v1.1`](firmware/boards/waveshare-audio-v1.1.json) |
| [微雪 DualEye 1.28 双眼板](docs/dualeye.zh-CN.md) | 选非触摸版，按 BOOT 开始对话，请它在两块圆屏上眨眨眼。 | [`waveshare-dualeye-1.28`](firmware/boards/waveshare-dualeye-1.28.json) |
| [ESP32-S3 Core 最小板](docs/local-agent.zh-CN.md) | 用 USB 保存一条记忆，重启后读回。构建时加 `--wifi` 可接入在线文本任务。 | [`esp32s3-core`](firmware/boards/esp32s3-core.json) |

## 动手试试

**手边没有开发板**，先按[样例说明](examples/README.zh-CN.md)准备 C++17 和 cJSON，在仓库根目录运行下面的命令。两个样例分别模拟扬声器和取景器，无需服务密钥。

```sh
bash tools/test-local-agent.sh --examples
```

**已经有开发板**，先[核对接线](docs/hardware.zh-CN.md)，用 ESP-IDF 5.5.5 [构建并首装](docs/getting-started.zh-CN.md)，再通过 [USB 验证记忆](docs/usage.zh-CN.md#尝试本地工具)。按需配置在线服务。接入自有硬件可以从[板型配置](docs/hardware-profiles.zh-CN.md)和[插件 SDK](sdk/plugin/README.md)开始。

## 开源与隐私

Pikoo 处于开发阶段，供家长和开发者搭建后与孩子一起探索。待机唤醒音频留在本机。对话期间，语音、相关记忆和搜索词可能会发给你选择的服务。发送照片前请一起检查画面。[数据流向与隐私](SECURITY.zh-CN.md)

- **源码**　原创代码采用 [Apache-2.0](LICENSE)，其他组件见[第三方声明](THIRD_PARTY.zh-CN.md)。
- **权重**　[Hi Pikoo 权重](models/hi-pikoo/LICENSE.md)仅供非商业使用。仓库提供[训练和评估代码](training/README.zh-CN.md)，不含录音语料和对应的训练检查点。
- **构建**　Agent 3.0 目前提供面向新装的 [`3.0.0-dev`](VERSION) 开发固件。CI 校验三块板，只提供不含模型的 Core 包。[构建与验证](docs/release.zh-CN.md) · [参与贡献](CONTRIBUTING.zh-CN.md)
