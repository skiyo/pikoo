# 验证与发布

[English](release.md) | **简体中文** · [文档目录](README.zh-CN.md)

## 识别 Agent 3.0 构建

从[主干成功运行记录](https://github.com/skiyo/pikoo/actions/workflows/checks.yml?query=branch%3Amain)选择当前台架产物。按板型下载并验证内层校验和，安装器与 `source_commit` 匹配。安装后检查 `PIKOO_EXTENSIONS` 的 `agent_version: 3`。只看默认固件版本 `2.0.0` 无法判断代际。[安装](getting-started.zh-CN.md) · [迁移](migration.zh-CN.md)

| [`0fba0a7`](https://github.com/skiyo/pikoo/commit/0fba0a7589c5d2ece9b04ffcd4544b0a63179c6e) 的证据 · 2026-12-12 | 范围 |
|---|---|
| [软件检查](https://github.com/skiyo/pikoo/actions/runs/48927777609) | 主机测试及三个 ESP-IDF 板型构建通过，包括升级预检和台架打包。 |
| [Agent 用例](../firmware/tests/agent_v3_test.cpp) | 400 条带给定参数的双语授权检查，以及存储、取消与天气测试。没有测量模型准确率。 |
| [公开仓库审查](https://github.com/skiyo/pikoo/actions/runs/48927777590) | 仓库检查通过。该镜像的实机、真人语音与真实服务需另行举证。 |

## 按环境理解证据

[verification.json](verification.json) 和[身体控制验收](body-verification.md)是历史记录，保留实测负载、镜像身份、单位和限制。引用结果时同时核对 `source_commit`、固件版本或 SHA256，以及插件清单。

| 证据 | 验证内容 | 需要记录 |
|---|---|---|
| 原生软件测试 | 会话、工具、取消、配置和队列 | 源码提交、命令及结果 |
| 本机 TLS 模拟服务 | 协议、凭证隔离、HTTP 和重连 | 模拟协议和循环数。生产服务单独验收 |
| 加速 PCM | 有界合成音频与后台任务 | 模拟时长和负载。板上长稳使用实际计时 |
| ESP-IDF 构建与打包 | 编译、分区和产物完整性 | 源码提交、板型、入包插件与清单 |
| 离线实机 | 实物输入输出、USB、本地记忆及所接外设 | PCB 修订、镜像标签或哈希、插件组合和实测操作 |
| 真实服务与声学 | 对应板卡上的实际服务和语音交互 | 服务协议、板卡与镜像、时长及范围 |

### 实机与构建记录

| 证据 | 目标与身份 | 结论与范围 |
|---|---|---|
| 2026-12-12 [候选唤醒模型](../models/hi-pikoo-20261211/MODEL_CARD.zh-CN.md)静默测试 | Audio Board v1.1，启用候选权重 `ec3cb64b`，带测试代码的应用 SHA256 为 `b56ed5e559c0e5c08951799e3515981616182b10de892715fc46a901732ba6f0` | 直接送入检测器的合成样本命中 4/4，近音误触发 0/3。7,900 次向量点积与标量对照一致。另由 USB 触发真实 Live，关闭功放且仅上传全零音频，观察到一次问候、聊天、静默道别和返回待机。此前测试有连接超时和中途掉线。未验真人声学唤醒、听感或长稳 |
| [历史工程记录](verification.json)及[身体控制验收](body-verification.md) | 记录所列 DualEye 修订及各测试镜像哈希 | 语音、记忆、搜索、身体动作及故障结果对应记录标明的镜像。部分语音批次和合成负载保留原来的标注 |
| [Audio Board SDK 台架](https://github.com/skiyo/pikoo/pull/4) | Audio Board v1.1，PR #4 的 SDK 版本，无屏镜像 `2.0.0-sdk1-bench`，裁去显示和触控 | USB 实测覆盖增益调节、重复调用、停用音量后拒绝、配置优先级、重启读回、microSD 挂载／卸载／重挂载。待机采音和上传计数为零。屏幕、触控与真实 Live／LLM／Search 联调待验 |
| [目录重组构建](https://github.com/skiyo/pikoo/actions/runs/47636943942) | 主干目录重组提交 [`5387221`](https://github.com/skiyo/pikoo/commit/5387221983c4a954e899c9989e1a03ffe2958a23)，三个默认板型 | GitHub 软件检查及三种固件构建通过。上一行离线实机记录对应无屏 SDK 镜像 |
| [通用 ESP32-S3 重构](https://github.com/skiyo/pikoo/actions/runs/48207854415) | 主干提交 [`1701f4b`](https://github.com/skiyo/pikoo/commit/1701f4b9586c554d2e6e4b06f038189d09520266)，三个默认板型 | 主机和模拟通过，三种固件构建、预检及打包通过。GPIO 快门夹具验证了回铃、开麦门控、退场与假相机就绪。该提交的实机待验 |
| [2.0.0 说明](releases/2.0.0.zh-CN.md) | 历史双眼板说明 | 旧镜像按它自己的清单核验。 |
| [2.1.0-rc.1 说明](releases/2.1.0-rc.1.md) | 圆板相机预发行 | K2 快门仅属于当时镜像。Agent 3.0 请用 [K1 操作](camera.zh-CN.md)。 |

自然家庭唤醒、主观听感、最终外壳 AEC、真实断电恢复和长稳应各自记录。后续提交查看对应的 [Software checks](https://github.com/skiyo/pikoo/actions/workflows/checks.yml)。

## Software checks 台架产物

流水线构建三种板型。每种板型构建完成后都由 `tools/package-target.py` 打包镜像、安装元数据、声明、源码提交、板型和扩展清单及 SHA256SUMS，作为该次 Actions 运行的产物。这些清单将实机验证标为待完成。安装时使用对应提交里的安装器。构建启用唤醒时，打包器会核对应用镜像里实际嵌入的已批准 Hi Pikoo 模型和冻结策略。压缩包记录两者的哈希，并附上模型使用条款和来源署名。

```sh
python tools/package-target.py --board waveshare-audio-v1.1 --build firmware/build-audio --output dist
```

### 主干构建产物索引

> **以下校验和仅供历史核对。** 该构建早于 Agent 3.0。安装当前镜像请使用页首的主干工作流。

以下 SHA256 对应 ZIP 里的应用镜像 `pikoo.bin`。完整清单位于包内 `SHA256SUMS`，源码身份位于 `release-manifest.json`；这三份产物的 `source_commit` 为 `1701f4b9586c554d2e6e4b06f038189d09520266`。下载过期时，从对应版本的源码按板型重建。

| 台架 ZIP | 应用镜像 SHA256 | 实机 |
|---|---|---|
| `esp32s3-core` | `d63ecd8555a11f1cbbcd5a02c5336bdfa1d08c433c20b917b7fd57f2eb900ada` | 待验 |
| `waveshare-dualeye-1.28` | `5f2234cbb04812cb2c0b49e9dcedfdd31cb73b0ec5c273fc0ec0e1e6a902e895` | 待验 |
| `waveshare-audio-v1.1` | `5102777c998b47d65e470fcb2cae1b6fc386ba0b106c2f4055bc67e388420140` | 待验 |

## 准备 DualEye 正式 Release

1. 核对 `VERSION`、固件构建与 `release-plan.json` 的版本一致。
2. 校验公开示例并运行软件与网络检查。
3. 使用 ESP-IDF 5.5.5 和审核的模型/策略对构建目标板。
4. 检查分区余量、镜像身份、依赖声明和模型发布元数据。
5. 对板级变更执行明确负载的实机验证，保留私有数据并记录限制。
6. 打包并验证归档条目和校验和，排除 NVS、密钥、录音和家庭快照。

```sh
python tools/package-release.py --build firmware/build-dualeye \
  --model models/hi-pikoo/hi_pikoo.tflite \
  --checkpoint models/hi-pikoo/checkpoint.weights.h5 \
  --idf "$IDF_PATH" --output /absolute/output/pikoo-release
```

使用新输出目录。命令生成固件/模型 ZIP、清单和校验和，不发布、不访问 USB。模型发布检查验证与哈希绑定的权限记录，并保留非商业条款。

## 自动发布

`Publish release` 工作流通过 main 上手动触发或发布计划/工作流变更启动，等待同一提交的软件与公开检查通过，交叉编译 DualEye 固件、打包并添加仅应用 BIN。发布器确认 main 仍指向该提交，先上传到草稿，核对返回的大小与 SHA256，再公开 Release。

已公开的 Release 保持原样。`release-plan.json` 可选启用分支清理，只删除未保护、分支尖端已包含在检查提交内的 `codex/` 分支，删除前再次核对引用。保留 main、归档分支和未合入工作。普通文档编辑不会触发新的二进制发布。

## 发布资产契约

| 资产 | 内容 |
|---|---|
| 固件 ZIP | 源码、USB 安装器、匹配镜像、依赖声明 |
| 模型 ZIP | TFLite、checkpoint、策略、元数据、来源与条款 |
| 应用 BIN | 仅应用分区，常规升级使用安装器 |
| `release-manifest.json` | 源码/版本、板型与扩展、模型／策略和固件哈希 |
| `SHA256SUMS` | 下载完整性校验 |

使用者从[快速开始](getting-started.zh-CN.md)开始；维护者应保持验证范围准确，不把有限测试改写为通用可靠性承诺。
